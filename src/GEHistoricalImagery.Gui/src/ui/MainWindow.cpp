#include "MainWindow.h"

#include "DateList.h"
#include "DatesPanel.h"
#include "ExportPanel.h"
#include "RegionPanel.h"
#include "SearchBox.h"
#include "TaskPanel.h"
#include "Theme.h"
#include "Timeline.h"
#include "Widgets.h"

#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonDocument>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressDialog>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSplitter>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>

static constexpr int MaxPreviewLayers = 10;
/// Merging more rectangles into one outline takes too long
static constexpr int MaxOutlineRects = 4000;

MainWindow::MainWindow(QWidget *parent)
	: QMainWindow(parent)
	, m_session(new Session(this))
	, m_queue(new JobQueue(this))
	, m_map(new MapView(this))
{
	setWindowTitle(QStringLiteral("GEHistoricalImagery"));
	setAcceptDrops(true);
	createActions();

	m_taskPanel = new TaskPanel(m_queue, this);
	m_verticalSplitter = new QSplitter(Qt::Vertical, this);
	m_verticalSplitter->setHandleWidth(1);
	m_verticalSplitter->setChildrenCollapsible(false);
	m_verticalSplitter->addWidget(createMapArea());
	m_verticalSplitter->addWidget(m_taskPanel);
	m_verticalSplitter->setStretchFactor(0, 1);
	m_verticalSplitter->setSizes({600, 150});
	m_taskPanel->hide();

	m_horizontalSplitter = new QSplitter(Qt::Horizontal, this);
	m_horizontalSplitter->setHandleWidth(1);
	m_horizontalSplitter->setChildrenCollapsible(false);
	m_horizontalSplitter->addWidget(m_verticalSplitter);
	m_horizontalSplitter->addWidget(createSidebar());
	m_horizontalSplitter->setStretchFactor(0, 1);
	m_horizontalSplitter->setSizes({900, 350});
	setCentralWidget(m_horizontalSplitter);

	m_cursorLabel = new QLabel(this);
	m_zoomLabel = new QLabel(this);
	m_tasksButton = createLinkButton({}, this);
	m_tasksButton->hide();
	statusBar()->addWidget(m_cursorLabel);
	statusBar()->addWidget(m_zoomLabel);
	statusBar()->addPermanentWidget(m_tasksButton);

	//Map
	connect(m_map, &MapView::regionEdited, this, [this](const Region &region) {
		//The searched place has been found. Its marker would only hide the imagery.
		m_map->setMarker({});
		setRegion(region, false);
	});
	connect(m_map, &MapView::contextMenuRequested, this, &MainWindow::showMapMenu);
	connect(m_map, &MapView::cursorMoved, this, [this](LatLon position) {
		position.lon -= 360 * std::floor((position.lon + 180) / 360);
		m_cursorLabel->setText(QStringLiteral("%1, %2").arg(position.lat, 0, 'f', 6).arg(position.lon, 0, 'f', 6));
	});
	connect(m_map, &MapView::cursorLeft, m_cursorLabel, &QLabel::clear);
	connect(m_map, &MapView::viewportChanged, this, [this] { m_zoomLabel->setText(tr("Map zoom %1").arg(m_map->zoom(), 0, 'f', 1)); });
	connect(m_map, &MapView::previewPainted, this, &MainWindow::updatePreviewStatus, Qt::QueuedConnection);
	connect(m_map, &MapView::toolChanged, this, [this](MapView::Tool tool) {
		(tool == MapView::Tool::Rectangle ? m_rectangleAction : tool == MapView::Tool::Polygon ? m_polygonAction : m_panAction)->setChecked(true);
		m_welcome->setVisible(tool == MapView::Tool::Pan && m_session->region().isEmpty());
	});

	//Session
	connect(m_session, &Session::regionChanged, this, [this] {
		const Region &region = m_session->region();
		m_map->setRegion(region);
		m_welcome->setVisible(region.isEmpty() && m_map->tool() == MapView::Tool::Pan);
		m_clearAction->setEnabled(!region.isEmpty());
		m_saveRegionAction->setEnabled(!region.isEmpty());
		updatePreview();
	});
	for (const auto signal : {&Session::currentChanged, &Session::comparedChanged, &Session::zoomChanged, &Session::dateMatchChanged})
		connect(m_session, signal, this, &MainWindow::updatePreview);
	connect(m_session, &Session::datesChanged, this, &MainWindow::updateCompareControls);
	connect(m_session->service(), &ServiceClient::unavailable, this, [this](const QString &message) {
		m_banner->showMessage(message, tr("Settings"), [this] { showSettings(); });
	});

	//Exports
	connect(m_queue, &JobQueue::jobAdded, m_taskPanel, &QWidget::show);
	connect(m_taskPanel, &TaskPanel::closeRequested, m_taskPanel, &QWidget::hide);
	connect(m_taskPanel, &TaskPanel::showOnMapRequested, this, &MainWindow::showJobOnMap);
	connect(m_tasksButton, &QPushButton::clicked, this, [this] { m_taskPanel->setVisible(!m_taskPanel->isVisible()); });
	const auto updateTasks = [this] {
		const int active = m_queue->activeCount(), count = int(m_queue->jobs().size());
		m_tasksButton->setVisible(count > 0);
		m_tasksButton->setText(active > 0 ? tr("%n exports running", nullptr, active) : tr("%n exports finished", nullptr, count));
		if (count == 0)
			m_taskPanel->hide();
	};
	connect(m_queue, &JobQueue::jobAdded, this, updateTasks);
	connect(m_queue, &JobQueue::jobRemoved, this, updateTasks);
	connect(m_queue, &JobQueue::jobFinished, this, updateTasks);
	connect(m_queue, &JobQueue::idle, this, [this] {
		if (m_closing)
			close();
		else if (!isActiveWindow())
			QApplication::alert(this);
	});

	connect(&AppSettings::instance(), &AppSettings::changed, this, [this] {
		const AppSettings &settings = AppSettings::instance();
		Theme::apply(settings.theme());
		settings.applyProxy();
		m_banner->hide();
		updateBasemaps();
		//The backend may use a different cache or proxy now.
		for (PreviewLayer *layer : std::as_const(m_previewLayers))
			layer->retryFailed();
		m_session->connectBackend();
	});

	restoreState();
	m_session->connectBackend();
	m_map->setFocus();
}

void MainWindow::createActions()
{
	auto *toolBar = new QToolBar(tr("Tools"), this);
	toolBar->setObjectName(QStringLiteral("tools"));
	toolBar->setMovable(false);
	toolBar->setIconSize({20, 20});
	addToolBar(toolBar);
	setContextMenuPolicy(Qt::NoContextMenu);

	auto *search = new SearchBox(this);
	toolBar->addWidget(search);
	toolBar->addSeparator();
	connect(search, &SearchBox::locationFound, this, [this](LatLon location, double zoom) {
		m_map->setMarker(location);
		m_map->setView(location, zoom);
		m_map->setFocus();
	});
	connect(search, &SearchBox::placeFound, this, [this](LatLon location, const QRectF &bounds) {
		m_map->setMarker(location);
		m_map->fitBounds(bounds);
		m_map->setFocus();
	});
	connect(search, &SearchBox::failed, this, [this](const QString &message) { m_banner->showMessage(message); });
	auto *focusSearch = new QShortcut(QKeySequence::Find, this);
	connect(focusSearch, &QShortcut::activated, search, [search] {
		search->setFocus();
		search->selectAll();
	});

	const auto createAction = [this](const QString &icon, const QString &text, const QKeySequence &shortcut = {}) {
		auto *action = new QAction(Theme::icon(icon), text, this);
		action->setShortcut(shortcut);
		action->setToolTip(shortcut.isEmpty() ? text : QStringLiteral("%1 (%2)").arg(text, shortcut.toString(QKeySequence::NativeText)));
		return action;
	};

	m_tools = new QActionGroup(this);
	m_panAction = createAction(QStringLiteral("pan"), tr("Move map"), Qt::Key_V);
	m_rectangleAction = createAction(QStringLiteral("rectangle"), tr("Draw rectangle"), Qt::Key_R);
	m_polygonAction = createAction(QStringLiteral("polygon"), tr("Draw polygon"), Qt::Key_P);
	const QPair<QAction *, MapView::Tool> tools[] = {
		{m_panAction, MapView::Tool::Pan}, {m_rectangleAction, MapView::Tool::Rectangle}, {m_polygonAction, MapView::Tool::Polygon}};
	for (const auto &[action, tool] : tools)
	{
		action->setCheckable(true);
		m_tools->addAction(action);
		connect(action, &QAction::triggered, this, [this, tool = tool] {
			m_map->setTool(tool);
			m_map->setFocus();
		});
	}
	m_panAction->setChecked(true);
	toolBar->addActions(m_tools->actions());

	m_viewportAction = createAction(QStringLiteral("viewport"), tr("Use visible area as region"), Qt::Key_W);
	connect(m_viewportAction, &QAction::triggered, this, [this] {
		//Leave a margin, so that the outline can be seen and dragged
		const QRectF visible = m_map->visibleBounds();
		const QSizeF margin = visible.size() * 0.06;
		const QRectF bounds = visible.adjusted(margin.width(), margin.height(), -margin.width(), -margin.height());
		setRegion(Region::rectangle({bounds.top(), bounds.left()}, {bounds.bottom(), bounds.right()}), false);
	});
	m_openAction = createAction(QStringLiteral("open"), tr("Open region from KML or KMZ…"), QKeySequence::Open);
	connect(m_openAction, &QAction::triggered, this, [this] {
		AppSettings &settings = AppSettings::instance();
		const QString file = QFileDialog::getOpenFileName(this, tr("Open region"), settings.value(QStringLiteral("folders/region")).toString(), tr("Google Earth files (*.kml *.kmz)"));
		if (!file.isEmpty())
		{
			settings.setValue(QStringLiteral("folders/region"), QFileInfo(file).absolutePath());
			openRegionFile(file);
		}
	});
	m_saveRegionAction = createAction(QStringLiteral("save"), tr("Save region as KML…"), QKeySequence::Save);
	m_saveRegionAction->setEnabled(false);
	connect(m_saveRegionAction, &QAction::triggered, this, &MainWindow::saveRegion);
	m_clearAction = createAction(QStringLiteral("trash"), tr("Remove region"));
	m_clearAction->setEnabled(false);
	connect(m_clearAction, &QAction::triggered, this, [this] { setRegion({}, false); });
	toolBar->addSeparator();
	toolBar->addActions({m_viewportAction, m_openAction, m_saveRegionAction, m_clearAction});

	auto *spacer = new QWidget(this);
	spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	toolBar->addWidget(spacer);

	m_compareAction = createAction(QStringLiteral("compare"), tr("Compare two dates"), Qt::Key_C);
	m_compareAction->setCheckable(true);
	connect(m_compareAction, &QAction::toggled, this, &MainWindow::setComparing);
	m_coverageAction = createAction(QStringLiteral("coverage"), tr("Outline covered areas"), Qt::Key_O);
	m_coverageAction->setCheckable(true);
	m_coverageAction->setChecked(true);
	connect(m_coverageAction, &QAction::toggled, this, &MainWindow::updateCoverage);
	toolBar->addActions({m_compareAction, m_coverageAction});

	m_basemap = new QComboBox(this);
	m_basemap->setToolTip(tr("Basemap"));
	m_basemap->setAccessibleName(tr("Basemap"));
	connect(m_basemap, &QComboBox::activated, this, [this] {
		AppSettings::instance().setValue(QStringLiteral("map/basemap"), m_basemap->currentData());
		updateBasemaps();
	});
	toolBar->addWidget(m_basemap);

	toolBar->addSeparator();
	m_settingsAction = createAction(QStringLiteral("settings"), tr("Settings"), Qt::CTRL | Qt::Key_Comma);
	connect(m_settingsAction, &QAction::triggered, this, &MainWindow::showSettings);
	auto *help = createAction(QStringLiteral("info"), tr("Help and keyboard shortcuts"), QKeySequence::HelpContents);
	connect(help, &QAction::triggered, this, &MainWindow::showShortcuts);
	toolBar->addActions({m_settingsAction, help});

	//Text fields and lists handle these keys themselves when they have the focus.
	const auto addShortcut = [this](const QKeySequence &keys, auto callback) { connect(new QShortcut(keys, this), &QShortcut::activated, this, callback); };
	addShortcut(Qt::Key_Left, [this] { m_session->stepCurrent(-1); });
	addShortcut(Qt::Key_Right, [this] { m_session->stepCurrent(1); });
	addShortcut(Qt::Key_F, [this] {
		if (!m_session->region().isEmpty())
			m_map->fitBounds(m_session->region().bounds());
	});
	addShortcut(QKeySequence(Qt::CTRL | Qt::Key_E), [this] { startExport(); });
}

QWidget *MainWindow::createMapArea()
{
	auto *area = new QWidget(this);
	m_banner = new Banner(area);
	auto *timeline = new Timeline(m_session, area);
	auto *layout = new QVBoxLayout(area);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(m_banner);
	layout->addWidget(m_map, 1);
	layout->addWidget(createSeparator(area));
	layout->addWidget(timeline);

	//Shown until there is a region
	m_welcome = withRole(new QFrame(m_map), "card");
	auto *welcomeLayout = new QVBoxLayout(m_welcome);
	welcomeLayout->setContentsMargins(20, 16, 20, 16);
	welcomeLayout->setSpacing(10);
	auto *title = createLabel(tr("Which area are you interested in?"), "heading", m_welcome);
	QFont font = title->font();
	font.setPointSizeF(font.pointSizeF() * 1.2);
	title->setFont(font);
	welcomeLayout->addWidget(title);
	welcomeLayout->addWidget(createLabel(tr("Find it on the map, then mark it. You will see all dates with imagery and can preview them before exporting."), "secondary", m_welcome));
	auto *choices = new QGridLayout;
	choices->setSpacing(8);
	int column = 0;
	for (const auto &[action, text] : {std::pair(m_rectangleAction, tr("Draw rectangle")), std::pair(m_polygonAction, tr("Draw polygon")), std::pair(m_viewportAction, tr("Use visible area")), std::pair(m_openAction, tr("Open KML or KMZ…"))})
	{
		auto *button = new QPushButton(action->icon(), text, m_welcome);
		button->setMinimumHeight(34);
		connect(button, &QPushButton::clicked, action, &QAction::trigger);
		choices->addWidget(button, column / 2, column % 2);
		column++;
	}
	welcomeLayout->addLayout(choices);
	m_welcome->setFixedWidth(400);

	m_mapButtons = new QWidget(m_map);
	auto *buttons = new QVBoxLayout(m_mapButtons);
	buttons->setContentsMargins(0, 0, 0, 0);
	buttons->setSpacing(4);
	const auto addButton = [this, buttons](const QString &icon, const QString &toolTip, auto callback) {
		auto *button = withRole(createToolButton(icon, toolTip, m_mapButtons), "map");
		button->setFocusPolicy(Qt::NoFocus);
		buttons->addWidget(button);
		connect(button, &QToolButton::clicked, this, callback);
	};
	addButton(QStringLiteral("plus"), tr("Zoom in (+)"), [this] { m_map->zoomBy(1); });
	addButton(QStringLiteral("minus"), tr("Zoom out (−)"), [this] { m_map->zoomBy(-1); });
	addButton(QStringLiteral("fit"), tr("Show whole region (F)"), [this] {
		if (!m_session->region().isEmpty())
			m_map->fitBounds(m_session->region().bounds());
	});

	m_compareBar = withRole(new QFrame(m_map), "card");
	auto *compare = new QHBoxLayout(m_compareBar);
	compare->setContentsMargins(10, 6, 6, 6);
	m_leftDate = new QComboBox(m_compareBar);
	m_rightDate = new QComboBox(m_compareBar);
	m_leftDate->setAccessibleName(tr("Left date"));
	m_rightDate->setAccessibleName(tr("Right date"));
	auto *closeCompare = createToolButton(QStringLiteral("close"), tr("Stop comparing"), m_compareBar);
	compare->addWidget(new QLabel(tr("Left"), m_compareBar));
	compare->addWidget(m_leftDate);
	compare->addSpacing(8);
	compare->addWidget(new QLabel(tr("Right"), m_compareBar));
	compare->addWidget(m_rightDate);
	compare->addWidget(closeCompare);
	m_compareBar->hide();
	connect(m_leftDate, &QComboBox::activated, m_session, &Session::setCurrent);
	//The first item is the basemap.
	connect(m_rightDate, &QComboBox::activated, this, [this](int index) { m_session->setCompared(index - 1); });
	connect(closeCompare, &QToolButton::clicked, this, [this] { m_compareAction->setChecked(false); });

	m_previewStatus = new QLabel(m_map);
	m_previewStatus->setAttribute(Qt::WA_TransparentForMouseEvents);
	m_previewStatus->setStyleSheet(QStringLiteral("QLabel { background: rgba(20, 24, 28, 200); color: white; border-radius: 4px; padding: 5px 9px; }"));
	m_previewStatus->hide();

	m_map->installEventFilter(this);
	return area;
}

QWidget *MainWindow::createSidebar()
{
	auto *sidebar = new QWidget(this);
	auto *content = new QWidget(sidebar);
	auto *region = new RegionPanel(m_session, content);
	auto *dates = new DatesPanel(m_session, content);
	m_exportPanel = new ExportPanel(m_session, content);

	auto *layout = new QVBoxLayout(content);
	layout->setContentsMargins(14, 12, 14, 12);
	layout->setSpacing(10);
	layout->addWidget(region);
	layout->addWidget(createSeparator(content));
	layout->addWidget(dates, 1);
	layout->addWidget(createSeparator(content));
	layout->addWidget(m_exportPanel);

	auto *scroll = new QScrollArea(sidebar);
	scroll->setWidget(content);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

	auto *footer = new QHBoxLayout;
	footer->setContentsMargins(14, 10, 14, 10);
	footer->addWidget(m_exportPanel->footer());
	auto *sidebarLayout = new QVBoxLayout(sidebar);
	sidebarLayout->setContentsMargins(0, 0, 0, 0);
	sidebarLayout->setSpacing(0);
	sidebarLayout->addWidget(scroll, 1);
	sidebarLayout->addWidget(createSeparator(sidebar));
	sidebarLayout->addLayout(footer);
	sidebar->setMinimumWidth(340);
	sidebar->setMaximumWidth(520);

	//Scrolling the sidebar must not change the options below the mouse pointer.
	for (QWidget *widget : content->findChildren<QWidget *>())
	{
		if (qobject_cast<QComboBox *>(widget) || qobject_cast<QAbstractSlider *>(widget))
		{
			if (!qobject_cast<QScrollBar *>(widget))
				widget->installEventFilter(this);
		}
	}

	connect(region, &RegionPanel::editCoordinatesRequested, this, &MainWindow::editCoordinates);
	connect(dates, &DatesPanel::saveAvailabilityRequested, this, &MainWindow::saveAvailability);
	connect(dates, &DatesPanel::compareRequested, this, [this](int index) {
		m_session->setCompared(index);
		m_compareAction->setChecked(true);
	});
	connect(m_exportPanel, &ExportPanel::exportRequested, this, &MainWindow::startExport);
	connect(m_exportPanel, &ExportPanel::copyCommandRequested, this, &MainWindow::copyCommand);
	return sidebar;
}

//State

void MainWindow::restoreState()
{
	const AppSettings &settings = AppSettings::instance();
	if (!restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray()))
		resize(1360, 860);
	if (const QByteArray sizes = settings.value(QStringLiteral("window/sidebar")).toByteArray(); !sizes.isEmpty())
		m_horizontalSplitter->restoreState(sizes);
	m_coverageAction->setChecked(settings.value(QStringLiteral("map/coverage"), true).toBool());
	updateBasemaps();

	m_session->setProvider(providerFromId(settings.value(QStringLiteral("session/provider")).toString()));
	if (const int zoom = settings.value(QStringLiteral("session/zoom"), 0).toInt(); zoom > 0)
		m_session->setZoom(zoom);
	const QVariant longitude = settings.value(QStringLiteral("map/longitude"));
	if (longitude.isValid())
		m_map->setView({settings.value(QStringLiteral("map/latitude")).toDouble(), longitude.toDouble()}, settings.value(QStringLiteral("map/zoom"), 3).toDouble());
	else
		m_map->setView({25, 10}, 2.5);
	m_session->setRegion(Region::fromJson(QJsonDocument::fromJson(settings.value(QStringLiteral("session/region")).toByteArray()).object()));
}

void MainWindow::saveState()
{
	AppSettings &settings = AppSettings::instance();
	settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
	settings.setValue(QStringLiteral("window/sidebar"), m_horizontalSplitter->saveState());
	settings.setValue(QStringLiteral("map/coverage"), m_coverageAction->isChecked());
	settings.setValue(QStringLiteral("map/latitude"), m_map->center().lat);
	settings.setValue(QStringLiteral("map/longitude"), m_map->center().lon);
	settings.setValue(QStringLiteral("map/zoom"), m_map->zoom());
	settings.setValue(QStringLiteral("session/provider"), providerId(m_session->provider()));
	settings.setValue(QStringLiteral("session/zoom"), m_session->zoom());
	settings.setValue(QStringLiteral("session/region"), QJsonDocument(m_session->region().toJson()).toJson(QJsonDocument::Compact));
	m_exportPanel->saveState();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
	if (m_queue->activeCount() > 0)
	{
		if (!m_closing)
		{
			const auto answer = QMessageBox::question(this, tr("Exports are running"), tr("%n exports are not finished yet. Cancel and quit?", nullptr, m_queue->activeCount()));
			//They may have finished in the meantime
			if (answer == QMessageBox::Yes && m_queue->activeCount() > 0)
			{
				//Wait until incomplete files have been deleted. The window is closed as soon as the queue is idle.
				m_closing = true;
				setEnabled(false);
				m_queue->cancelAll();
				event->ignore();
				return;
			}
			if (answer != QMessageBox::Yes)
			{
				event->ignore();
				return;
			}
		}
		else
		{
			event->ignore();
			return;
		}
	}
	saveState();
	event->accept();
}

//Map content

void MainWindow::updateBasemaps()
{
	const QString selected = AppSettings::instance().value(QStringLiteral("map/basemap"), QStringLiteral("hybrid")).toString();
	const QVector<BasemapSource> sources = BasemapSource::all();
	const QSignalBlocker blocker(m_basemap);
	m_basemap->clear();
	int current = 0;
	for (const BasemapSource &source : sources)
	{
		if (source.id == selected)
			current = m_basemap->count();
		m_basemap->addItem(Theme::icon(QStringLiteral("layers")), source.name, source.id);
	}
	m_basemap->setCurrentIndex(current);
	m_map->setBasemap(sources[current]);
}

PreviewLayer *MainWindow::previewLayer(const DateEntry &entry)
{
	const PreviewSource source{m_session->provider(), entry.date, entry.layerId, m_session->provider() == Provider::Wayback ? DateMatch::Exact : m_session->dateMatch(), m_session->zoom()};
	for (int i = 0; i < m_previewLayers.size(); i++)
	{
		if (m_previewLayers[i]->source() == source)
		{
			m_previewLayers.move(i, 0);
			return m_previewLayers.first();
		}
	}
	m_previewLayers.prepend(new PreviewLayer(source, m_session->service(), this));
	return m_previewLayers.first();
}

void MainWindow::updatePreview()
{
	const bool comparing = m_compareAction->isChecked();
	const DateEntry *current = m_session->region().isEmpty() ? nullptr : m_session->currentEntry();
	const DateEntry *compared = comparing && current ? m_session->comparedEntry() : nullptr;

	PreviewLayer *left = current ? previewLayer(*current) : nullptr;
	PreviewLayer *right = compared ? previewLayer(*compared) : nullptr;
	for (PreviewLayer *layer : std::as_const(m_previewLayers))
	{
		//The layers which are not displayed anymore must not delay the ones that are.
		if (layer != left && layer != right)
			layer->pause();
	}
	m_map->setPreview(left);
	m_map->setComparison(comparing, right);
	while (m_previewLayers.size() > MaxPreviewLayers)
		delete m_previewLayers.takeLast();

	updateCoverage();
	updateCompareControls();
	updatePreviewStatus();
}

void MainWindow::updateCoverage()
{
	QVector<MapShape> shapes;
	const DateEntry *entry = m_session->currentEntry();
	//Not useful if everything was captured on one date
	if (m_coverageAction->isChecked() && !m_compareAction->isChecked() && entry && !entry->complete)
	{
		const auto toWorld = [](QPointF p) { return Geo::toWorld({p.y(), p.x()}); };
		if (!entry->coveredAreas.isEmpty() && entry->coveredAreas.size() <= MaxOutlineRects)
		{
			MapShape shape;
			shape.path.setFillRule(Qt::WindingFill);
			for (const QRectF &rect : entry->coveredAreas)
				shape.path.addRect(QRectF(toWorld(rect.topLeft()), toWorld(rect.bottomRight())).normalized());
			shape.path = shape.path.simplified();
			shapes.append(shape);
		}
		for (const Capture &capture : entry->captures)
		{
			if (capture.polygons.isEmpty())
				continue;
			MapShape shape;
			shape.label = formatDate(capture.date);
			for (const GeoPolygon &polygon : capture.polygons)
			{
				for (const QVector<LatLon> &ring : polygon)
				{
					QPolygonF points;
					for (const LatLon &vertex : ring)
						points.append(Geo::toWorld(vertex));
					shape.path.addPolygon(points);
					shape.path.closeSubpath();
				}
			}
			shapes.append(shape);
		}
	}
	m_map->setCoverage(shapes);
}

void MainWindow::updateCompareControls()
{
	const bool visible = m_compareAction->isChecked() && !m_session->dates().isEmpty();
	if (visible)
	{
		m_leftDate->clear();
		m_rightDate->clear();
		m_rightDate->addItem(tr("Basemap"));
		for (const DateEntry &entry : m_session->dates())
		{
			m_leftDate->addItem(formatDate(entry.date));
			m_rightDate->addItem(formatDate(entry.date));
		}
		m_leftDate->setCurrentIndex(m_session->current());
		m_rightDate->setCurrentIndex(m_session->compared() + 1);
	}
	m_compareBar->setVisible(visible);
	layoutMapOverlays();
}

void MainWindow::setComparing(bool comparing)
{
	if (comparing && m_session->compared() < 0 && m_session->dates().size() > 1)
	{
		//Compare with the oldest imagery, because that's where the most has changed
		const int oldest = int(m_session->dates().size()) - 1;
		m_session->setCompared(m_session->current() == oldest ? 0 : oldest);
	}
	else if (!comparing)
	{
		m_session->setCompared(-1);
	}
	updatePreview();
}

void MainWindow::updatePreviewStatus()
{
	const DateEntry *entry = m_session->currentEntry();
	QString text;
	if (!m_session->region().isEmpty() && entry && !m_compareAction->isChecked() && !m_previewLayers.isEmpty())
	{
		const PreviewLayer *layer = m_previewLayers.first();
		text = tr("Preview: %1").arg(formatDate(entry->date));
		if (layer->visibleTiles() == 0)
			text.clear();
		else if (layer->loadingTiles() > 0)
			text += QStringLiteral("  ·  ") + tr("loading…");
		else if (!layer->lastError().isEmpty())
			text += QStringLiteral("  ·  ") + tr("some tiles couldn't be loaded");
		else if (!layer->visibleLabels().isEmpty())
		{
			QStringList dates(layer->visibleLabels().cbegin(), layer->visibleLabels().cend());
			dates.sort();
			const qsizetype count = dates.size();
			if (count > 3)
				dates = dates.mid(0, 3) << QStringLiteral("…");
			text += QStringLiteral("  ·  ") + tr("gaps filled with %1").arg(dates.join(QStringLiteral(", ")));
		}
		if (!text.isEmpty() && layer->isApproximate())
			text += QStringLiteral("  ·  ") + tr("zoom in to see level %1").arg(m_session->zoom());
	}
	if (text != m_previewStatus->text() || text.isEmpty() == m_previewStatus->isVisible())
	{
		m_previewStatus->setText(text);
		m_previewStatus->setVisible(!text.isEmpty());
		layoutMapOverlays();
	}
}

void MainWindow::layoutMapOverlays()
{
	const QSize size = m_map->size();
	m_welcome->adjustSize();
	m_welcome->setFixedHeight(m_welcome->layout()->hasHeightForWidth() ? m_welcome->layout()->heightForWidth(m_welcome->width()) : m_welcome->sizeHint().height());
	m_welcome->move((size.width() - m_welcome->width()) / 2, std::max(8, (size.height() - m_welcome->height()) / 2));
	m_mapButtons->adjustSize();
	m_mapButtons->move(size.width() - m_mapButtons->width() - 10, 10);
	m_compareBar->adjustSize();
	m_compareBar->move((size.width() - m_compareBar->width()) / 2, 10);
	m_previewStatus->adjustSize();
	m_previewStatus->move(10, 10);
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_map)
	{
		if (event->type() == QEvent::Resize)
			layoutMapOverlays();
	}
	else if (event->type() == QEvent::Wheel)
	{
		//Let the scroll area handle it
		event->ignore();
		return true;
	}
	return QMainWindow::eventFilter(watched, event);
}

//Region

void MainWindow::setRegion(const Region &region, bool showOnMap)
{
	m_session->setRegion(region);
	if (showOnMap && !region.isEmpty())
		m_map->fitBounds(region.bounds());
}

void MainWindow::openRegionFile(const QString &file)
{
	m_session->service()->request(QStringLiteral("placemarks"), {{QStringLiteral("path"), QFileInfo(file).absoluteFilePath()}}, this, [this, file](const QJsonObject &response, const QString &error) {
		QVector<Placemark> placemarks;
		for (const QJsonValue &placemark : response[QStringLiteral("placemarks")].toArray())
		{
			placemarks.append({placemark[QStringLiteral("index")].toInt(), placemark[QStringLiteral("name")].toString(), placemark[QStringLiteral("areaSquareMeters")].toDouble(),
				polygonsFromJson(placemark[QStringLiteral("polygons")].toArray())});
		}
		if (placemarks.isEmpty())
		{
			m_banner->showMessage(tr("%1 can't be used as a region. %2").arg(QFileInfo(file).fileName(), error));
			return;
		}

		const auto toRegion = [&](int row) {
			const Placemark &placemark = placemarks[row];
			return Region::placemark(QFileInfo(file).absoluteFilePath(), placemark.index, placemark.name, placemark.polygons);
		};
		if (placemarks.size() == 1)
		{
			setRegion(toRegion(0), true);
			return;
		}

		//Show the regions on the map while choosing one
		const Region previous = m_session->region();
		const LatLon center = m_map->center();
		const double zoom = m_map->zoom();
		PlacemarkDialog dialog(placemarks, this);
		const auto show = [&](int row) {
			if (row < 0)
				return;
			m_map->setRegion(toRegion(row));
			m_map->fitBounds(m_map->region().bounds());
		};
		connect(&dialog, &PlacemarkDialog::currentRowChanged, this, show);
		show(dialog.currentRow());
		if (dialog.exec() == QDialog::Accepted && dialog.currentRow() >= 0)
		{
			setRegion(toRegion(dialog.currentRow()), true);
		}
		else
		{
			m_map->setRegion(previous);
			m_map->setView(center, zoom);
		}
	});
}

void MainWindow::editCoordinates()
{
	CoordinatesDialog dialog(m_session->region(), this);
	if (dialog.exec() == QDialog::Accepted)
		setRegion(dialog.region(), true);
}

void MainWindow::saveRegion()
{
	if (m_session->region().isEmpty())
		return;
	AppSettings &settings = AppSettings::instance();
	const QString file = QFileDialog::getSaveFileName(this, tr("Save region"), settings.value(QStringLiteral("folders/region")).toString() + QStringLiteral("/region.kml"), QStringLiteral("KML (*.kml)"));
	if (file.isEmpty())
		return;
	settings.setValue(QStringLiteral("folders/region"), QFileInfo(file).absolutePath());
	QFile kml(file);
	if (!kml.open(QIODevice::WriteOnly) || kml.write(m_session->region().toKml().toUtf8()) < 0)
		m_banner->showMessage(tr("The region couldn't be saved: %1").arg(kml.errorString()));
}

void MainWindow::saveAvailability()
{
	const QString file = QFileDialog::getSaveFileName(this, tr("Save covered areas"), QStringLiteral("availability.json"), QStringLiteral("GeoJSON (*.json *.geojson)"));
	if (file.isEmpty())
		return;
	//The backend would append to it.
	QFile::remove(file);

	auto *command = new CommandProcess(this);
	auto *progress = new QProgressDialog(tr("Saving covered areas…"), tr("Cancel"), 0, 100, this);
	progress->setMinimumDuration(500);
	progress->setAutoClose(false);
	progress->setAutoReset(false);
	connect(progress, &QProgressDialog::canceled, command, &CommandProcess::cancel);
	connect(command, &CommandProcess::progress, progress, [progress](const QString &, double value) { progress->setValue(int(value * 100)); });
	connect(command, &CommandProcess::finished, this, [this, command, progress, file](CommandProcess::Status status, const QString &error) {
		command->deleteLater();
		progress->deleteLater();
		if (status == CommandProcess::Status::Succeeded)
			statusBar()->showMessage(tr("Saved to %1").arg(QDir::toNativeSeparators(file)), 8000);
		else if (status != CommandProcess::Status::Cancelled)
			m_banner->showMessage(tr("The covered areas couldn't be saved: %1").arg(error));
	});
	command->start(QStringList{QStringLiteral("availability"), QStringLiteral("--provider"), providerId(m_session->provider())} + m_session->region().toArguments()
		+ QStringList{QStringLiteral("--zoom"), QString::number(m_session->zoom()), QStringLiteral("--output"), file} + AppSettings::instance().commonArguments());
}

void MainWindow::showMapMenu(QPoint globalPosition, LatLon location)
{
	if (m_map->tool() != MapView::Tool::Pan)
		return;
	location.lon -= 360 * std::floor((location.lon + 180) / 360);
	QMenu menu;
	menu.addAction(Theme::icon(QStringLiteral("clock")), tr("Which imagery is available here?"), this, [this, location] { showLocation(location); });
	menu.addAction(tr("Copy coordinates"), this, [location] { QApplication::clipboard()->setText(Geo::format(location)); });
	menu.addSeparator();
	menu.addActions({m_rectangleAction, m_polygonAction, m_viewportAction});
	menu.addSeparator();
	menu.addActions({m_saveRegionAction, m_clearAction});
	menu.exec(globalPosition);
}

void MainWindow::showLocation(LatLon location)
{
	m_map->setMarker(location);
	auto *dialog = new LocationDialog(m_session->provider(), location, m_session->zoom(), this);
	connect(dialog, &QObject::destroyed, m_map, [map = m_map] { map->setMarker({}); });
	dialog->show();
}

//Export

void MainWindow::startExport()
{
	QString error;
	const QVector<ExportRequest> requests = m_exportPanel->createRequests(&error);
	if (requests.isEmpty())
	{
		if (!error.isEmpty())
			m_banner->showMessage(error);
		return;
	}

	if (const auto stats = m_session->stats(m_session->zoom()); stats && stats->tiles * requests.size() > Session::LargeTileCount)
	{
		const auto answer = QMessageBox::warning(this, tr("Large export"),
			tr("This will download about %1 tiles. It could take a very long time and may fail.\n\nA lower zoom level or a smaller region is recommended. Export anyway?").arg(QLocale().toString(stats->tiles * requests.size())),
			QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
		if (answer != QMessageBox::Yes)
			return;
	}

	QStringList existing;
	for (const ExportRequest &request : requests)
	{
		const QFileInfo output(request.output);
		if (request.type == ExportRequest::Type::Image ? output.exists() : output.isDir() && !QDir(request.output).isEmpty())
			existing += output.fileName();
	}
	if (!existing.isEmpty())
	{
		const auto answer = QMessageBox::question(this, tr("Replace files?"),
			tr("These already exist and will be overwritten:\n\n%1").arg(existing.mid(0, 10).join(QLatin1Char('\n')) + (existing.size() > 10 ? QStringLiteral("\n…") : QString())),
			QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
		if (answer != QMessageBox::Yes)
			return;
	}

	const QString folder = QFileInfo(requests.first().output).absolutePath();
	if (!QDir().mkpath(folder))
	{
		m_banner->showMessage(tr("The folder %1 can't be created.").arg(QDir::toNativeSeparators(folder)));
		return;
	}
	for (const ExportRequest &request : requests)
		m_queue->add(request);
}

void MainWindow::copyCommand()
{
	QStringList commands;
	for (const ExportRequest &request : m_exportPanel->createRequests())
		commands += toShellCommand(QStringList{QStringLiteral("GEHistoricalImagery")} + request.toArguments());
	if (commands.isEmpty())
		return;
	QApplication::clipboard()->setText(commands.join(QLatin1Char('\n')));
	statusBar()->showMessage(tr("%n commands copied", nullptr, int(commands.size())), 4000);
}

void MainWindow::showJobOnMap(Job *job)
{
	const ExportRequest &request = job->request();
	m_session->setProvider(request.provider);
	m_session->setZoom(request.zoom);
	setRegion(request.region, true);
}

//Other

void MainWindow::showSettings()
{
	SettingsDialog(m_session->backendVersion(), this).exec();
}

void MainWindow::showShortcuts()
{
	const QPair<QString, QString> shortcuts[] = {
		{tr("Left, Right"), tr("Previous or next date")},
		{QStringLiteral("R"), tr("Draw rectangle")},
		{QStringLiteral("P"), tr("Draw polygon")},
		{QStringLiteral("W"), tr("Use visible area as region")},
		{QStringLiteral("F"), tr("Show whole region")},
		{QStringLiteral("C"), tr("Compare two dates")},
		{QStringLiteral("O"), tr("Outline covered areas")},
		{QStringLiteral("+, −"), tr("Zoom")},
		{QStringLiteral("Esc"), tr("Stop drawing")},
		{QKeySequence(QKeySequence::Find).toString(QKeySequence::NativeText), tr("Search")},
		{QKeySequence(Qt::CTRL | Qt::Key_E).toString(QKeySequence::NativeText), tr("Export")},
	};
	QString html = QStringLiteral("<p><b>GEHistoricalImagery</b> %1</p><p>%2</p><table cellspacing='0' cellpadding='3'>")
					   .arg(QApplication::applicationVersion().toHtmlEscaped(), tr("Drag the corners of a region to change it, and double-click a corner of a polygon to remove it. Right-click the map for the imagery at one location."));
	for (const auto &[keys, description] : shortcuts)
		html += QStringLiteral("<tr><td><b>%1</b>&nbsp;&nbsp;</td><td>%2</td></tr>").arg(keys.toHtmlEscaped(), description.toHtmlEscaped());
	html += QStringLiteral("</table><p><a href='https://github.com/Mbucari/GEHistoricalImagery'>github.com/Mbucari/GEHistoricalImagery</a></p>");

	QMessageBox box(this);
	box.setWindowTitle(tr("Help and keyboard shortcuts"));
	box.setTextFormat(Qt::RichText);
	box.setText(html);
	box.setStandardButtons(QMessageBox::Close);
	box.exec();
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
	for (const QUrl &url : event->mimeData()->urls())
	{
		const QString suffix = QFileInfo(url.toLocalFile()).suffix().toLower();
		if (suffix == QLatin1String("kml") || suffix == QLatin1String("kmz"))
			event->acceptProposedAction();
	}
}

void MainWindow::dropEvent(QDropEvent *event)
{
	for (const QUrl &url : event->mimeData()->urls())
	{
		if (const QString file = url.toLocalFile(); !file.isEmpty())
		{
			openRegionFile(file);
			break;
		}
	}
}
