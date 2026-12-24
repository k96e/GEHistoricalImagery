#include "SearchBox.h"

#include "Theme.h"
#include "map/Basemap.h"

#include <QAction>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QMenu>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QUrlQuery>

static constexpr double DefaultZoom = 16;

SearchBox::SearchBox(QWidget *parent)
	: QLineEdit(parent)
	, m_network(new QNetworkAccessManager(this))
{
	setPlaceholderText(tr("Find a place, coordinates, or a map link"));
	setToolTip(tr("Press Enter to search. Place names are looked up with OpenStreetMap's Nominatim."));
	setAccessibleName(tr("Search"));
	setClearButtonEnabled(true);
	setMinimumWidth(200);
	setMaximumWidth(380);
	m_network->setTransferTimeout(15000);
	QAction *action = addAction(Theme::icon(QStringLiteral("search")), QLineEdit::LeadingPosition);
	connect(action, &QAction::triggered, this, &SearchBox::search);
	connect(this, &QLineEdit::returnPressed, this, &SearchBox::search);
}

void SearchBox::search()
{
	const QString query = text().trimmed();
	if (query.isEmpty())
		return;
	if (const auto location = Geo::parseLocation(query))
	{
		emit locationFound(location->coordinate, location->zoom.value_or(DefaultZoom));
		return;
	}
	if (query.contains(QLatin1String("://")))
	{
		emit failed(tr("This link doesn't contain coordinates. Short links have to be opened in a browser first."));
		return;
	}

	//Only when explicitly requested, as required by the usage policy: https://operations.osmfoundation.org/policies/nominatim/
	if (m_reply)
		m_reply->abort();
	QUrl url(QStringLiteral("https://nominatim.openstreetmap.org/search"));
	QUrlQuery parameters;
	parameters.addQueryItem(QStringLiteral("q"), QString::fromLatin1(QUrl::toPercentEncoding(query)));
	parameters.addQueryItem(QStringLiteral("format"), QStringLiteral("jsonv2"));
	parameters.addQueryItem(QStringLiteral("limit"), QStringLiteral("8"));
	url.setQuery(parameters);
	QNetworkRequest request(url);
	request.setHeader(QNetworkRequest::UserAgentHeader, userAgent());
	request.setRawHeader("Accept-Language", QLocale().bcp47Name().toLatin1());

	QNetworkReply *reply = m_network->get(request);
	m_reply = reply;
	connect(reply, &QNetworkReply::finished, this, [this, reply] {
		reply->deleteLater();
		if (reply->error() == QNetworkReply::OperationCanceledError)
			return;
		if (reply->error() == QNetworkReply::NoError)
			showResults(reply->readAll());
		else
			emit failed(tr("The place couldn't be looked up: %1").arg(reply->errorString()));
	});
}

void SearchBox::showResults(const QByteArray &json)
{
	const QJsonArray results = QJsonDocument::fromJson(json).array();
	if (results.isEmpty())
	{
		emit failed(tr("No place was found for “%1”.").arg(text().trimmed()));
		return;
	}

	const auto select = [this](const QJsonObject &result) {
		//South, north, west, east. All numbers are strings.
		const QJsonArray box = result[QStringLiteral("boundingbox")].toArray();
		const LatLon location{result[QStringLiteral("lat")].toString().toDouble(), result[QStringLiteral("lon")].toString().toDouble()};
		emit placeFound(location, QRectF(QPointF(box[2].toString().toDouble(), box[0].toString().toDouble()), QPointF(box[3].toString().toDouble(), box[1].toString().toDouble())));
	};
	if (results.size() == 1)
	{
		select(results[0].toObject());
		return;
	}

	auto *menu = new QMenu(this);
	menu->setAttribute(Qt::WA_DeleteOnClose);
	for (const QJsonValue &result : results)
	{
		QString name = result[QStringLiteral("display_name")].toString();
		name = fontMetrics().elidedText(name, Qt::ElideRight, 520).replace(QLatin1Char('&'), QLatin1String("&&"));
		menu->addAction(name, this, [select, object = result.toObject()] { select(object); });
	}
	menu->popup(mapToGlobal(QPoint(0, height() + 2)));
}
