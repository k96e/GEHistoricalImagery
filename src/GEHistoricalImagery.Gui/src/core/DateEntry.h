#pragma once

#include "Geo.h"

#include <QDate>
#include <QJsonArray>
#include <QJsonObject>
#include <QVector>
#include <optional>

/// Part of the region captured on one date
struct Capture
{
	QDate date;
	std::optional<double> coverage;
	QVector<GeoPolygon> polygons;
};

/// Imagery which can be previewed and exported
struct DateEntry
{
	/// Time Machine: capture date. Wayback: release date
	QDate date;
	/// Fraction [0, 1] of the region with imagery. Not set if it wasn't queried
	std::optional<double> coverage;
	/// Time Machine: all of the region was captured on this date.
	/// Wayback: all of the region was captured on the same date.
	bool complete = false;
	/// Time Machine only: covered areas in degrees, x = longitude, y = latitude
	QVector<QRectF> coveredAreas;
	/// Wayback only: capture dates of the imagery, newest first
	QVector<Capture> captures;
	int layerId = 0;
	/// Included in the export
	bool checked = false;

	static DateEntry fromJson(const QJsonObject &json);
};

/// Parse the backend's polygons -> rings -> alternating longitudes and latitudes
QVector<GeoPolygon> polygonsFromJson(const QJsonArray &json);

/// The backend's date format
inline QString isoDate(QDate date) { return date.toString(Qt::ISODate); }

/// How to choose imagery for tiles which weren't captured on the requested date
enum class DateMatch
{
	Closest,
	ClosestBefore,
	ClosestAfter,
	Exact
};

QString dateMatchId(DateMatch match);
