#pragma once

#include "core/AppSettings.h"
#include "core/CommandProcess.h"
#include "core/Region.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QTreeWidget;
class SegmentedControl;

/// Enter the region's coordinates as text
class CoordinatesDialog : public QDialog
{
	Q_OBJECT

public:
	CoordinatesDialog(const Region &region, QWidget *parent);
	Region region() const { return m_region; }

private:
	void validate();

	SegmentedControl *m_kind;
	QWidget *m_corners;
	QLineEdit *m_southWest;
	QLineEdit *m_northEast;
	QPlainTextEdit *m_vertices;
	QLabel *m_message;
	QPushButton *m_ok;
	Region m_region;
};

struct Placemark
{
	int index = 0;
	QString name;
	double area = 0;
	QVector<GeoPolygon> polygons;
};

/// Choose one of the regions from a KML file
class PlacemarkDialog : public QDialog
{
	Q_OBJECT

public:
	PlacemarkDialog(const QVector<Placemark> &placemarks, QWidget *parent);
	int currentRow() const;

signals:
	void currentRowChanged(int row);

private:
	QTreeWidget *m_list;
};

/// Lists the imagery at one location for all zoom levels
class LocationDialog : public QDialog
{
	Q_OBJECT

public:
	LocationDialog(Provider provider, LatLon location, int zoom, QWidget *parent);

private:
	void query();
	void save();
	void addLevel(const QJsonObject &level);

	LatLon m_location;
	SegmentedControl *m_provider;
	QSpinBox *m_minZoom;
	QSpinBox *m_maxZoom;
	QTreeWidget *m_results;
	QProgressBar *m_progress;
	QLabel *m_message;
	QPushButton *m_save;
	CommandProcess *m_command = nullptr;
};

class SettingsDialog : public QDialog
{
	Q_OBJECT

public:
	SettingsDialog(const QString &backendVersion, QWidget *parent);
	void accept() override;

private:
	void updateCacheSize();
	void validate();

	QComboBox *m_language;
	QComboBox *m_theme;
	QComboBox *m_proxyMode;
	QLineEdit *m_proxyUrl;
	QCheckBox *m_cacheEnabled;
	QLineEdit *m_cacheDirectory;
	QLabel *m_cacheSize;
	QPushButton *m_clearCache;
	QSpinBox *m_concurrency;
	QLineEdit *m_basemapUrl;
	QLineEdit *m_backend;
	QLabel *m_message;
	QPushButton *m_ok;
};
