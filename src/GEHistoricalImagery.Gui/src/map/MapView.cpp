#include "MapView.h"

#include "PreviewLayer.h"

#include <QKeyEvent>
#include <QLocale>
#include <QMouseEvent>
#include <QNativeGestureEvent>
#include <QPainter>
#include <QStyle>
#include <algorithm>

//Has to stand out from imagery of any color
static const QColor RegionColor(255, 196, 0);
static const QColor OutlineColor(0, 0, 0, 150);
static const QColor LabelBackground(20, 24, 28, 200);
static constexpr double HandleRadius = 5;
static constexpr double HitRadius = 10;
static constexpr int MaxMidpointHandles = 40;

static QString formatLength(double meters)
{
	const QLocale locale;
	return meters < 1000 ? MapView::tr("%1 m").arg(locale.toString(meters, 'f', meters < 10 ? 1 : 0))
						 : MapView::tr("%1 km").arg(locale.toString(meters / 1000, 'f', meters < 100000 ? 2 : 0));
}

static QString formatSize(const Region &region)
{
	const QSizeF size = region.size();
	return formatLength(size.width()) + QStringLiteral(" × ") + formatLength(size.height());
}

MapView::MapView(QWidget *parent)
	: QWidget(parent)
	, m_targetZoom(m_viewport.zoom)
	, m_network(createNetworkManager(this))
{
	setMouseTracking(true);
	setFocusPolicy(Qt::StrongFocus);
	setMinimumSize(320, 240);
	setAccessibleName(tr("Map"));

	m_zoomAnimation.setDuration(180);
	m_zoomAnimation.setEasingCurve(QEasingCurve::OutCubic);
	connect(&m_zoomAnimation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) { setZoomAround(value.toDouble(), m_zoomAnchor); });
}

//Viewport

void MapView::normalizeCenter()
{
	const double halfHeight = m_viewport.size.height() / 2 / m_viewport.scale();
	QPointF &center = m_viewport.center;
	center.setX(center.x() - std::floor(center.x()));
	center.setY(halfHeight >= 0.5 ? 0.5 : qBound(halfHeight, center.y(), 1 - halfHeight));
}

void MapView::setView(LatLon center, double zoom)
{
	m_zoomAnimation.stop();
	m_viewport.zoom = m_targetZoom = qBound(MinZoom, zoom, MaxZoom);
	m_viewport.center = Geo::toWorld(center);
	normalizeCenter();
	update();
	emit viewportChanged();
}

void MapView::setZoomAround(double zoom, QPointF anchor)
{
	const QPointF world = m_viewport.toWorld(anchor);
	m_viewport.zoom = zoom;
	m_viewport.center += world - m_viewport.toWorld(anchor);
	normalizeCenter();
	update();
	emit viewportChanged();
}

void MapView::animateZoom(double zoom, QPointF anchor)
{
	m_targetZoom = qBound(MinZoom, zoom, MaxZoom);
	m_zoomAnchor = anchor;
	m_zoomAnimation.stop();
	if (!style()->styleHint(QStyle::SH_Widget_Animate, nullptr, this))
	{
		setZoomAround(m_targetZoom, anchor);
		return;
	}
	m_zoomAnimation.setStartValue(m_viewport.zoom);
	m_zoomAnimation.setEndValue(m_targetZoom);
	m_zoomAnimation.start();
}

void MapView::zoomBy(double levels)
{
	animateZoom(std::round(m_targetZoom + levels), rect().center());
}

void MapView::fitBounds(const QRectF &bounds)
{
	const QPointF northWest = Geo::toWorld({bounds.bottom(), bounds.left()}), southEast = Geo::toWorld({bounds.top(), bounds.right()});
	const QSizeF world(southEast.x() - northWest.x(), southEast.y() - northWest.y());
	const QSizeF available = size() * 0.8;
	const double zoom = std::log2(std::min(available.width() / std::max(world.width(), 1e-9), available.height() / std::max(world.height(), 1e-9)) / Geo::TileSize);
	setView(Geo::toLatLon((northWest + southEast) / 2), std::min(zoom, 20.0));
}

QRectF MapView::visibleBounds() const
{
	const QRectF world = m_viewport.worldRect();
	const LatLon northWest = Geo::toLatLon({world.left(), std::max(0.0, world.top())}), southEast = Geo::toLatLon({world.right(), std::min(1.0, world.bottom())});
	return {QPointF(northWest.lon, southEast.lat), QPointF(southEast.lon, northWest.lat)};
}

void MapView::resizeEvent(QResizeEvent *)
{
	m_viewport.size = size();
	normalizeCenter();
	emit viewportChanged();
}

//Content

void MapView::setBasemap(const BasemapSource &source)
{
	qDeleteAll(m_basemap);
	m_basemap.clear();
	for (const BasemapSource::Layer &layerSource : source.layers)
	{
		auto *layer = new XyzTileLayer(layerSource, source.maxZoom, m_network, this);
		connect(layer, &TileLayer::changed, this, qOverload<>(&QWidget::update));
		m_basemap.append(layer);
	}
	m_attribution = source.attribution;
	update();
}

static QPainterPath toWorldPath(const QVector<GeoPolygon> &polygons)
{
	QPainterPath path;
	path.setFillRule(Qt::OddEvenFill);
	for (const GeoPolygon &polygon : polygons)
	{
		for (const QVector<LatLon> &ring : polygon)
		{
			QPolygonF points;
			for (const LatLon &vertex : ring)
				points.append(Geo::toWorld(vertex));
			path.addPolygon(points);
			path.closeSubpath();
		}
	}
	return path;
}

void MapView::setRegion(const Region &region)
{
	m_region = region;
	m_regionPath = toWorldPath(region.polygons());
	update();
}

void MapView::setPreview(PreviewLayer *layer)
{
	m_preview = layer;
	if (layer)
		connect(layer, &TileLayer::changed, this, qOverload<>(&QWidget::update), Qt::UniqueConnection);
	update();
}

void MapView::setComparison(bool enabled, PreviewLayer *layer)
{
	if (enabled && !m_comparing && !m_regionPath.isEmpty())
	{
		//Start in the middle of the visible part of the region
		const QRectF visible = regionTransform().mapRect(m_regionPath.boundingRect()) & QRectF(rect());
		if (!visible.isEmpty())
			m_divider = visible.center().x() / width();
	}
	m_comparing = enabled;
	m_compared = layer;
	if (layer)
		connect(layer, &TileLayer::changed, this, qOverload<>(&QWidget::update), Qt::UniqueConnection);
	update();
}

void MapView::setCoverage(const QVector<MapShape> &shapes)
{
	m_coverage = shapes;
	update();
}

void MapView::setMarker(std::optional<LatLon> marker)
{
	m_marker = marker;
	update();
}

//Drawing and editing

void MapView::setTool(Tool tool)
{
	const bool changes = tool != m_tool;
	m_tool = tool;
	m_drawing.clear();
	m_drag = Drag::None;
	updateCursor(m_mouse);
	update();
	if (changes)
		emit toolChanged(tool);
}

QPointF MapView::continuousWorld(QPointF position, QPointF previous) const
{
	//The center of the map may have wrapped around since the previous point was placed.
	QPointF world = m_viewport.toWorld(position);
	world.rx() += std::round(previous.x() - world.x());
	world.setY(qBound(0.0, world.y(), 1.0));
	return world;
}

void MapView::addDrawingPoint(QPointF position)
{
	const QPointF world = continuousWorld(position, m_drawing.isEmpty() ? m_viewport.toWorld(position) : m_drawing.last());
	m_drawing.append(world);
	update();
}

void MapView::finishDrawing()
{
	Region region;
	if (m_tool == Tool::Rectangle && m_drawing.size() == 2)
	{
		region = Region::rectangle(Geo::toLatLon(m_drawing[0]), Geo::toLatLon(m_drawing[1]));
	}
	else if (m_tool == Tool::Polygon)
	{
		QVector<LatLon> vertices;
		for (const QPointF &point : std::as_const(m_drawing))
			vertices.append(Geo::toLatLon(point));
		region = Region::polygon(vertices);
	}

	if (region.isEmpty())
		return;
	setTool(Tool::Pan);
	setRegion(region);
	emit regionEdited(region);
}

QTransform MapView::regionTransform() const
{
	const QPointF offset = m_viewport.toScreen({m_viewport.wrapOffset(m_regionPath.boundingRect().center().x()), 0});
	return QTransform::fromTranslate(offset.x(), offset.y()).scale(m_viewport.scale(), m_viewport.scale());
}

QVector<MapView::Handle> MapView::handles() const
{
	QVector<Handle> handles;
	if (!m_region.isEditable() || m_tool != Tool::Pan)
		return handles;

	const QTransform transform = regionTransform();
	QVector<QPointF> points;
	for (const LatLon &vertex : m_region.vertices())
		points.append(transform.map(Geo::toWorld(vertex)));

	const QRectF bounds = transform.mapRect(m_regionPath.boundingRect());
	if (bounds.width() < 24 || bounds.height() < 24)
		return handles;

	for (int i = 0; i < points.size(); i++)
		handles.append({Handle::Vertex, i, points[i]});
	if (m_region.kind() == Region::Kind::Polygon && points.size() <= MaxMidpointHandles)
	{
		for (int i = 0; i < points.size(); i++)
			handles.append({Handle::Midpoint, i + 1, (points[i] + points[(i + 1) % points.size()]) / 2});
	}
	handles.append({Handle::Move, 0, bounds.center()});
	return handles;
}

MapView::Handle MapView::handleAt(QPointF position) const
{
	Handle best;
	double bestDistance = HitRadius;
	for (const Handle &handle : handles())
	{
		const double distance = QLineF(position, handle.position).length();
		if (distance < bestDistance)
		{
			best = handle;
			bestDistance = distance;
		}
	}
	return best;
}

bool MapView::isOnDivider(QPointF position) const
{
	return m_comparing && !m_region.isEmpty() && std::abs(position.x() - dividerX()) < 8;
}

//Input

void MapView::updateCursor(QPointF position)
{
	if (m_tool != Tool::Pan)
		setCursor(Qt::CrossCursor);
	else if (m_drag == Drag::Pan)
		setCursor(Qt::ClosedHandCursor);
	else if (m_drag == Drag::Divider || (m_drag == Drag::None && isOnDivider(position)))
		setCursor(Qt::SplitHCursor);
	else if (const Handle handle = m_drag == Drag::Handle ? m_handle : handleAt(position); handle.type != Handle::None)
		setCursor(handle.type == Handle::Move ? Qt::SizeAllCursor : Qt::PointingHandCursor);
	else
		setCursor(Qt::OpenHandCursor);
}

void MapView::mousePressEvent(QMouseEvent *event)
{
	const QPointF position = event->position();
	m_dragStart = m_dragLast = m_mouse = position;
	m_zoomAnimation.stop();
	m_targetZoom = m_viewport.zoom;

	if (event->button() == Qt::MiddleButton)
	{
		m_drag = Drag::Pan;
	}
	else if (event->button() == Qt::LeftButton)
	{
		if (m_tool == Tool::Rectangle)
		{
			if (m_drawing.isEmpty())
				addDrawingPoint(position);
			m_drag = Drag::Rectangle;
		}
		else if (m_tool == Tool::Polygon)
		{
			const bool closes = m_drawing.size() >= 3 && QLineF(position, m_viewport.toScreen(m_drawing.first() + QPointF(m_viewport.wrapOffset(m_drawing.first().x()), 0))).length() < HitRadius;
			if (closes)
				finishDrawing();
			else
				addDrawingPoint(position);
		}
		else if (m_handle = handleAt(position); m_handle.type != Handle::None && !(isOnDivider(position) && m_handle.type == Handle::Move))
		{
			m_drag = Drag::Handle;
			m_originalRegion = m_pressedRegion = m_region;
			if (m_handle.type == Handle::Midpoint)
			{
				const LatLon vertex = Geo::toLatLon(regionTransform().inverted().map(position));
				m_originalRegion = m_region.withVertexInserted(m_handle.index, vertex);
				m_handle.type = Handle::Vertex;
				setRegion(m_originalRegion);
			}
		}
		else if (isOnDivider(position))
		{
			m_drag = Drag::Divider;
		}
		else
		{
			m_drag = Drag::Pan;
		}
	}
	updateCursor(position);
}

void MapView::mouseMoveEvent(QMouseEvent *event)
{
	const QPointF position = event->position();
	m_mouse = position;
	emit cursorMoved(Geo::toLatLon(m_viewport.toWorld(position)));

	switch (m_drag)
	{
	case Drag::Pan:
		m_viewport.center -= (position - m_dragLast) / m_viewport.scale();
		normalizeCenter();
		m_dragLast = position;
		update();
		emit viewportChanged();
		break;
	case Drag::Divider:
		m_divider = qBound(0.02, position.x() / width(), 0.98);
		update();
		break;
	case Drag::Handle:
	{
		//Don't modify the region by accident when clicking on a handle
		if (m_region == m_originalRegion && QLineF(position, m_dragStart).length() < 3)
			break;
		const QTransform toWorld = regionTransform().inverted();
		if (m_handle.type == Handle::Move)
			setRegion(m_originalRegion.translated((position - m_dragStart) / m_viewport.scale()));
		else
			setRegion(m_originalRegion.withVertexMoved(m_handle.index, Geo::toLatLon(toWorld.map(position))));
		break;
	}
	case Drag::Rectangle:
	case Drag::None:
		if (!m_drawing.isEmpty() || m_tool != Tool::Pan)
			update();
		break;
	}
	updateCursor(position);
}

void MapView::mouseReleaseEvent(QMouseEvent *event)
{
	const Drag drag = std::exchange(m_drag, Drag::None);
	if (drag == Drag::Handle)
	{
		if (m_region != m_originalRegion)
			emit regionEdited(m_region);
		else
			setRegion(m_pressedRegion);
	}
	else if (drag == Drag::Rectangle && event->button() == Qt::LeftButton)
	{
		//The corners may be set either by dragging or by clicking twice.
		const QPointF first = m_viewport.toScreen(m_drawing.first() + QPointF(m_viewport.wrapOffset(m_drawing.first().x()), 0));
		const QPointF size = event->position() - first;
		if (std::abs(size.x()) > 4 && std::abs(size.y()) > 4)
		{
			addDrawingPoint(event->position());
			finishDrawing();
		}
	}
	updateCursor(event->position());
}

void MapView::mouseDoubleClickEvent(QMouseEvent *event)
{
	if (event->button() != Qt::LeftButton)
		return;

	if (m_tool == Tool::Polygon)
	{
		//The first click has already added the last vertex.
		finishDrawing();
	}
	else if (m_tool == Tool::Pan)
	{
		const Handle handle = handleAt(event->position());
		if (handle.type == Handle::Vertex)
		{
			const Region region = m_region.withVertexRemoved(handle.index);
			if (region != m_region)
			{
				setRegion(region);
				emit regionEdited(region);
			}
		}
		else if (handle.type == Handle::None)
		{
			animateZoom(std::round(m_targetZoom + 1), event->position());
		}
	}
	else
	{
		mousePressEvent(event);
	}
}

void MapView::wheelEvent(QWheelEvent *event)
{
	const double steps = event->angleDelta().y() / 120.0;
	if (steps != 0)
	{
		//Touchpads and high-resolution wheels send many small steps.
		if (std::abs(steps) >= 1)
			animateZoom(m_targetZoom + steps * 0.75, event->position());
		else
		{
			m_zoomAnimation.stop();
			m_targetZoom = qBound(MinZoom, m_viewport.zoom + steps * 0.75, MaxZoom);
			setZoomAround(m_targetZoom, event->position());
		}
	}
	event->accept();
}

bool MapView::event(QEvent *event)
{
	if (event->type() == QEvent::NativeGesture)
	{
		auto *gesture = static_cast<QNativeGestureEvent *>(event);
		if (gesture->gestureType() == Qt::ZoomNativeGesture)
		{
			m_targetZoom = qBound(MinZoom, m_viewport.zoom + std::log2(1 + gesture->value()), MaxZoom);
			setZoomAround(m_targetZoom, gesture->position());
			return true;
		}
	}
	return QWidget::event(event);
}

void MapView::keyPressEvent(QKeyEvent *event)
{
	switch (event->key())
	{
	case Qt::Key_Escape:
		if (m_tool == Tool::Pan)
			return QWidget::keyPressEvent(event);
		if (m_drawing.isEmpty())
			setTool(Tool::Pan);
		else
		{
			m_drawing.clear();
			update();
		}
		break;
	case Qt::Key_Backspace:
		if (m_drawing.isEmpty())
			return QWidget::keyPressEvent(event);
		m_drawing.removeLast();
		update();
		break;
	case Qt::Key_Return:
	case Qt::Key_Enter:
		finishDrawing();
		break;
	case Qt::Key_Plus:
	case Qt::Key_Equal:
		zoomBy(1);
		break;
	case Qt::Key_Minus:
		zoomBy(-1);
		break;
	default:
		QWidget::keyPressEvent(event);
	}
}

void MapView::leaveEvent(QEvent *)
{
	emit cursorLeft();
}

void MapView::contextMenuEvent(QContextMenuEvent *event)
{
	const QPointF position = event->reason() == QContextMenuEvent::Mouse ? QPointF(event->pos()) : QPointF(rect().center());
	emit contextMenuRequested(mapToGlobal(position.toPoint()), Geo::toLatLon(m_viewport.toWorld(position)));
}

//Painting

void MapView::paintEvent(QPaintEvent *)
{
	QPainter painter(this);
	painter.fillRect(rect(), QColor(38, 43, 48));

	for (XyzTileLayer *layer : std::as_const(m_basemap))
		layer->paint(painter, m_viewport);

	const QPainterPath region = regionTransform().map(m_regionPath);
	paintPreview(painter, region);
	painter.setRenderHint(QPainter::Antialiasing);
	paintCoverage(painter);
	paintRegion(painter, region);
	paintDrawing(painter);
	paintDecorations(painter);
}

void MapView::paintPreview(QPainter &painter, const QPainterPath &region)
{
	if (m_regionPath.isEmpty() || (!m_preview && !m_compared))
		return;

	//Focus on the region
	QPainterPath outside;
	outside.addRect(rect());
	painter.fillPath(outside.subtracted(region), QColor(0, 0, 0, 70));

	const auto paintLayer = [&](PreviewLayer *layer, const QRectF &side) {
		if (!layer)
			return;
		painter.save();
		painter.setClipRect(side);
		painter.setClipPath(region, Qt::IntersectClip);
		//Without this, the basemap would look like it's part of the historical imagery.
		painter.fillRect(rect(), QColor(52, 58, 64));
		painter.fillRect(rect(), QBrush(QColor(84, 92, 100), Qt::BDiagPattern));
		layer->paint(painter, m_viewport);
		painter.restore();
	};

	if (m_comparing)
	{
		paintLayer(m_preview, QRectF(0, 0, dividerX(), height()));
		paintLayer(m_compared, QRectF(dividerX(), 0, width() - dividerX(), height()));
	}
	else
	{
		paintLayer(m_preview, rect());
	}
	emit previewPainted();
}

void MapView::paintCoverage(QPainter &painter)
{
	for (const MapShape &shape : std::as_const(m_coverage))
	{
		const QRectF bounds = shape.path.boundingRect();
		const QPointF offset = m_viewport.toScreen({m_viewport.wrapOffset(bounds.center().x()), 0});
		const QTransform transform = QTransform::fromTranslate(offset.x(), offset.y()).scale(m_viewport.scale(), m_viewport.scale());
		painter.setBrush(Qt::NoBrush);
		painter.setPen(QPen(OutlineColor, 3));
		painter.drawPath(transform.map(shape.path));
		painter.setPen(QPen(Qt::white, 1.2, Qt::DashLine));
		painter.drawPath(transform.map(shape.path));

		const QRectF screen = transform.mapRect(bounds);
		if (!shape.label.isEmpty() && screen.width() > 90 && screen.height() > 24)
		{
			//The center of an irregular shape may be outside of it.
			QPointF position = screen.center();
			const QPainterPath path = transform.map(shape.path);
			for (int i = 1; i < 8 && !path.contains(position); i++)
				position = QPointF(screen.left() + screen.width() * i / 8, screen.top() + screen.height() * ((i * 3) % 8) / 8);
			paintLabel(painter, position, shape.label);
		}
	}
}

void MapView::paintRegion(QPainter &painter, const QPainterPath &region)
{
	if (m_regionPath.isEmpty())
		return;

	painter.setBrush(Qt::NoBrush);
	painter.setPen(QPen(OutlineColor, 4));
	painter.drawPath(region);
	painter.setPen(QPen(RegionColor, 2));
	painter.drawPath(region);

	for (const Handle &handle : handles())
	{
		painter.setPen(QPen(OutlineColor, 1));
		if (handle.type == Handle::Vertex)
		{
			painter.setBrush(Qt::white);
			painter.drawEllipse(handle.position, HandleRadius, HandleRadius);
		}
		else if (handle.type == Handle::Midpoint)
		{
			painter.setBrush(RegionColor);
			painter.drawEllipse(handle.position, HandleRadius - 2, HandleRadius - 2);
		}
		else if (QLineF(m_mouse, handle.position).length() < 60 && !m_comparing && (underMouse() || m_drag == Drag::Handle))
		{
			//Only shown when it's needed, to not obscure the imagery
			painter.setBrush(LabelBackground);
			painter.drawEllipse(handle.position, 11, 11);
			painter.setPen(QPen(Qt::white, 1.6, Qt::SolidLine, Qt::RoundCap));
			for (const QPointF &direction : {QPointF(1, 0), QPointF(-1, 0), QPointF(0, 1), QPointF(0, -1)})
			{
				const QPointF tip = handle.position + direction * 7, side(direction.y() * 2.5, direction.x() * 2.5);
				painter.drawLine(handle.position, tip);
				painter.drawLine(tip, tip - direction * 2.5 + side);
				painter.drawLine(tip, tip - direction * 2.5 - side);
			}
		}
	}

	if (m_drag == Drag::Handle)
		paintLabel(painter, region.boundingRect().center() + QPointF(0, 26), formatSize(m_region));
}

void MapView::paintDrawing(QPainter &painter)
{
	QString hint;
	if (m_tool == Tool::Rectangle)
	{
		hint = m_drawing.isEmpty() ? tr("Drag to draw a rectangle. Esc to cancel") : tr("Release or click to set the opposite corner");
	}
	else if (m_tool == Tool::Polygon)
	{
		hint = m_drawing.size() < 3 ? tr("Click to add vertices. Esc to cancel") : tr("Double-click, press Enter, or click the first vertex to finish. Backspace removes the last vertex");
	}

	if (!m_drawing.isEmpty())
	{
		QVector<QPointF> world = m_drawing;
		const QPointF mouse = continuousWorld(m_mouse, world.last());
		QPolygonF points;
		if (m_tool == Tool::Rectangle)
			world = {world[0], {world[0].x(), mouse.y()}, mouse, {mouse.x(), world[0].y()}};
		else
			world.append(mouse);

		const double wrap = m_viewport.wrapOffset(world.last().x());
		for (const QPointF &point : std::as_const(world))
			points.append(m_viewport.toScreen(point + QPointF(wrap, 0)));

		painter.setBrush(QColor(RegionColor.red(), RegionColor.green(), RegionColor.blue(), 40));
		painter.setPen(QPen(OutlineColor, 4));
		painter.drawPolygon(points);
		painter.setPen(QPen(RegionColor, 2));
		painter.drawPolygon(points);

		if (m_tool == Tool::Rectangle)
		{
			const Region region = Region::rectangle(Geo::toLatLon(world[0]), Geo::toLatLon(world[2]));
			const QRectF bounds = points.boundingRect();
			if (bounds.width() > 8)
				paintLabel(painter, QPointF(bounds.center().x(), bounds.bottom() + 18), formatSize(region));
		}
		else
		{
			painter.setPen(QPen(OutlineColor, 1));
			painter.setBrush(Qt::white);
			for (int i = 0; i < points.size() - 1; i++)
				painter.drawEllipse(points[i], HandleRadius, HandleRadius);
		}
	}

	if (!hint.isEmpty())
		paintLabel(painter, QPointF(width() / 2.0, height() - 28), hint);
}

void MapView::paintLabel(QPainter &painter, QPointF center, const QString &text) const
{
	const QFontMetricsF metrics(painter.font());
	QRectF rect(0, 0, metrics.horizontalAdvance(text) + 18, metrics.height() + 8);
	rect.moveCenter(center);
	painter.setPen(Qt::NoPen);
	painter.setBrush(LabelBackground);
	painter.drawRoundedRect(rect, 4, 4);
	painter.setPen(Qt::white);
	painter.drawText(rect, Qt::AlignCenter, text);
}

void MapView::paintDecorations(QPainter &painter)
{
	if (m_comparing && !m_regionPath.isEmpty())
	{
		const double x = dividerX(), y = height() / 2.0;
		painter.setPen(QPen(OutlineColor, 4));
		painter.drawLine(QPointF(x, 0), QPointF(x, height()));
		painter.setPen(QPen(Qt::white, 2));
		painter.drawLine(QPointF(x, 0), QPointF(x, height()));
		painter.setBrush(Qt::white);
		painter.setPen(QPen(OutlineColor, 1));
		painter.drawEllipse(QPointF(x, y), 14, 14);
		painter.setPen(QPen(QColor(40, 46, 52), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		for (const int side : {-1, 1})
			painter.drawPolyline(QPolygonF{QPointF(x + side * 4, y - 4), QPointF(x + side * 8, y), QPointF(x + side * 4, y + 4)});
	}

	if (m_marker)
	{
		QPointF world = Geo::toWorld(*m_marker);
		world.rx() += m_viewport.wrapOffset(world.x());
		const QPointF tip = m_viewport.toScreen(world);
		QPainterPath pin(tip);
		pin.cubicTo(tip + QPointF(-3, -10), tip + QPointF(-9, -13), tip + QPointF(-9, -20));
		pin.arcTo(QRectF(tip.x() - 9, tip.y() - 29, 18, 18), 180, -180);
		pin.cubicTo(tip + QPointF(9, -13), tip + QPointF(3, -10), tip);
		painter.setPen(QPen(Qt::white, 1.5));
		painter.setBrush(QColor(214, 48, 49));
		painter.drawPath(pin);
		painter.setBrush(Qt::white);
		painter.setPen(Qt::NoPen);
		painter.drawEllipse(tip + QPointF(0, -20), 3, 3);
	}

	//Scale bar
	const double metersPerPixel = Geo::resolution(center().lat, m_viewport.zoom);
	const double maxLength = 120 * metersPerPixel;
	const double magnitude = std::pow(10, std::floor(std::log10(maxLength)));
	const double length = maxLength / magnitude >= 5 ? 5 * magnitude : maxLength / magnitude >= 2 ? 2 * magnitude : magnitude;
	const double pixels = length / metersPerPixel;
	const QString scaleText = length >= 1000 ? tr("%1 km").arg(length / 1000) : tr("%1 m").arg(length);
	const QPointF origin(12, height() - 12);
	const QPolygonF bar{origin - QPointF(0, 6), origin, origin + QPointF(pixels, 0), origin + QPointF(pixels, -6)};
	painter.setBrush(Qt::NoBrush);
	painter.setPen(QPen(OutlineColor, 4));
	painter.drawPolyline(bar);
	painter.setPen(QPen(Qt::white, 2));
	painter.drawPolyline(bar);

	const auto drawOutlined = [&painter](QPointF position, const QString &text) {
		QPainterPath path;
		path.addText(position, painter.font(), text);
		painter.setBrush(Qt::NoBrush);
		painter.setPen(QPen(QColor(0, 0, 0, 170), 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		painter.drawPath(path);
		painter.fillPath(path, Qt::white);
	};
	drawOutlined(origin + QPointF(6, -8), scaleText);

	if (!m_attribution.isEmpty())
	{
		QFont font = painter.font();
		font.setPointSizeF(font.pointSizeF() * 0.85);
		painter.setFont(font);
		drawOutlined({width() - QFontMetricsF(font).horizontalAdvance(m_attribution) - 8, height() - 8.0}, m_attribution);
	}
}
