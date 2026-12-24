#pragma once

#include "TileLayer.h"

#include <QPointer>

class QNetworkAccessManager;

struct BasemapSource
{
	struct Layer
	{
		/// With {x}, {y}, and {z}
		QString url;
		/// Text would be too small if tiles from a higher zoom level were used on high-resolution displays.
		bool hasText = true;
	};

	QString id;
	QString name;
	/// Drawn from first to last
	QVector<Layer> layers;
	int maxZoom = 19;
	QString attribution;

	static QVector<BasemapSource> all();
};

/// Tiles from a public web map
class XyzTileLayer : public TileLayer
{
	Q_OBJECT

public:
	XyzTileLayer(const BasemapSource::Layer &source, int maxZoom, QNetworkAccessManager *network, QObject *parent);

protected:
	int tileZoom(double mapZoom, double devicePixelRatio) const override;
	void fetch(const TileKey &key) override;

private:
	BasemapSource::Layer m_source;
	QNetworkAccessManager *m_network;
};

/// Shared by all of the application's requests to public web services
QNetworkAccessManager *createNetworkManager(QObject *parent);
QByteArray userAgent();
