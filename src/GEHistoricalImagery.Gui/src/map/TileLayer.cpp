#include "TileLayer.h"

#include <QDateTime>
#include <algorithm>

static constexpr int CacheSizeKb = 192 * 1024;
static constexpr int MaxParentLevels = 6;
static constexpr int RetryDelayMs = 15000;
/// Labels don't fit on smaller tiles
static constexpr int MinLabeledTileSize = 110;

TileLayer::TileLayer(Grid grid, int maxZoom, int maxRequests, QObject *parent)
	: QObject(parent)
	, m_maxZoom(maxZoom)
	, m_grid(grid)
	, m_maxRequests(maxRequests)
	, m_cache(CacheSizeKb)
{
}

int TileLayer::tileZoom(double mapZoom, double devicePixelRatio) const
{
	return qBound(m_minZoom, qRound(mapZoom + std::log2(devicePixelRatio)), m_maxZoom);
}

QRectF TileLayer::tileRect(const TileKey &key) const
{
	const double size = std::exp2(-key.zoom);
	if (m_grid == Grid::WebMercator)
		return {key.column * size, key.row * size, size, size};

	const double south = key.row * size * 360 - 180;
	const double top = Geo::latitudeToWorldY(south + size * 360), bottom = Geo::latitudeToWorldY(south);
	return {key.column * size, top, size, bottom - top};
}

QVector<TileKey> TileLayer::tilesInside(QRectF world, int zoom) const
{
	const int count = 1 << zoom;
	const int firstColumn = int(std::floor(world.left() * count)), lastColumn = int(std::ceil(world.right() * count)) - 1;
	int firstRow, lastRow;
	if (m_grid == Grid::WebMercator)
	{
		firstRow = int(std::floor(world.top() * count));
		lastRow = int(std::ceil(world.bottom() * count)) - 1;
	}
	else
	{
		firstRow = int(std::floor((Geo::toLatLon({0, std::min(1.0, world.bottom())}).lat + 180) / 360 * count));
		lastRow = int(std::ceil((Geo::toLatLon({0, std::max(0.0, world.top())}).lat + 180) / 360 * count)) - 1;
	}
	firstRow = std::max(0, firstRow);
	lastRow = std::min(count - 1, lastRow);

	QVector<TileKey> keys;
	for (int row = firstRow; row <= lastRow; row++)
	{
		//Columns outside of the world repeat it.
		for (int column = firstColumn; column <= lastColumn; column++)
			keys.append({zoom, column, row});
	}
	return keys;
}

static TileKey wrapped(const TileKey &key)
{
	const int count = 1 << key.zoom;
	return {key.zoom, ((key.column % count) + count) % count, key.row};
}

bool TileLayer::drawTile(QPainter &painter, const Viewport &viewport, const TileKey &key, double wrap, bool withLabel)
{
	const Tile *tile = m_cache.object(key);
	if (!tile)
		return false;
	if (tile->pixmap.isNull())
		return true;

	const QRectF world = tileRect(key).translated(wrap, 0);
	//Round both corners, so that there are neither gaps nor overlaps between tiles
	const auto toPixels = [&viewport](QPointF p) { return viewport.toScreen(p).toPoint(); };

	//Tiles in degrees have to be stretched. The difference is less than one pixel at high zoom levels.
	const int strips = m_grid == Grid::PlateCarree && key.zoom < 11 ? 16 : 1;
	const QSizeF source = tile->pixmap.size();
	const double size = std::exp2(-key.zoom);
	for (int i = 0; i < strips; i++)
	{
		double top = world.top(), bottom = world.bottom();
		if (strips > 1)
		{
			const double north = (key.row + 1) * size * 360 - 180, height = size * 360;
			top = Geo::latitudeToWorldY(north - height * i / strips);
			bottom = Geo::latitudeToWorldY(north - height * (i + 1) / strips);
		}
		const QRect target(toPixels({world.left(), top}), toPixels({world.right(), bottom}) - QPoint(1, 1));
		painter.drawPixmap(QRectF(target), tile->pixmap, QRectF(0, source.height() * i / strips, source.width(), source.height() / strips));
	}

	if (withLabel && !tile->label.isEmpty())
	{
		m_labels.insert(tile->label);
		const QRectF screen(viewport.toScreen(world.topLeft()), viewport.toScreen(world.bottomRight()));
		if (screen.width() >= MinLabeledTileSize)
		{
			const QFontMetrics metrics = painter.fontMetrics();
			const QRectF badge(screen.topLeft() + QPointF(4, 4), QSizeF(metrics.horizontalAdvance(tile->label) + 10, metrics.height() + 4));
			painter.fillRect(badge, QColor(0, 0, 0, 150));
			painter.setPen(Qt::white);
			painter.drawText(badge, Qt::AlignCenter, tile->label);
		}
	}
	return true;
}

void TileLayer::paint(QPainter &painter, const Viewport &viewport)
{
	m_wanted.clear();
	m_labels.clear();
	m_visible = 0;
	m_loading = 0;

	QRectF visible = viewport.worldRect();
	if (painter.hasClipping())
	{
		const QRectF clip = painter.clipBoundingRect();
		visible &= QRectF(viewport.toWorld(clip.topLeft()), viewport.toWorld(clip.bottomRight()));
	}
	if (visible.isEmpty())
		return;

	painter.save();
	painter.setRenderHint(QPainter::SmoothPixmapTransform);

	const int zoom = tileZoom(viewport.zoom, painter.device()->devicePixelRatioF());
	m_paintedZoom = zoom;
	QVector<TileKey> keys = tilesInside(visible, zoom);

	//Load the center of the map first
	std::sort(keys.begin(), keys.end(), [this, &viewport](const TileKey &a, const TileKey &b) {
		const QPointF da = tileRect(a).center() - viewport.center, db = tileRect(b).center() - viewport.center;
		return QPointF::dotProduct(da, da) < QPointF::dotProduct(db, db);
	});

	QVector<QPair<TileKey, double>> ready;
	for (const TileKey &unwrapped : std::as_const(keys))
	{
		const TileKey key = wrapped(unwrapped);
		const double wrap = (unwrapped.column - key.column) * std::exp2(-zoom);
		m_visible++;
		if (m_cache.contains(key))
		{
			ready.append({key, wrap});
			continue;
		}

		const bool failed = m_failed.contains(key) && QDateTime::currentMSecsSinceEpoch() - m_failed[key] < RetryDelayMs;
		if (!failed)
		{
			m_loading++;
			m_wanted.append(key);
		}

		//Draw the best substitute: a tile from a lower zoom level, then all available tiles from the next one on top of it
		painter.save();
		const QRectF world = tileRect(key).translated(wrap, 0);
		painter.setClipRect(QRectF(viewport.toScreen(world.topLeft()), viewport.toScreen(world.bottomRight())), Qt::IntersectClip);
		for (int level = 1; level <= std::min(MaxParentLevels, zoom - m_minZoom); level++)
		{
			if (drawTile(painter, viewport, {zoom - level, key.column >> level, key.row >> level}, wrap, false))
				break;
		}
		if (zoom < m_maxZoom)
		{
			for (int child = 0; child < 4; child++)
				drawTile(painter, viewport, {zoom + 1, key.column * 2 + child % 2, key.row * 2 + child / 2}, wrap, false);
		}
		painter.restore();
	}
	for (const auto &[key, wrap] : std::as_const(ready))
		drawTile(painter, viewport, key, wrap, true);

	painter.restore();
	requestTiles();
}

void TileLayer::requestTiles()
{
	//Tiles which are no longer visible were removed from the list by the last call to paint.
	while (m_active.size() < m_maxRequests && !m_wanted.isEmpty())
	{
		const TileKey key = m_wanted.takeFirst();
		if (m_active.contains(key))
			continue;
		m_active.insert(key);
		fetch(key);
	}
}

void TileLayer::tileLoaded(const TileKey &key, const Tile &tile)
{
	m_active.remove(key);
	m_failed.remove(key);
	const int cost = std::max(1, tile.pixmap.width() * tile.pixmap.height() * 4 / 1024);
	m_cache.insert(key, new Tile(tile), cost);
	requestTiles();
	emit changed();
}

void TileLayer::tileFailed(const TileKey &key)
{
	m_active.remove(key);
	m_failed.insert(key, QDateTime::currentMSecsSinceEpoch());
	requestTiles();
	emit changed();
}

void TileLayer::retryFailed()
{
	m_failed.clear();
	emit changed();
}
