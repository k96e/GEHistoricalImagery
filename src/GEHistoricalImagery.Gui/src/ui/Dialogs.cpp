#include "Dialogs.h"

#include "DateList.h"
#include "Theme.h"
#include "Widgets.h"

#include <QApplication>
#include <QBoxLayout>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QThread>
#include <QTreeWidget>
#include <QUrl>
#include <memory>

static QDialogButtonBox *createButtons(QDialog *dialog, const QString &acceptText, QPushButton **ok)
{
	auto *buttons = new QDialogButtonBox(dialog);
	*ok = buttons->addButton(acceptText, QDialogButtonBox::AcceptRole);
	(*ok)->setDefault(true);
	buttons->addButton(QCoreApplication::translate("Dialogs", "Cancel"), QDialogButtonBox::RejectRole);
	QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
	return buttons;
}

//CoordinatesDialog

CoordinatesDialog::CoordinatesDialog(const Region &region, QWidget *parent)
	: QDialog(parent)
	, m_kind(new SegmentedControl({tr("Rectangle"), tr("Polygon")}, this))
	, m_corners(new QWidget(this))
	, m_southWest(new QLineEdit(m_corners))
	, m_northEast(new QLineEdit(m_corners))
	, m_vertices(new QPlainTextEdit(this))
	, m_message(createLabel({}, "error", this))
{
	setWindowTitle(tr("Region coordinates"));
	setMinimumWidth(460);

	auto *corners = new QFormLayout(m_corners);
	corners->setContentsMargins(0, 0, 0, 0);
	corners->addRow(tr("Southwest corner"), m_southWest);
	corners->addRow(tr("Northeast corner"), m_northEast);
	m_southWest->setPlaceholderText(QStringLiteral("39.619819, -104.856121"));
	m_northEast->setPlaceholderText(QStringLiteral("39.638393, -104.824990"));
	m_vertices->setPlaceholderText(tr("One vertex per line, at least three:") + QStringLiteral("\n39.6313, -104.8404\n39.6293, -104.8361\n39.6261, -104.8453"));

	auto *layout = new QVBoxLayout(this);
	layout->addWidget(m_kind);
	layout->addWidget(m_corners);
	layout->addWidget(m_vertices, 1);
	layout->addWidget(createLabel(tr("Latitude first, in degrees or in degrees, minutes, and seconds. For example 39.6313, -104.8404 or 39°37'52\"N 104°50'25\"W."), "secondary", this));
	layout->addWidget(m_message);
	layout->addWidget(createButtons(this, tr("Apply"), &m_ok));

	if (region.isEditable())
	{
		m_kind->setCurrentIndex(region.kind() == Region::Kind::Rectangle ? 0 : 1);
		QStringList lines;
		for (const LatLon &vertex : region.vertices())
			lines += QStringLiteral("%1, %2").arg(vertex.lat, 0, 'f', 6).arg(vertex.lon, 0, 'f', 6);
		m_vertices->setPlainText(lines.join(QLatin1Char('\n')));
		const QRectF bounds = region.bounds();
		m_southWest->setText(QStringLiteral("%1, %2").arg(bounds.top(), 0, 'f', 6).arg(bounds.left(), 0, 'f', 6));
		m_northEast->setText(QStringLiteral("%1, %2").arg(bounds.bottom(), 0, 'f', 6).arg(bounds.right(), 0, 'f', 6));
	}

	connect(m_kind, &SegmentedControl::activated, this, &CoordinatesDialog::validate);
	connect(m_southWest, &QLineEdit::textChanged, this, &CoordinatesDialog::validate);
	connect(m_northEast, &QLineEdit::textChanged, this, &CoordinatesDialog::validate);
	connect(m_vertices, &QPlainTextEdit::textChanged, this, &CoordinatesDialog::validate);
	validate();
}

void CoordinatesDialog::validate()
{
	const bool rectangle = m_kind->currentIndex() == 0;
	m_corners->setVisible(rectangle);
	m_vertices->setVisible(!rectangle);
	m_region = {};

	QString message;
	if (rectangle)
	{
		const auto southWest = Geo::parseLocation(m_southWest->text()), northEast = Geo::parseLocation(m_northEast->text());
		if (southWest && northEast)
		{
			LatLon corner = northEast->coordinate;
			//The rectangle crosses the antimeridian
			if (corner.lon < southWest->coordinate.lon)
				corner.lon += 360;
			if (corner.lat <= southWest->coordinate.lat || corner.lon == southWest->coordinate.lon)
				message = tr("The second corner must be north and east of the first one.");
			else
				m_region = Region::rectangle(southWest->coordinate, corner);
		}
		else if ((!southWest && !m_southWest->text().trimmed().isEmpty()) || (!northEast && !m_northEast->text().trimmed().isEmpty()))
		{
			message = tr("Enter each corner as latitude, longitude.");
		}
	}
	else if (const QString text = m_vertices->toPlainText(); !text.trimmed().isEmpty())
	{
		const auto vertices = parseVertexList(text);
		if (!vertices)
			message = tr("Enter one vertex per line as latitude, longitude.");
		else if (vertices->size() < 3)
			message = tr("A polygon needs at least three vertices.");
		else
			m_region = Region::polygon(*vertices);
	}
	m_message->setText(message);
	m_message->setVisible(!message.isEmpty());
	m_ok->setEnabled(!m_region.isEmpty());
}

//PlacemarkDialog

PlacemarkDialog::PlacemarkDialog(const QVector<Placemark> &placemarks, QWidget *parent)
	: QDialog(parent)
	, m_list(new QTreeWidget(this))
{
	setWindowTitle(tr("Choose a region"));
	resize(440, 320);

	m_list->setHeaderLabels({tr("Name"), tr("Area")});
	m_list->setRootIsDecorated(false);
	m_list->header()->setStretchLastSection(false);
	m_list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	for (const Placemark &placemark : placemarks)
	{
		auto *item = new QTreeWidgetItem(m_list, {placemark.name.isEmpty() ? tr("Unnamed") : placemark.name, formatArea(placemark.area)});
		item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
	}

	QPushButton *ok = nullptr;
	auto *layout = new QVBoxLayout(this);
	layout->addWidget(createLabel(tr("The file contains more than one region. Which one do you want to use?"), "", this));
	layout->addWidget(m_list);
	layout->addWidget(createButtons(this, tr("Use region"), &ok));

	connect(m_list, &QTreeWidget::itemDoubleClicked, this, &QDialog::accept);
	connect(m_list, &QTreeWidget::currentItemChanged, this, [this] { emit currentRowChanged(currentRow()); });
	m_list->setCurrentItem(m_list->topLevelItem(0));
}

int PlacemarkDialog::currentRow() const
{
	return m_list->indexOfTopLevelItem(m_list->currentItem());
}

//LocationDialog

LocationDialog::LocationDialog(Provider provider, LatLon location, int zoom, QWidget *parent)
	: QDialog(parent)
	, m_location(location)
	, m_provider(new SegmentedControl({tr("Google Earth"), tr("Esri Wayback")}, this))
	, m_minZoom(new QSpinBox(this))
	, m_maxZoom(new QSpinBox(this))
	, m_results(new QTreeWidget(this))
	, m_progress(new QProgressBar(this))
	, m_message(createLabel({}, "secondary", this))
	, m_save(nullptr)
{
	setAttribute(Qt::WA_DeleteOnClose);
	setWindowTitle(tr("Imagery at %1").arg(Geo::format(location, 5)));
	resize(620, 480);

	m_provider->setCurrentIndex(provider == Provider::Wayback ? 1 : 0);
	for (QSpinBox *box : {m_minZoom, m_maxZoom})
		box->setRange(1, 23);
	//Queries for Wayback take several seconds per zoom level.
	m_minZoom->setValue(zoom);
	m_maxZoom->setValue(provider == Provider::Wayback ? zoom : std::min(23, zoom + 1));
	m_minZoom->setAccessibleName(tr("Lowest zoom level"));
	m_maxZoom->setAccessibleName(tr("Highest zoom level"));
	auto *queryButton = new QPushButton(Theme::icon(QStringLiteral("search")), tr("Query"), this);

	auto *options = new QHBoxLayout;
	options->addWidget(m_provider, 1);
	options->addSpacing(12);
	options->addWidget(new QLabel(tr("Zoom levels"), this));
	options->addWidget(m_minZoom);
	options->addWidget(new QLabel(QStringLiteral("–"), this));
	options->addWidget(m_maxZoom);
	options->addWidget(queryButton);

	m_results->setHeaderLabels({tr("Captured"), tr("Released"), tr("Source")});
	m_results->setAlternatingRowColors(true);
	m_results->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
	m_progress->setRange(0, 0);
	m_progress->setTextVisible(false);
	m_progress->setFixedHeight(6);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
	m_save = buttons->addButton(tr("Save as GeoJSON…"), QDialogButtonBox::ActionRole);
	QPushButton *copy = buttons->addButton(tr("Copy coordinates"), QDialogButtonBox::ActionRole);

	auto *layout = new QVBoxLayout(this);
	layout->addLayout(options);
	layout->addWidget(m_results, 1);
	layout->addWidget(m_progress);
	layout->addWidget(m_message);
	layout->addWidget(buttons);

	connect(queryButton, &QPushButton::clicked, this, &LocationDialog::query);
	connect(m_provider, &SegmentedControl::activated, this, &LocationDialog::query);
	connect(m_save, &QPushButton::clicked, this, &LocationDialog::save);
	connect(copy, &QPushButton::clicked, this, [this] { QApplication::clipboard()->setText(Geo::format(m_location)); });
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	query();
}

static QStringList createInfoArguments(Provider provider, LatLon location, int minZoom, int maxZoom)
{
	return QStringList{QStringLiteral("info"), QStringLiteral("--provider"), providerId(provider),
			   QStringLiteral("--location"), Geo::format(location, 7),
			   QStringLiteral("--min-zoom"), QString::number(minZoom), QStringLiteral("--max-zoom"), QString::number(maxZoom)}
		+ AppSettings::instance().commonArguments();
}

void LocationDialog::query()
{
	delete m_command;
	m_results->clear();
	m_message->clear();
	m_progress->show();
	m_save->setEnabled(false);
	const bool wayback = m_provider->currentIndex() == 1;
	m_results->setColumnHidden(1, !wayback);
	m_results->setColumnHidden(2, wayback);

	m_command = new CommandProcess(this);
	connect(m_command, &CommandProcess::eventReceived, this, [this](const QString &type, const QJsonObject &event) {
		if (type == QLatin1String("infoLevel"))
			addLevel(event);
	});
	connect(m_command, &CommandProcess::finished, this, [this](CommandProcess::Status status, const QString &error) {
		m_command->deleteLater();
		m_command = nullptr;
		m_progress->hide();
		m_save->setEnabled(m_results->topLevelItemCount() > 0);
		if (status == CommandProcess::Status::Failed)
			m_message->setText(error);
		else if (m_results->topLevelItemCount() == 0)
			m_message->setText(tr("There is no dated imagery with this zoom level here. Try a lower one."));
	});
	m_command->start(createInfoArguments(wayback ? Provider::Wayback : Provider::TimeMachine, m_location, std::min(m_minZoom->value(), m_maxZoom->value()), std::max(m_minZoom->value(), m_maxZoom->value())));
}

void LocationDialog::addLevel(const QJsonObject &level)
{
	const QJsonArray tiles = level[QStringLiteral("tiles")].toArray();
	auto *item = new QTreeWidgetItem(m_results);
	item->setText(0, tr("Zoom level %1 (%n dates)", nullptr, int(tiles.size())).arg(level[QStringLiteral("level")].toInt()));
	item->setToolTip(0, tr("Column %1, row %2").arg(level[QStringLiteral("column")].toInt()).arg(level[QStringLiteral("row")].toInt()));
	item->setFirstColumnSpanned(true);
	for (const QJsonValue &tile : tiles)
	{
		new QTreeWidgetItem(item, {tile[QStringLiteral("imageryDate")].toString(), tile[QStringLiteral("layerDate")].toString(),
									  tile[QStringLiteral("provider")].toString().remove(QStringLiteral("Image ")).simplified()});
	}
	item->setExpanded(true);
}

void LocationDialog::save()
{
	const QString file = QFileDialog::getSaveFileName(this, tr("Save as GeoJSON"), QStringLiteral("info.json"), QStringLiteral("GeoJSON (*.json *.geojson)"));
	if (file.isEmpty())
		return;
	//The backend would append to it.
	QFile::remove(file);
	auto *command = new CommandProcess(this);
	connect(command, &CommandProcess::finished, this, [this, command, file](CommandProcess::Status status, const QString &error) {
		command->deleteLater();
		m_message->setText(status == CommandProcess::Status::Succeeded ? tr("Saved to %1").arg(QDir::toNativeSeparators(file)) : error);
	});
	command->start(createInfoArguments(m_provider->currentIndex() == 1 ? Provider::Wayback : Provider::TimeMachine, m_location, std::min(m_minZoom->value(), m_maxZoom->value()), std::max(m_minZoom->value(), m_maxZoom->value()))
		+ QStringList{QStringLiteral("--output"), file});
}

//SettingsDialog

SettingsDialog::SettingsDialog(const QString &backendVersion, QWidget *parent)
	: QDialog(parent)
	, m_language(new QComboBox(this))
	, m_theme(new QComboBox(this))
	, m_proxyMode(new QComboBox(this))
	, m_proxyUrl(new QLineEdit(this))
	, m_cacheEnabled(new QCheckBox(tr("Keep downloaded tiles on disk"), this))
	, m_cacheDirectory(new QLineEdit(this))
	, m_cacheSize(createLabel({}, "secondary", this))
	, m_clearCache(createLinkButton(tr("Clear cache…"), this))
	, m_concurrency(new QSpinBox(this))
	, m_basemapUrl(new QLineEdit(this))
	, m_backend(new QLineEdit(this))
	, m_message(createLabel({}, "error", this))
{
	const AppSettings &settings = AppSettings::instance();
	setWindowTitle(tr("Settings"));
	setMinimumWidth(520);

	m_language->addItem(tr("System language"), QString());
	m_language->addItem(QStringLiteral("English"), QStringLiteral("en"));
	m_language->addItem(QStringLiteral("简体中文"), QStringLiteral("zh_CN"));
	m_language->setCurrentIndex(std::max(0, m_language->findData(settings.language())));
	m_theme->addItems({tr("Same as system"), tr("Light"), tr("Dark")});
	m_theme->setCurrentIndex(int(settings.theme()));

	m_proxyMode->addItems({tr("Use system settings"), tr("No proxy"), tr("Manual")});
	m_proxyMode->setCurrentIndex(int(settings.proxyMode()));
	m_proxyUrl->setText(settings.proxyUrl());
	m_proxyUrl->setPlaceholderText(QStringLiteral("http://127.0.0.1:7890, socks5://127.0.0.1:1080"));

	m_cacheEnabled->setChecked(settings.cacheEnabled());
	m_cacheDirectory->setText(QDir::toNativeSeparators(settings.cacheDirectory()));
	m_concurrency->setRange(0, QThread::idealThreadCount());
	m_concurrency->setSpecialValueText(tr("Automatic"));
	m_concurrency->setValue(settings.concurrency());
	m_concurrency->setToolTip(tr("Lower this if the provider starts to reject requests."));

	m_basemapUrl->setText(settings.customBasemapUrl());
	m_basemapUrl->setPlaceholderText(QStringLiteral("https://example.com/{z}/{x}/{y}.png"));
	m_backend->setText(settings.backendOverride());
	const QString found = settings.backendPath();
	m_backend->setPlaceholderText(found.isEmpty() ? tr("Not found") : QDir::toNativeSeparators(found));

	const auto createBrowseRow = [this](QLineEdit *edit, bool directory) {
		auto *row = new QWidget(this);
		auto *layout = new QHBoxLayout(row);
		layout->setContentsMargins(0, 0, 0, 0);
		layout->addWidget(edit);
		auto *browse = createToolButton(QStringLiteral("folder"), tr("Browse…"), row);
		layout->addWidget(browse);
		connect(browse, &QToolButton::clicked, this, [this, edit, directory] {
			const QString path = directory ? QFileDialog::getExistingDirectory(this, {}, edit->text()) : QFileDialog::getOpenFileName(this, {}, edit->text());
			if (!path.isEmpty())
				edit->setText(QDir::toNativeSeparators(path));
		});
		return row;
	};

	auto *cacheRow = new QHBoxLayout;
	cacheRow->addWidget(m_cacheSize, 1);
	cacheRow->addWidget(m_clearCache);

	auto *form = new QFormLayout;
	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	form->setVerticalSpacing(8);
	form->addRow(tr("Language"), m_language);
	form->addRow(tr("Theme"), m_theme);
	form->addRow(createSeparator(this));
	form->addRow(tr("Proxy"), m_proxyMode);
	form->addRow({}, m_proxyUrl);
	form->addRow(tr("Parallel downloads"), m_concurrency);
	form->addRow(createSeparator(this));
	form->addRow(tr("Cache"), m_cacheEnabled);
	form->addRow(tr("Cache folder"), createBrowseRow(m_cacheDirectory, true));
	form->addRow({}, cacheRow);
	form->addRow(createSeparator(this));
	form->addRow(tr("Custom basemap"), m_basemapUrl);
	form->addRow(tr("Command line program"), createBrowseRow(m_backend, false));
	if (!backendVersion.isEmpty())
		form->addRow({}, createLabel(tr("Version %1").arg(backendVersion), "secondary", this));

	auto *layout = new QVBoxLayout(this);
	layout->addLayout(form);
	layout->addWidget(m_message);
	layout->addStretch(1);
	layout->addWidget(createButtons(this, tr("Save"), &m_ok));

	connect(m_proxyMode, &QComboBox::currentIndexChanged, this, &SettingsDialog::validate);
	for (QLineEdit *edit : {m_proxyUrl, m_basemapUrl, m_backend, m_cacheDirectory})
		connect(edit, &QLineEdit::textChanged, this, &SettingsDialog::validate);
	connect(m_cacheDirectory, &QLineEdit::editingFinished, this, &SettingsDialog::updateCacheSize);
	connect(m_clearCache, &QPushButton::clicked, this, [this] {
		if (QMessageBox::question(this, tr("Clear cache"), tr("Delete all downloaded tiles from this folder?\n\n%1\n\nThey have to be downloaded again when they are needed.").arg(m_cacheDirectory->text())) != QMessageBox::Yes)
			return;
		//The backend names files by the hash of their URL. Don't touch anything else in case the wrong folder was chosen.
		static const QRegularExpression cachedFile(QStringLiteral("^[0-9A-F]{40}$"));
		QDirIterator files(m_cacheDirectory->text(), QDir::Files);
		while (files.hasNext())
		{
			files.next();
			if (cachedFile.match(files.fileName()).hasMatch())
				QFile::remove(files.filePath());
		}
		updateCacheSize();
	});
	updateCacheSize();
	validate();
}

void SettingsDialog::updateCacheSize()
{
	//There may be hundreds of thousands of files.
	const QString directory = m_cacheDirectory->text();
	m_cacheSize->setText(tr("Calculating size…"));
	const auto size = std::make_shared<qint64>(0);
	QThread *thread = QThread::create([directory, size] {
		QDirIterator files(directory, QDir::Files);
		while (files.hasNext())
		{
			files.next();
			*size += files.fileInfo().size();
		}
	});
	connect(thread, &QThread::finished, thread, &QObject::deleteLater);
	connect(thread, &QThread::finished, this, [this, size, directory] {
		if (directory == m_cacheDirectory->text())
			m_cacheSize->setText(tr("%1 in use").arg(formatFileSize(double(*size))));
	});
	thread->start();
}

void SettingsDialog::validate()
{
	const bool manualProxy = m_proxyMode->currentIndex() == int(AppSettings::ProxyMode::Manual);
	m_proxyUrl->setEnabled(manualProxy);

	QString message;
	const QUrl proxy(m_proxyUrl->text().trimmed());
	static const QStringList schemes{QStringLiteral("http"), QStringLiteral("https"), QStringLiteral("socks5"), QStringLiteral("socks4")};
	if (manualProxy && (!schemes.contains(proxy.scheme()) || proxy.host().isEmpty()))
		message = tr("Enter the proxy as http://host:port or socks5://host:port.");
	else if (const QString url = m_basemapUrl->text().trimmed(); !url.isEmpty() && !(url.contains(QLatin1String("{x}")) && url.contains(QLatin1String("{y}")) && url.contains(QLatin1String("{z}"))))
		message = tr("The basemap's URL must contain {x}, {y}, and {z}.");
	else if (const QString backend = m_backend->text().trimmed(); !backend.isEmpty() && !QFileInfo(backend).isExecutable())
		message = tr("The command line program doesn't exist or is not executable.");
	else if (m_cacheDirectory->text().trimmed().isEmpty())
		message = tr("Choose a cache folder.");
	m_message->setText(message);
	m_message->setVisible(!message.isEmpty());
	m_ok->setEnabled(message.isEmpty());
}

void SettingsDialog::accept()
{
	AppSettings &settings = AppSettings::instance();
	const QString language = m_language->currentData().toString();
	const bool languageChanged = language != settings.language();
	settings.setLanguage(language);
	settings.setTheme(AppSettings::Theme(m_theme->currentIndex()));
	settings.setProxy(AppSettings::ProxyMode(m_proxyMode->currentIndex()), m_proxyUrl->text().trimmed());
	settings.setCacheEnabled(m_cacheEnabled->isChecked());
	if (const QString directory = QDir::fromNativeSeparators(m_cacheDirectory->text().trimmed()); directory != settings.cacheDirectory())
		settings.setCacheDirectory(directory);
	settings.setConcurrency(m_concurrency->value());
	settings.setCustomBasemapUrl(m_basemapUrl->text().trimmed());
	settings.setBackendOverride(QDir::fromNativeSeparators(m_backend->text().trimmed()));
	QDialog::accept();
	settings.notifyChanged();
	if (languageChanged)
		QMessageBox::information(parentWidget(), tr("Settings"), tr("The language changes when you start the application again."));
}
