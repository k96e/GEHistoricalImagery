#include "DateEntry.h"

#include <QJsonArray>

QVector<GeoPolygon> polygonsFromJson(const QJsonArray &json)
{
	QVector<GeoPolygon> polygons;
	for (const QJsonValue &polygonJson : json)
	{
		GeoPolygon polygon;
		for (const QJsonValue &ringJson : polygonJson.toArray())
		{
			const QJsonArray coordinates = ringJson.toArray();
			QVector<LatLon> ring;
			ring.reserve(coordinates.size() / 2);
			for (int i = 0; i + 1 < coordinates.size(); i += 2)
				ring.append({coordinates[i + 1].toDouble(), coordinates[i].toDouble()});
			//Closing vertices are implied
			if (ring.size() > 1 && ring.first() == ring.last())
				ring.removeLast();
			polygon.append(ring);
		}
		polygons.append(polygon);
	}
	return polygons;
}

DateEntry DateEntry::fromJson(const QJsonObject &json)
{
	DateEntry entry;
	entry.date = QDate::fromString(json[QStringLiteral("date")].toString(), Qt::ISODate);
	entry.coverage = json[QStringLiteral("coverage")].toDouble();
	entry.complete = json[QStringLiteral("complete")].toBool();
	entry.layerId = json[QStringLiteral("layerId")].toInt();
	for (const QJsonValue &rect : json[QStringLiteral("rects")].toArray())
		entry.coveredAreas.append(QRectF(QPointF(rect[0].toDouble(), rect[1].toDouble()), QPointF(rect[2].toDouble(), rect[3].toDouble())));
	for (const QJsonValue &captureJson : json[QStringLiteral("captures")].toArray())
	{
		Capture capture;
		capture.date = QDate::fromString(captureJson[QStringLiteral("date")].toString(), Qt::ISODate);
		if (const QJsonValue coverage = captureJson[QStringLiteral("coverage")]; coverage.isDouble())
			capture.coverage = coverage.toDouble();
		capture.polygons = polygonsFromJson(captureJson[QStringLiteral("polygons")].toArray());
		entry.captures.append(capture);
	}
	return entry;
}

QString dateMatchId(DateMatch match)
{
	switch (match)
	{
	case DateMatch::Exact:
		return QStringLiteral("Exact");
	case DateMatch::ClosestBefore:
		return QStringLiteral("ClosestBefore");
	case DateMatch::ClosestAfter:
		return QStringLiteral("ClosestAfter");
	case DateMatch::Closest:
		break;
	}
	return QStringLiteral("Closest");
}
