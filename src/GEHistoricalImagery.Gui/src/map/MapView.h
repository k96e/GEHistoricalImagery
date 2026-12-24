#pragma once

#include "Basemap.h"
#include "Viewport.h"
#include "core/Region.h"

#include <QPainterPath>
#include <QVariantAnimation>
#include <QWidget>

class PreviewLayer;

/// An annotated outline
struct MapShape
{
	/// World coordinates
	QPainterPath path;
	QString label;
};

/// Interactive map for browsing imagery and drawing the region of interest
class MapView : public QWidget
{
	Q_OBJECT

public:
	enum class Tool
	{
		Pan,
		Rectangle,
		Polygon
	};

	static constexpr double MinZoom = 2;
	static constexpr double MaxZoom = 22;

	explicit MapView(QWidget *parent = nullptr);

	const Viewport &viewport() const { return m_viewport; }
	LatLon center() const { return Geo::toLatLon(m_viewport.center); }
	double zoom() const { return m_viewport.zoom; }
	void setView(LatLon center, double zoom);
	/// Zoom around the center
	void zoomBy(double levels);
	/// Degrees: x = longitude, y = latitude
	void fitBounds(const QRectF &bounds);
	QRectF visibleBounds() const;

	Tool tool() const { return m_tool; }
	void setTool(Tool tool);

	void setBasemap(const BasemapSource &source);

	const Region &region() const { return m_region; }
	void setRegion(const Region &region);

	/// The layers are drawn inside of the region. Null shows the basemap.
	void setPreview(PreviewLayer *layer);
	void setComparison(bool enabled, PreviewLayer *layer);
	bool isComparing() const { return m_comparing; }

	void setCoverage(const QVector<MapShape> &shapes);
	void setMarker(std::optional<LatLon> marker);

	QSize sizeHint() const override { return {900, 600}; }

signals:
	void toolChanged(MapView::Tool tool);
	void viewportChanged();
	void regionEdited(const Region &region);
	void cursorMoved(LatLon position);
	void cursorLeft();
	void contextMenuRequested(QPoint globalPosition, LatLon position);
	/// Tiles have been loaded or replaced
	void previewPainted();

protected:
	bool event(QEvent *event) override;
	void paintEvent(QPaintEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;
	void wheelEvent(QWheelEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	void leaveEvent(QEvent *event) override;
	void contextMenuEvent(QContextMenuEvent *event) override;

private:
	struct Handle
	{
		enum Type { None, Vertex, Midpoint, Move } type = None;
		int index = 0;
		QPointF position;
	};

	void animateZoom(double zoom, QPointF anchor);
	void setZoomAround(double zoom, QPointF anchor);
	void normalizeCenter();
	void updateCursor(QPointF position);

	QTransform regionTransform() const;
	QVector<Handle> handles() const;
	Handle handleAt(QPointF position) const;
	bool isOnDivider(QPointF position) const;
	double dividerX() const { return width() * m_divider; }

	void addDrawingPoint(QPointF position);
	void finishDrawing();
	QPointF continuousWorld(QPointF position, QPointF previous) const;

	void paintPreview(QPainter &painter, const QPainterPath &region);
	void paintCoverage(QPainter &painter);
	void paintRegion(QPainter &painter, const QPainterPath &region);
	void paintDrawing(QPainter &painter);
	void paintDecorations(QPainter &painter);
	void paintLabel(QPainter &painter, QPointF center, const QString &text) const;

	Viewport m_viewport;
	QVariantAnimation m_zoomAnimation;
	double m_targetZoom;
	QPointF m_zoomAnchor;

	QNetworkAccessManager *m_network;
	QVector<XyzTileLayer *> m_basemap;
	QString m_attribution;

	Tool m_tool = Tool::Pan;
	Region m_region;
	QPainterPath m_regionPath;
	QVector<MapShape> m_coverage;
	std::optional<LatLon> m_marker;

	PreviewLayer *m_preview = nullptr;
	PreviewLayer *m_compared = nullptr;
	bool m_comparing = false;
	double m_divider = 0.5;

	enum class Drag { None, Pan, Rectangle, Handle, Divider } m_drag = Drag::None;
	QPointF m_dragStart;
	QPointF m_dragLast;
	Handle m_handle;
	/// The region which is modified by dragging a handle
	Region m_originalRegion;
	/// The region to restore if the handle is released without moving it
	Region m_pressedRegion;

	/// World coordinates of the vertices placed so far
	QVector<QPointF> m_drawing;
	QPointF m_mouse;
};
