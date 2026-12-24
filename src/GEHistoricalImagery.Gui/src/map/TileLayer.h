#pragma once

#include "Viewport.h"

#include <QCache>
#include <QObject>
#include <QPainter>
#include <QPixmap>
#include <QSet>

struct TileKey
{
	int zoom = 0;
	int column = 0;
	int row = 0;

	bool operator==(const TileKey &other) const { return zoom == other.zoom && column == other.column && row == other.row; }
};

inline size_t qHash(const TileKey &key, size_t seed = 0)
{
	return qHashMulti(seed, key.zoom, key.column, key.row);
}

struct Tile
{
	/// Null if there is no imagery
	QPixmap pixmap;
	/// Displayed in the tile's corner
	QString label;
};

/// Loads tiles on demand and draws them. While tiles are loading, tiles from other zoom levels are drawn in their place.
class TileLayer : public QObject
{
	Q_OBJECT

public:
	enum class Grid
	{
		/// Square tiles in web mercator projection, rows increase to the south
		WebMercator,
		/// Square tiles in degrees, rows increase to the north
		PlateCarree
	};

	TileLayer(Grid grid, int maxZoom, int maxRequests, QObject *parent);

	void paint(QPainter &painter, const Viewport &viewport);

	int visibleTiles() const { return m_visible; }
	int loadingTiles() const { return m_loading; }
	int paintedZoom() const { return m_paintedZoom; }
	/// Labels of the visible tiles
	const QSet<QString> &visibleLabels() const { return m_labels; }

	void clear();
	/// Don't load more tiles until the layer is painted again
	void pause() { m_wanted.clear(); }
	/// Try to load failed tiles again
	void retryFailed();

	QRectF tileRect(const TileKey &key) const;
	QVector<TileKey> tilesInside(QRectF world, int zoom) const;

signals:
	void changed();

protected:
	/// The zoom level of the tiles for the zoom level of the map, which includes the display's scale factor
	virtual int tileZoom(double mapZoom) const { return qBound(m_minZoom, qRound(mapZoom), m_maxZoom); }
	/// Load a tile and call one of the methods below
	virtual void fetch(const TileKey &key) = 0;
	void tileLoaded(const TileKey &key, const Tile &tile);
	void tileFailed(const TileKey &key);

	int m_minZoom = 0;
	int m_maxZoom;

private:
	bool drawTile(QPainter &painter, const Viewport &viewport, const TileKey &key, double wrap, bool withLabel);
	void requestTiles();

	Grid m_grid;
	int m_maxRequests;
	QCache<TileKey, Tile> m_cache;
	QSet<TileKey> m_active;
	QHash<TileKey, qint64> m_failed;
	QVector<TileKey> m_wanted;
	int m_visible = 0;
	int m_paintedZoom = 0;
	int m_loading = 0;
	QSet<QString> m_labels;
};
