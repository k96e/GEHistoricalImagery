#pragma once

#include "core/Geo.h"

#include <QLineEdit>
#include <QPointer>

class QNetworkAccessManager;
class QNetworkReply;

/// Finds coordinates, links to web maps, and place names
class SearchBox : public QLineEdit
{
	Q_OBJECT

public:
	explicit SearchBox(QWidget *parent = nullptr);

signals:
	void locationFound(LatLon location, double zoom);
	/// Degrees: x = longitude, y = latitude
	void placeFound(LatLon location, const QRectF &bounds);
	void failed(const QString &message);

private:
	void search();
	void showResults(const QByteArray &json);

	QNetworkAccessManager *m_network;
	QPointer<QNetworkReply> m_reply;
};
