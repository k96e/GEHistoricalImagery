#include "Session.h"

#include "AppSettings.h"

#include <QJsonArray>
#include <algorithm>

/// Query available dates without being asked if it only takes a few seconds
static constexpr qint64 AutoQueryTileCount = 3000;
/// The initial zoom level is the highest one with fewer tiles than this.
static constexpr qint64 SuggestedTileCount = 1500;
static constexpr int SuggestedMaxZoom = 19;

Session::Session(QObject *parent)
	: QObject(parent)
{
	m_statsTimer.setSingleShot(true);
	m_statsTimer.setInterval(250);
	connect(&m_statsTimer, &QTimer::timeout, this, &Session::updateStats);
}

void Session::connectBackend()
{
	m_service.restart();
	m_layers.clear();
	m_service.request(QStringLiteral("hello"), {}, this, [this](const QJsonObject &response, const QString &error) {
		if (!error.isEmpty())
			return;
		m_backendVersion = response[QStringLiteral("version")].toString();
		m_cacheDirectory = response[QStringLiteral("cacheDirectory")].toString();
		m_formats.clear();
		for (const QJsonValue &driver : response[QStringLiteral("drivers")].toArray())
		{
			RasterFormat format;
			format.name = driver[QStringLiteral("name")].toString();
			format.description = driver[QStringLiteral("description")].toString();
			for (const QJsonValue &extension : driver[QStringLiteral("extensions")].toArray())
				format.extensions += extension.toString();
			m_formats.append(format);
		}
		emit backendReady();
	});
	m_statsTimer.start();
}

void Session::setProvider(Provider provider)
{
	if (provider == m_provider)
		return;
	m_provider = provider;
	m_preferredDate = {};
	m_stats.clear();
	const int zoom = std::max(m_zoom, minZoom());
	const bool zoomChanges = zoom != m_zoom;
	m_zoom = zoom;
	emit providerChanged();
	if (zoomChanges)
		emit zoomChanged();
	invalidateDates();
	m_statsTimer.start();
}

void Session::setRegion(const Region &region)
{
	if (region == m_region)
		return;
	m_region = region;
	m_stats.clear();
	m_regionError.clear();
	m_area = 0;
	invalidateDates();
	emit regionChanged();
	emit statsChanged();
	m_statsTimer.start();
}

void Session::setZoom(int zoom)
{
	zoom = qBound(minZoom(), zoom, MaxZoom);
	m_zoomChosenByUser = true;
	if (zoom == m_zoom)
		return;
	m_zoom = zoom;
	emit zoomChanged();

	//Wayback releases are the same for all zoom levels, but their capture dates are not.
	if (m_provider == Provider::TimeMachine || m_analyzed || m_query)
		invalidateDates();
	m_statsTimer.start();
}

std::optional<ZoomStats> Session::stats(int zoom) const
{
	const auto it = m_stats.constFind(zoom);
	return it == m_stats.constEnd() ? std::nullopt : std::optional(*it);
}

void Session::updateStats()
{
	const int request = ++m_statsRequest;
	if (m_region.isEmpty())
		return;
	if (!m_stats.isEmpty())
	{
		autoQuery();
		return;
	}

	QJsonObject parameters{{QStringLiteral("provider"), providerId(m_provider)}};
	m_region.addToRequest(parameters);
	m_service.request(QStringLiteral("regionStats"), parameters, this, [this, request](const QJsonObject &response, const QString &error) {
		if (request != m_statsRequest)
			return;

		m_regionError = error;
		m_area = response[QStringLiteral("areaSquareMeters")].toDouble();
		m_stats.clear();
		for (const QJsonValue &level : response[QStringLiteral("levels")].toArray())
		{
			m_stats[level[QStringLiteral("zoom")].toInt()] = {
				level[QStringLiteral("tiles")].toInteger(),
				level[QStringLiteral("exact")].toBool(),
				level[QStringLiteral("width")].toInteger(),
				level[QStringLiteral("height")].toInteger(),
				level[QStringLiteral("metersPerPixel")].toDouble()};
		}

		if (!m_zoomChosenByUser && !m_stats.isEmpty())
		{
			int zoom = minZoom();
			while (zoom < SuggestedMaxZoom && m_stats[zoom + 1].tiles <= SuggestedTileCount)
				zoom++;
			if (zoom != m_zoom)
			{
				m_zoom = zoom;
				emit zoomChanged();
			}
		}
		emit statsChanged();
		if (error.isEmpty())
			autoQuery();
		else
			setState(DatesState::Failed, error);
	});
}

void Session::autoQuery()
{
	if (m_state != DatesState::Pending)
		return;
	if (m_provider == Provider::Wayback)
		loadLayers();
	else if (const auto s = stats(m_zoom); s && s->tiles <= AutoQueryTileCount)
		queryDates();
}

void Session::invalidateDates()
{
	delete std::exchange(m_query, nullptr);
	m_analyzed = false;
	setDates({});
	setState(m_region.isEmpty() ? DatesState::Idle : DatesState::Pending);
}

void Session::loadLayers()
{
	if (!m_layers.isEmpty())
	{
		setDates(m_layers);
		setState(DatesState::Ready);
		return;
	}

	setState(DatesState::Querying);
	m_service.request(QStringLiteral("layers"), {}, this, [this](const QJsonObject &response, const QString &error) {
		m_layers.clear();
		for (const QJsonValue &layer : response[QStringLiteral("layers")].toArray())
		{
			DateEntry entry;
			entry.date = QDate::fromString(layer[QStringLiteral("date")].toString(), Qt::ISODate);
			entry.layerId = layer[QStringLiteral("id")].toInt();
			m_layers.append(entry);
		}

		if (m_provider != Provider::Wayback || m_state != DatesState::Querying || m_query)
			return;
		if (!error.isEmpty())
		{
			setState(DatesState::Failed, error);
			return;
		}
		setDates(m_layers);
		setState(DatesState::Ready);
	});
}

void Session::queryDates()
{
	if (m_region.isEmpty() || !m_regionError.isEmpty())
		return;

	//The list of releases has to be loaded first. It may have failed before.
	if (m_provider == Provider::Wayback && m_layers.isEmpty())
	{
		loadLayers();
		return;
	}

	//The results arrive in no particular order. Don't jump between them.
	if (currentEntry())
		m_preferredDate = currentEntry()->date;

	delete m_query;
	m_query = new CommandProcess(this);
	connect(m_query, &CommandProcess::progress, this, &Session::queryProgress);
	connect(m_query, &CommandProcess::event, this, [this](const QString &type, const QJsonObject &event) {
		if (type != QLatin1String("availability"))
			return;
		QVector<DateEntry> dates;
		for (const QJsonValue &entry : event[QStringLiteral("entries")].toArray())
			dates.append(DateEntry::fromJson(entry.toObject()));
		m_analyzed = true;
		setDates(dates);
	});
	connect(m_query, &CommandProcess::finished, this, [this](CommandProcess::Status status, const QString &error) {
		m_query->deleteLater();
		m_query = nullptr;
		switch (status)
		{
		case CommandProcess::Status::Succeeded:
			setState(m_dates.isEmpty() ? DatesState::Empty : DatesState::Ready);
			break;
		case CommandProcess::Status::Empty:
			setDates({});
			setState(DatesState::Empty);
			break;
		case CommandProcess::Status::Failed:
			setState(DatesState::Failed, error);
			break;
		case CommandProcess::Status::Cancelled:
			break;
		}
	});

	QStringList arguments{QStringLiteral("availability"), QStringLiteral("--provider"), providerId(m_provider)};
	arguments << m_region.toArguments() << QStringLiteral("--zoom") << QString::number(m_zoom);
	if (const int concurrency = AppSettings::instance().concurrency())
		arguments << QStringLiteral("--parallel") << QString::number(concurrency);
	setState(DatesState::Querying);
	m_query->start(arguments + AppSettings::instance().commonArguments());
}

void Session::cancelQuery()
{
	if (!m_query)
		return;
	delete std::exchange(m_query, nullptr);
	if (m_provider == Provider::Wayback)
	{
		//Go back to the list of all releases
		m_analyzed = false;
		setDates(m_layers);
		setState(DatesState::Ready);
	}
	else
	{
		setState(DatesState::Pending);
	}
}

void Session::setState(DatesState state, const QString &error)
{
	m_state = state;
	m_datesError = error;
	emit datesStateChanged();
}

int Session::indexOf(QDate date) const
{
	for (int i = 0; i < m_dates.size(); i++)
	{
		if (m_dates[i].date == date)
			return i;
	}
	return -1;
}

int Session::findPreferred() const
{
	int best = -1;
	for (int i = 0; i < m_dates.size(); i++)
	{
		//A release is current until the next one, even if that's closer.
		if (m_provider == Provider::Wayback && m_dates[i].date <= m_preferredDate)
			return i;
		if (best < 0 || qAbs(m_dates[i].date.daysTo(m_preferredDate)) < qAbs(m_dates[best].date.daysTo(m_preferredDate)))
			best = i;
	}
	return best;
}

void Session::setDates(QVector<DateEntry> dates)
{
	//Newest first
	std::sort(dates.begin(), dates.end(), [](const DateEntry &a, const DateEntry &b) { return a.date > b.date; });

	QSet<QDate> checked;
	for (const DateEntry &entry : std::as_const(m_dates))
	{
		if (entry.checked)
			checked.insert(entry.date);
	}
	for (DateEntry &entry : dates)
		entry.checked = checked.contains(entry.date);

	const QDate comparedDate = comparedEntry() ? comparedEntry()->date : QDate();
	m_dates = std::move(dates);

	m_current = -1;
	if (m_preferredDate.isValid())
		m_current = findPreferred();
	else if (!m_dates.isEmpty())
	{
		//Start with the newest imagery without gaps
		const auto complete = std::find_if(m_dates.cbegin(), m_dates.cend(), [](const DateEntry &e) { return e.coverage.value_or(1) >= 1; });
		m_current = complete == m_dates.cend() ? 0 : int(complete - m_dates.cbegin());
	}
	m_compared = comparedDate.isValid() ? indexOf(comparedDate) : -1;

	emit datesChanged();
	emit currentChanged();
	emit comparedChanged();
	emit checkedChanged();
}

void Session::setCurrent(int index)
{
	if (index == m_current || !entry(index))
		return;
	m_current = index;
	m_preferredDate = m_dates[index].date;
	emit currentChanged();
	if (checkedCount() == 0)
		emit checkedChanged();
}

void Session::stepCurrent(int offset)
{
	//The list is sorted from newest to oldest.
	if (!m_dates.isEmpty())
		setCurrent(qBound(0, m_current - offset, int(m_dates.size()) - 1));
}

void Session::setCompared(int index)
{
	if (index == m_compared)
		return;
	m_compared = entry(index) ? index : -1;
	emit comparedChanged();
}

void Session::setChecked(int index, bool checked)
{
	if (!entry(index) || m_dates[index].checked == checked)
		return;
	m_dates[index].checked = checked;
	emit checkedChanged();
}

void Session::uncheckAll()
{
	for (DateEntry &entry : m_dates)
		entry.checked = false;
	emit checkedChanged();
}

int Session::checkedCount() const
{
	return int(std::count_if(m_dates.cbegin(), m_dates.cend(), [](const DateEntry &entry) { return entry.checked; }));
}

QVector<QDate> Session::exportDates() const
{
	QVector<QDate> dates;
	for (const DateEntry &entry : m_dates)
	{
		if (entry.checked)
			dates.append(entry.date);
	}
	if (dates.isEmpty() && currentEntry())
		dates.append(currentEntry()->date);
	return dates;
}

void Session::setDateMatch(DateMatch match)
{
	if (match == m_dateMatch)
		return;
	m_dateMatch = match;
	emit dateMatchChanged();
}
