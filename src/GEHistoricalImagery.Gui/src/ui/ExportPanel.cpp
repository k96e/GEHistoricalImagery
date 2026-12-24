#include "ExportPanel.h"

#include "Theme.h"
#include "Widgets.h"

#include <QBoxLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QDir>
#include <QDoubleValidator>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QRegularExpression>
#include <QStandardPaths>

static const QString DefaultFileNameFormat = QStringLiteral("z={Z}-Col={c}-Row={r}.jpg");
static const QString DefaultName = QStringLiteral("{provider}_{date}_z{zoom}");

static QToolButton *createTokenMenu(QLineEdit *edit, const QVector<QPair<QString, QString>> &tokens, QWidget *parent)
{
	auto *button = createToolButton(QStringLiteral("plus"), QObject::tr("Insert placeholder"), parent);
	auto *menu = new QMenu(button);
	for (const auto &[token, description] : tokens)
	{
		menu->addAction(token + QStringLiteral("   ") + description, edit, [edit, token = token] {
			edit->insert(token);
			edit->setFocus();
		});
	}
	button->setMenu(menu);
	button->setPopupMode(QToolButton::InstantPopup);
	button->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; } QToolButton[popupMode=\"2\"] { padding-right: 5px; }"));
	return button;
}

static QWidget *createRow(std::initializer_list<QWidget *> widgets, QWidget *parent)
{
	auto *row = new QWidget(parent);
	auto *layout = new QHBoxLayout(row);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(4);
	bool first = true;
	for (QWidget *widget : widgets)
	{
		layout->addWidget(widget, first ? 1 : 0);
		//The buttons must not make the row higher than others.
		if (!first)
			widget->setFixedHeight((*widgets.begin())->sizeHint().height());
		first = false;
	}
	return row;
}

static void setRowVisible(QFormLayout *form, QWidget *field, bool visible)
{
	field->setVisible(visible);
	if (QWidget *label = form->labelForField(field))
		label->setVisible(visible);
}

ExportPanel::ExportPanel(Session *session, QWidget *parent)
	: QWidget(parent)
	, m_session(session)
	, m_type(new SegmentedControl({tr("Single image"), tr("Folder of tiles")}, this))
	, m_form(new QFormLayout)
	, m_format(new QComboBox(this))
	, m_dateMatch(new QComboBox(this))
	, m_multipleDates(new QComboBox(this))
	, m_folder(new QLineEdit(this))
	, m_name(new QLineEdit(this))
	, m_preview(new ElidedLabel(Qt::ElideMiddle, this))
	, m_footer(new QWidget(this))
	, m_problem(createLabel({}, "error", m_footer))
	, m_export(withRole(new QPushButton(m_footer), "primary"))
	, m_copy(createToolButton(QStringLiteral("terminal"), tr("Copy the equivalent command line"), m_footer))
{
	const auto narrow = [](QComboBox *box) {
		box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
		box->setMinimumContentsLength(12);
	};
	for (QComboBox *box : {m_format, m_dateMatch, m_multipleDates})
		narrow(box);

	m_dateMatch->addItem(tr("Use the closest date"), int(DateMatch::Closest));
	m_dateMatch->addItem(tr("Use the closest earlier date"), int(DateMatch::ClosestBefore));
	m_dateMatch->addItem(tr("Use the closest later date"), int(DateMatch::ClosestAfter));
	m_dateMatch->addItem(tr("Leave empty"), int(DateMatch::Exact));
	m_dateMatch->setToolTip(tr("What to do where there is no imagery from the selected date. The preview shows the result."));
	m_multipleDates->addItem(tr("Export separately"), false);
	m_multipleDates->addItem(tr("Merge into one"), true);
	m_multipleDates->setToolTip(tr("Merging uses, for each tile, the imagery which is closest to any of the dates."));

	auto *browse = createToolButton(QStringLiteral("folder"), tr("Choose folder…"), this);
	connect(browse, &QToolButton::clicked, this, [this] {
		if (const QString folder = QFileDialog::getExistingDirectory(this, tr("Save to"), m_folder->text()); !folder.isEmpty())
			m_folder->setText(QDir::toNativeSeparators(folder));
	});
	auto *nameTokens = createTokenMenu(m_name, {{QStringLiteral("{date}"), tr("Imagery date")}, {QStringLiteral("{provider}"), tr("Provider")}, {QStringLiteral("{zoom}"), tr("Zoom level")}, {QStringLiteral("{name}"), tr("Region name")}}, this);
	setRole(m_preview, "secondary");

	m_form->setContentsMargins(0, 0, 0, 0);
	m_form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	m_form->setHorizontalSpacing(10);
	m_form->setVerticalSpacing(6);
	m_form->addRow(tr("Format"), m_format);
	m_form->addRow(tr("Gaps"), m_dateMatch);
	m_form->addRow(tr("Dates"), m_multipleDates);
	m_form->addRow(tr("Save to"), createRow({m_folder, browse}, this));
	m_form->addRow(tr("Name"), createRow({m_name, nameTokens}, this));
	m_form->addRow({}, m_preview);
	m_preview->hide();

	//Advanced options
	auto *advanced = new QWidget(this);
	m_advancedForm = new QFormLayout(advanced);
	m_advancedForm->setContentsMargins(0, 0, 0, 0);
	m_advancedForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	m_advancedForm->setHorizontalSpacing(10);
	m_advancedForm->setVerticalSpacing(6);

	m_spatialReference = new QComboBox(advanced);
	narrow(m_spatialReference);
	m_spatialReference->setEditable(true);
	m_spatialReference->setInsertPolicy(QComboBox::NoInsert);
	m_spatialReference->setToolTip(tr("Choose a coordinate system, or enter an EPSG code (EPSG:####) or the path of a projection file"));

	m_creationOptions = new QLineEdit(advanced);
	m_creationOptions->setPlaceholderText(QStringLiteral("COMPRESS=LZW BIGTIFF=YES"));
	m_creationOptions->setToolTip(tr("GDAL creation options, separated by spaces"));

	const auto createNumber = [advanced](const QString &name, const QString &value) {
		auto *edit = new QLineEdit(value, advanced);
		auto *validator = new QDoubleValidator(edit);
		validator->setLocale(QLocale::c());
		validator->setNotation(QDoubleValidator::StandardNotation);
		validator->setDecimals(12);
		edit->setValidator(validator);
		edit->setToolTip(name);
		edit->setAccessibleName(name);
		return edit;
	};
	m_scale = createNumber(tr("Scale factor of the geotransform"), QStringLiteral("1"));
	m_offsetX = createNumber(tr("X offset of the geotransform"), QStringLiteral("0"));
	m_offsetY = createNumber(tr("Y offset of the geotransform"), QStringLiteral("0"));
	m_scaleFirst = new QCheckBox(tr("Scale before offsetting"), advanced);
	m_transform = new QWidget(advanced);
	auto *offsets = new QHBoxLayout(m_transform);
	offsets->setContentsMargins(0, 0, 0, 0);
	offsets->addWidget(m_offsetX);
	offsets->addWidget(m_offsetY);

	m_fileNameFormat = new QLineEdit(DefaultFileNameFormat, advanced);
	m_fileNameFormatRow = createRow({m_fileNameFormat, createTokenMenu(m_fileNameFormat,
		{{QStringLiteral("{Z}"), tr("Zoom level")}, {QStringLiteral("{c}"), tr("Column within the region")}, {QStringLiteral("{r}"), tr("Row within the region")},
			{QStringLiteral("{C}"), tr("Global column")}, {QStringLiteral("{R}"), tr("Global row")}, {QStringLiteral("{D}"), tr("Capture date")}, {QStringLiteral("{LD}"), tr("Release date (Wayback only)")}}, advanced)}, advanced);
	m_worldFiles = new QCheckBox(tr("Write a world file for each tile"), advanced);
	m_database = new QLineEdit(advanced);
	m_database->setPlaceholderText(tr("None"));
	m_database->setToolTip(tr("SQLite database which records the location, date, and file name of each tile"));
	auto *browseDatabase = createToolButton(QStringLiteral("folder"), tr("Choose file…"), advanced);
	connect(browseDatabase, &QToolButton::clicked, this, [this] {
		//Tiles are added to existing databases.
		const QString file = QFileDialog::getSaveFileName(this, tr("Tile database"), m_folder->text() + QStringLiteral("/tiles.sqlite3"), QStringLiteral("SQLite (*.sqlite3 *.sqlite *.db)"), nullptr, QFileDialog::DontConfirmOverwrite);
		if (!file.isEmpty())
			m_database->setText(QDir::toNativeSeparators(file));
	});
	m_databaseRow = createRow({m_database, browseDatabase}, advanced);

	m_advancedForm->addRow(tr("Projection"), m_spatialReference);
	m_advancedForm->addRow(tr("Options"), m_creationOptions);
	m_advancedForm->addRow(tr("Scale"), m_scale);
	m_advancedForm->addRow(tr("Offset X, Y"), m_transform);
	m_advancedForm->addRow({}, m_scaleFirst);
	m_advancedForm->addRow(tr("Tile names"), m_fileNameFormatRow);
	m_advancedForm->addRow(tr("Database"), m_databaseRow);
	m_advancedForm->addRow({}, m_worldFiles);
	m_advanced = new CollapsibleSection(tr("Advanced"), advanced, this);

	auto *buttons = new QHBoxLayout;
	m_export->setIcon(Theme::iconOnAccent(QStringLiteral("save")));
	buttons->addWidget(m_export, 1);
	buttons->addWidget(m_copy);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(8);
	layout->addWidget(createLabel(tr("Export"), "heading", this));
	layout->addWidget(m_type);
	layout->addLayout(m_form);
	layout->addWidget(m_advanced);

	auto *footerLayout = new QVBoxLayout(m_footer);
	footerLayout->setContentsMargins(0, 0, 0, 0);
	footerLayout->addWidget(m_problem);
	footerLayout->addLayout(buttons);

	connect(m_type, &SegmentedControl::activated, this, &ExportPanel::updateState);
	connect(m_format, &QComboBox::activated, this, [this] { m_preferredFormat = m_format->currentData().toString(); });
	for (QComboBox *box : {m_format, m_multipleDates, m_spatialReference})
		connect(box, &QComboBox::currentTextChanged, this, &ExportPanel::updateState);
	for (QLineEdit *edit : {m_folder, m_name, m_creationOptions, m_scale, m_offsetX, m_offsetY, m_fileNameFormat, m_database})
		connect(edit, &QLineEdit::textChanged, this, &ExportPanel::updateState);
	connect(m_dateMatch, &QComboBox::activated, this, [this] { m_session->setDateMatch(DateMatch(m_dateMatch->currentData().toInt())); });
	connect(m_export, &QPushButton::clicked, this, &ExportPanel::exportRequested);
	connect(m_copy, &QToolButton::clicked, this, &ExportPanel::copyCommandRequested);

	connect(session, &Session::backendReady, this, &ExportPanel::updateFormats);
	connect(session, &Session::regionChanged, this, [this] {
		updateSpatialReferences();
		updateState();
	});
	for (const auto signal : {&Session::checkedChanged, &Session::datesChanged, &Session::zoomChanged, &Session::providerChanged, &Session::statsChanged})
		connect(session, signal, this, &ExportPanel::updateState);

	updateFormats();
	updateSpatialReferences();
	restoreState();
	updateState();
}

void ExportPanel::updateFormats()
{
	//The formats which make sense for aerial imagery come first.
	static const QVector<QPair<QString, QString>> common{
		{QStringLiteral("GTiff"), tr("GeoTIFF")},
		{QStringLiteral("COG"), tr("Cloud Optimized GeoTIFF")},
		{QStringLiteral("JPEG"), QStringLiteral("JPEG")},
		{QStringLiteral("PNG"), QStringLiteral("PNG")},
		{QStringLiteral("WEBP"), QStringLiteral("WebP")},
		{QStringLiteral("JP2OpenJPEG"), QStringLiteral("JPEG 2000")},
		{QStringLiteral("GPKG"), QStringLiteral("GeoPackage")},
		{QStringLiteral("MBTiles"), QStringLiteral("MBTiles")},
		{QStringLiteral("PDF"), tr("Geospatial PDF")},
	};
	//They need a server, have several files or limitations which make them useless here
	static const QStringList unsupported{QStringLiteral("MEM"), QStringLiteral("WMS"), QStringLiteral("WMTS"), QStringLiteral("NGW"), QStringLiteral("PostGISRaster"), QStringLiteral("VRT")};

	const auto &available = m_session->rasterFormats();
	const auto find = [&available](const QString &name) {
		return std::find_if(available.cbegin(), available.cend(), [&name](const RasterFormat &f) { return f.name == name; });
	};

	const QSignalBlocker blocker(m_format);
	m_format->clear();
	for (const auto &[name, label] : common)
	{
		//Until the backend answers
		if (available.isEmpty() ? name == QLatin1String("GTiff") : find(name) != available.cend())
			m_format->addItem(label, name);
	}
	bool hasSeparator = false;
	for (const RasterFormat &format : available)
	{
		if (m_format->findData(format.name) >= 0 || unsupported.contains(format.name) || format.extensions.isEmpty())
			continue;
		if (!std::exchange(hasSeparator, true))
			m_format->insertSeparator(m_format->count());
		m_format->addItem(format.description, format.name);
	}
	if (const int index = m_format->findData(m_preferredFormat); index >= 0)
		m_format->setCurrentIndex(index);
	updateState();
}

void ExportPanel::updateSpatialReferences()
{
	const QString current = m_spatialReference->currentText();
	const bool wasUtm = m_spatialReference->currentData().toString() == QLatin1String("utm");

	const QSignalBlocker blocker(m_spatialReference);
	m_spatialReference->clear();
	m_spatialReference->addItem(tr("Original"));
	if (!m_session->region().isEmpty())
	{
		const int epsg = Geo::utmEpsg(m_session->region().center());
		const QString zone = QStringLiteral("%1%2").arg(epsg % 100).arg(epsg < 32700 ? QLatin1Char('N') : QLatin1Char('S'));
		m_spatialReference->addItem(QStringLiteral("EPSG:%1 – UTM %2").arg(epsg).arg(zone), QStringLiteral("utm"));
	}
	m_spatialReference->addItem(QStringLiteral("EPSG:4326 – WGS 84"));
	m_spatialReference->addItem(QStringLiteral("EPSG:3857 – Web Mercator"));
	m_spatialReference->addItem(QStringLiteral("EPSG:4490 – CGCS2000"));

	//Adjust the zone if the region has moved
	int index = wasUtm ? m_spatialReference->findData(QStringLiteral("utm")) : m_spatialReference->findText(current);
	if (index < 0 && (wasUtm || current.isEmpty()))
		index = 0;
	if (index >= 0)
		m_spatialReference->setCurrentIndex(index);
	else
		m_spatialReference->setEditText(current);
}

QString ExportPanel::extension() const
{
	const QString format = m_format->currentData().toString();
	for (const RasterFormat &f : m_session->rasterFormats())
	{
		if (f.name == format && !f.extensions.isEmpty())
			return format == QLatin1String("GTiff") || format == QLatin1String("COG") ? QStringLiteral("tif") : f.extensions.first();
	}
	return QStringLiteral("tif");
}

bool ExportPanel::mergesDates() const
{
	return m_session->provider() == Provider::TimeMachine && m_multipleDates->currentData().toBool();
}

QVector<ExportRequest> ExportPanel::createRequests(QString *error) const
{
	const auto fail = [error](const QString &message) {
		if (error)
			*error = message;
		return QVector<ExportRequest>();
	};
	const QVector<QDate> dates = m_session->exportDates();
	if (m_session->region().isEmpty() || !m_session->regionError().isEmpty() || dates.isEmpty())
		return fail({});

	ExportRequest request;
	request.type = m_type->currentIndex() == 0 ? ExportRequest::Type::Image : ExportRequest::Type::Tiles;
	request.provider = m_session->provider();
	request.region = m_session->region();
	request.zoom = m_session->zoom();
	request.dateMatch = m_session->dateMatch();
	request.concurrency = AppSettings::instance().concurrency();
	request.format = m_format->currentData().toString();

	//The items have descriptions after the code
	QString spatialReference = m_spatialReference->currentText().trimmed();
	if (m_spatialReference->findText(spatialReference) >= 0)
		spatialReference = spatialReference == m_spatialReference->itemText(0) ? QString() : spatialReference.section(QLatin1Char(' '), 0, 0);
	if (static const QRegularExpression number(QStringLiteral("^\\d+$")); number.match(spatialReference).hasMatch())
		spatialReference.prepend(QLatin1String("EPSG:"));
	request.targetSpatialReference = spatialReference;

	if (request.type == ExportRequest::Type::Image)
	{
		static const QRegularExpression whitespace(QStringLiteral("\\s+")), option(QStringLiteral("^[^=]+=[^=]+$"));
		request.creationOptions = m_creationOptions->text().split(whitespace, Qt::SkipEmptyParts);
		for (const QString &o : request.creationOptions)
		{
			if (!option.match(o).hasMatch())
				return fail(tr("Options must be in the format NAME=VALUE: %1").arg(o));
		}
		bool ok[3];
		request.scale = m_scale->text().toDouble(&ok[0]);
		request.offsetX = m_offsetX->text().toDouble(&ok[1]);
		request.offsetY = m_offsetY->text().toDouble(&ok[2]);
		if (!ok[0] || !ok[1] || !ok[2] || request.scale == 0)
			return fail(tr("Scale and offset must be numbers, and the scale can't be zero."));
		request.scaleFirst = m_scaleFirst->isChecked();
	}
	else
	{
		request.fileNameFormat = m_fileNameFormat->text().trimmed();
		static const QRegularExpression invalid(QStringLiteral("[<>:\"/\\\\|?*]"));
		if (!request.fileNameFormat.contains(QLatin1String("{c}"), Qt::CaseInsensitive) || !request.fileNameFormat.contains(QLatin1String("{r}"), Qt::CaseInsensitive))
			return fail(tr("Tile names must contain a column ({c} or {C}) and a row ({r} or {R})."));
		if (request.fileNameFormat.contains(invalid))
			return fail(tr("Tile names can't contain any of these characters: %1").arg(QStringLiteral("< > : \" / \\ | ? *")));
		request.worldFiles = m_worldFiles->isChecked();
		request.databaseFile = m_database->text().trimmed();
	}

	const QString folder = m_folder->text().trimmed();
	if (folder.isEmpty())
		return fail(tr("Choose a folder to save to."));

	QVector<QVector<QDate>> groups;
	if (mergesDates())
		groups.append(dates);
	else
		for (const QDate &date : dates)
			groups.append({date});

	QVector<ExportRequest> requests;
	QSet<QString> outputs;
	for (const QVector<QDate> &group : groups)
	{
		request.dates = group;
		QString name = expandFileName(m_name->text().trimmed(), group, request.provider, request.zoom, m_session->region().name());
		if (groups.size() > 1 && outputs.contains(name))
			name += QLatin1Char('_') + isoDate(group.first());
		outputs.insert(name);
		if (request.type == ExportRequest::Type::Image)
			name += QLatin1Char('.') + extension();
		request.output = QDir::toNativeSeparators(QDir(folder).filePath(name));
		requests.append(request);
	}
	return requests;
}

void ExportPanel::updateState()
{
	const bool image = m_type->currentIndex() == 0;
	const bool timeMachine = m_session->provider() == Provider::TimeMachine;
	const int dateCount = int(m_session->exportDates().size());

	setRowVisible(m_form, m_format, image);
	setRowVisible(m_form, m_dateMatch, timeMachine);
	setRowVisible(m_form, m_multipleDates, timeMachine && dateCount > 1);
	setRowVisible(m_advancedForm, m_creationOptions, image);
	setRowVisible(m_advancedForm, m_scale, image);
	setRowVisible(m_advancedForm, m_transform, image);
	setRowVisible(m_advancedForm, m_scaleFirst, image);
	setRowVisible(m_advancedForm, m_fileNameFormatRow, !image);
	setRowVisible(m_advancedForm, m_databaseRow, !image);
	setRowVisible(m_advancedForm, m_worldFiles, !image);

	QString error;
	const QVector<ExportRequest> requests = createRequests(&error);
	m_problem->setText(error);
	m_problem->setVisible(!error.isEmpty());
	m_export->setEnabled(!requests.isEmpty());
	m_copy->setEnabled(!requests.isEmpty());

	if (requests.isEmpty())
	{
		m_export->setText(tr("Export"));
		m_preview->hide();
		return;
	}
	m_export->setText(m_session->checkedCount() > 1 ? tr("Export %n dates", nullptr, dateCount) : tr("Export %1").arg(isoDate(requests.first().dates.first())));
	QString preview = QDir::fromNativeSeparators(requests.first().output).section(QLatin1Char('/'), -1);
	if (!image)
		preview += QLatin1Char('/');
	if (requests.size() > 1)
		preview = tr("%1 and %n more", nullptr, int(requests.size()) - 1).arg(preview);
	m_preview->setFullText(preview);
	m_preview->show();
}

void ExportPanel::saveState() const
{
	AppSettings &settings = AppSettings::instance();
	settings.setValue(QStringLiteral("export/type"), m_type->currentIndex());
	settings.setValue(QStringLiteral("export/format"), m_preferredFormat);
	settings.setValue(QStringLiteral("export/dateMatch"), int(m_session->dateMatch()));
	settings.setValue(QStringLiteral("export/merge"), m_multipleDates->currentIndex());
	settings.setValue(QStringLiteral("export/folder"), m_folder->text());
	settings.setValue(QStringLiteral("export/name"), m_name->text());
	settings.setValue(QStringLiteral("export/tileNames"), m_fileNameFormat->text());
	settings.setValue(QStringLiteral("export/worldFiles"), m_worldFiles->isChecked());
	settings.setValue(QStringLiteral("export/creationOptions"), m_creationOptions->text());
	settings.setValue(QStringLiteral("export/advanced"), m_advanced->isExpanded());
	//The projection, scale, and offset only make sense for the current region.
}

void ExportPanel::restoreState()
{
	const AppSettings &settings = AppSettings::instance();
	const QString pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
	const QString defaultFolder = QDir::toNativeSeparators((pictures.isEmpty() ? QDir::homePath() : pictures) + QStringLiteral("/GEHistoricalImagery"));

	m_type->setCurrentIndex(qBound(0, settings.value(QStringLiteral("export/type"), 0).toInt(), 1));
	m_preferredFormat = settings.value(QStringLiteral("export/format"), QStringLiteral("GTiff")).toString();
	m_dateMatch->setCurrentIndex(std::max(0, m_dateMatch->findData(settings.value(QStringLiteral("export/dateMatch"), 0).toInt())));
	m_session->setDateMatch(DateMatch(m_dateMatch->currentData().toInt()));
	m_multipleDates->setCurrentIndex(qBound(0, settings.value(QStringLiteral("export/merge"), 0).toInt(), 1));
	m_folder->setText(settings.value(QStringLiteral("export/folder"), defaultFolder).toString());
	m_name->setText(settings.value(QStringLiteral("export/name"), DefaultName).toString());
	m_fileNameFormat->setText(settings.value(QStringLiteral("export/tileNames"), DefaultFileNameFormat).toString());
	m_worldFiles->setChecked(settings.value(QStringLiteral("export/worldFiles"), false).toBool());
	m_creationOptions->setText(settings.value(QStringLiteral("export/creationOptions")).toString());
	m_advanced->setExpanded(settings.value(QStringLiteral("export/advanced"), false).toBool());
}
