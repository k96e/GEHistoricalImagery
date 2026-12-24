#pragma once

#include "TileLayer.h"

#include <QPointer>

class QNetworkAccessManager;

struct BasemapSource
{
	QString id;
	QString name;
	/// With {x}, {y}, and {z}. Drawn from first to last
	QStringList urls;
	int maxZoom = 19;
	QString attribution;

	static QVector<BasemapSource> all();
};

/// Tiles from a public web map
class XyzTileLayer : public TileLayer
{
	Q_OBJECT

public:
	XyzTileLayer(const QString &url, int maxZoom, QNetworkAccessManager *network, QObject *parent);

protected:
	void fetch(const TileKey &key) override;

private:
	QString m_url;
	QNetworkAccessManager *m_network;
};

/// Shared by all of the application's requests to public web services
QNetworkAccessManager *createNetworkManager(QObject *parent);
QByteArray userAgent();
