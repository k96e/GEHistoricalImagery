#include "Basemap.h"

#include "core/AppSettings.h"

#include <QCoreApplication>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QNetworkReply>
#include <QStandardPaths>

static constexpr int MaxRequests = 8;
static constexpr qint64 DiskCacheBytes = 256 * 1024 * 1024;

QVector<BasemapSource> BasemapSource::all()
{
	const QString esri = QStringLiteral("https://services.arcgisonline.com/ArcGIS/rest/services/");
	const QString tile = QStringLiteral("/MapServer/tile/{z}/{y}/{x}");
	const QString imageryCredits = QStringLiteral("Esri, Maxar, Earthstar Geographics");
	const BasemapSource::Layer imagery{esri + QStringLiteral("World_Imagery") + tile, false};

	QVector<BasemapSource> sources{
		{QStringLiteral("hybrid"), QCoreApplication::translate("Basemap", "Satellite with labels"),
			{imagery, {esri + QStringLiteral("Reference/World_Transportation") + tile}, {esri + QStringLiteral("Reference/World_Boundaries_and_Places") + tile}}, 19, imageryCredits},
		{QStringLiteral("imagery"), QCoreApplication::translate("Basemap", "Satellite"), {imagery}, 19, imageryCredits},
		{QStringLiteral("streets"), QCoreApplication::translate("Basemap", "Streets"), {{esri + QStringLiteral("World_Street_Map") + tile}}, 19, QStringLiteral("Esri, HERE, Garmin, OpenStreetMap contributors")},
		{QStringLiteral("osm"), QStringLiteral("OpenStreetMap"), {{QStringLiteral("https://tile.openstreetmap.org/{z}/{x}/{y}.png")}}, 19, QStringLiteral("© OpenStreetMap contributors")},
	};
	if (const QString custom = AppSettings::instance().customBasemapUrl(); !custom.isEmpty())
		sources.append({QStringLiteral("custom"), QCoreApplication::translate("Basemap", "Custom"), {{custom}}, 22, {}});
	return sources;
}

QByteArray userAgent()
{
	return "GEHistoricalImageryGui/" + QCoreApplication::applicationVersion().toUtf8();
}

QNetworkAccessManager *createNetworkManager(QObject *parent)
{
	auto *network = new QNetworkAccessManager(parent);
	auto *cache = new QNetworkDiskCache(network);
	cache->setCacheDirectory(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/basemap"));
	cache->setMaximumCacheSize(DiskCacheBytes);
	network->setCache(cache);
	network->setTransferTimeout(20000);
	return network;
}

XyzTileLayer::XyzTileLayer(const BasemapSource::Layer &source, int maxZoom, QNetworkAccessManager *network, QObject *parent)
	: TileLayer(Grid::WebMercator, maxZoom, MaxRequests, parent)
	, m_source(source)
	, m_network(network)
{
}

int XyzTileLayer::tileZoom(double mapZoom, double devicePixelRatio) const
{
	return TileLayer::tileZoom(mapZoom, m_source.hasText ? 1 : devicePixelRatio);
}

void XyzTileLayer::fetch(const TileKey &key)
{
	QString url = m_source.url;
	url.replace(QLatin1String("{x}"), QString::number(key.column))
		.replace(QLatin1String("{y}"), QString::number(key.row))
		.replace(QLatin1String("{z}"), QString::number(key.zoom));

	QNetworkRequest request{QUrl(url)};
	request.setHeader(QNetworkRequest::UserAgentHeader, userAgent());
	request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferCache);
	QNetworkReply *reply = m_network->get(request);
	connect(reply, &QNetworkReply::finished, this, [this, reply, key] {
		reply->deleteLater();
		Tile tile;
		if (reply->error() == QNetworkReply::NoError && tile.pixmap.loadFromData(reply->readAll()))
			tileLoaded(key, tile);
		else if (reply->error() == QNetworkReply::ContentNotFoundError)
			tileLoaded(key, {});
		else
			tileFailed(key);
	});
}
