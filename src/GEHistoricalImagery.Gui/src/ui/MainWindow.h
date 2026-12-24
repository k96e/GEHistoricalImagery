#pragma once

#include "Dialogs.h"
#include "core/JobQueue.h"
#include "core/Session.h"
#include "map/MapView.h"
#include "map/PreviewLayer.h"

#include <QMainWindow>

class Banner;
class ElidedLabel;
class ExportPanel;
class QActionGroup;
class QComboBox;
class QFrame;
class QLabel;
class QPushButton;
class QSplitter;
class TaskPanel;

class MainWindow : public QMainWindow
{
	Q_OBJECT

public:
	explicit MainWindow(QWidget *parent = nullptr);

	Session *session() { return m_session; }
	/// Load a KML or KMZ file
	void openRegionFile(const QString &file);

protected:
	void closeEvent(QCloseEvent *event) override;
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dropEvent(QDropEvent *event) override;
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void createActions();
	QWidget *createMapArea();
	QWidget *createSidebar();
	void restoreState();
	void saveState();

	void updateBasemaps();
	void updatePreview();
	void updateCoverage();
	void updateCompareControls();
	void updatePreviewStatus();
	void layoutMapOverlays();
	/// Returns the cached layer if this source was displayed recently
	PreviewLayer *previewLayer(const DateEntry &entry);

	void setRegion(const Region &region, bool showOnMap);
	void setComparing(bool comparing);
	void editCoordinates();
	void saveRegion();
	void saveAvailability();
	void showMapMenu(QPoint globalPosition, LatLon location);
	void showLocation(LatLon location);
	void showJobOnMap(Job *job);
	void startExport();
	void copyCommand();
	void showSettings();
	void showShortcuts();

	Session *m_session;
	JobQueue *m_queue;

	MapView *m_map;
	Banner *m_banner;
	QFrame *m_welcome;
	QWidget *m_mapButtons;
	QFrame *m_compareBar;
	QComboBox *m_leftDate;
	QComboBox *m_rightDate;
	QLabel *m_previewStatus;
	QSplitter *m_horizontalSplitter;
	QSplitter *m_verticalSplitter;
	ExportPanel *m_exportPanel;
	TaskPanel *m_taskPanel;
	QLabel *m_cursorLabel;
	QLabel *m_zoomLabel;
	QPushButton *m_tasksButton;
	QComboBox *m_basemap;

	QActionGroup *m_tools;
	QAction *m_panAction;
	QAction *m_rectangleAction;
	QAction *m_polygonAction;
	QAction *m_viewportAction;
	QAction *m_openAction;
	QAction *m_saveRegionAction;
	QAction *m_clearAction;
	QAction *m_compareAction;
	QAction *m_coverageAction;
	QAction *m_settingsAction;

	/// Most recently used first
	QVector<PreviewLayer *> m_previewLayers;
	bool m_closing = false;
};
