#include "PreviewLayer.h"

#include "core/ServiceClient.h"

static constexpr int MaxRequests = 8;

PreviewLayer::PreviewLayer(const PreviewSource &source, ServiceClient *service, QObject *parent)
	: TileLayer(source.provider == Provider::Wayback ? Grid::WebMercator : Grid::PlateCarree, source.zoom, MaxRequests, parent)
	, m_source(source)
	, m_service(service)
{
	m_minZoom = 1;
}

int PreviewLayer::tileZoom(double mapZoom, double devicePixelRatio) const
{
	//The available dates are different for each zoom level. Prefer the one that will be exported,
	//although it needs more tiles. They are cached, so they don't have to be downloaded again for the export.
	return mapZoom > m_source.zoom - 1.3 ? m_source.zoom : TileLayer::tileZoom(mapZoom, devicePixelRatio);
}

void PreviewLayer::fetch(const TileKey &key)
{
	QJsonObject parameters{
		{QStringLiteral("provider"), providerId(m_source.provider)},
		{QStringLiteral("zoom"), key.zoom},
		{QStringLiteral("column"), key.column},
		{QStringLiteral("row"), key.row},
	};
	if (m_source.provider == Provider::Wayback)
	{
		parameters[QStringLiteral("layerId")] = m_source.layerId;
	}
	else
	{
		parameters[QStringLiteral("dates")] = QJsonArray{isoDate(m_source.date)};
		parameters[QStringLiteral("dateMatch")] = dateMatchId(m_source.dateMatch);
	}

	m_service->request(QStringLiteral("tile"), parameters, this, [this, key](const QJsonObject &response, const QString &error) {
		if (!error.isEmpty())
		{
			m_lastError = error;
			tileFailed(key);
			return;
		}
		m_lastError.clear();

		Tile tile;
		if (!tile.pixmap.loadFromData(QByteArray::fromBase64(response[QStringLiteral("data")].toString().toLatin1())))
		{
			tileLoaded(key, {});
			return;
		}

		//Imagery from a lower zoom level covers more than this tile.
		if (const int levels = key.zoom - response[QStringLiteral("level")].toInt(key.zoom); levels > 0)
		{
			const int count = 1 << levels, size = tile.pixmap.width() / count;
			const int column = key.column % count, row = key.row % count;
			tile.pixmap = tile.pixmap.copy(column * size, (m_source.provider == Provider::Wayback ? row : count - 1 - row) * size, size, size);
		}

		if (!response[QStringLiteral("exact")].toBool())
		{
			const QString date = response[QStringLiteral("date")].toString();
			tile.label = date.isEmpty() ? tr("Unknown date") : date;
		}
		tileLoaded(key, tile);
	});
}
