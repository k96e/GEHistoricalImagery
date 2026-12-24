#pragma once

#include "core/Session.h"

#include <QWidget>

class QLabel;
class QSlider;
class SegmentedControl;

/// Provider, region of interest, and zoom level
class RegionPanel : public QWidget
{
	Q_OBJECT

public:
	explicit RegionPanel(Session *session, QWidget *parent = nullptr);

signals:
	void editCoordinatesRequested();

private:
	void updateRegion();
	void updateZoom();

	Session *m_session;
	SegmentedControl *m_provider;
	QLabel *m_region;
	QLabel *m_regionDetails;
	QWidget *m_editButton;
	QSlider *m_zoom;
	QLabel *m_zoomValue;
	QLabel *m_zoomDetails;
};
