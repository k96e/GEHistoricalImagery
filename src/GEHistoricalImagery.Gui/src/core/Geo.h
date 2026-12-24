#pragma once

#include <QPointF>
#include <QRectF>
#include <QString>
#include <QVector>
#include <optional>

enum class Provider
{
	TimeMachine,
	Wayback
};

/// The name used by the backend
QString providerId(Provider provider);
Provider providerFromId(const QString &id);

struct LatLon
{
	double lat = 0;
	double lon = 0;

	bool operator==(const LatLon &other) const { return lat == other.lat && lon == other.lon; }
};

/// Exterior ring followed by the interior rings
using GeoPolygon = QVector<QVector<LatLon>>;

/// Conversions to "world" coordinates: web mercator, normalized so that the whole world is the unit square
/// with its origin in the northwest. X is not limited to [0, 1], so shapes may cross the antimeridian.
namespace Geo
{
	constexpr double MaxLatitude = 85.0511287798;
	constexpr double EarthCircumference = 40075016.68557849;
	constexpr int TileSize = 256;

	QPointF toWorld(LatLon coordinate);
	LatLon toLatLon(QPointF world);
	double latitudeToWorldY(double latitude);

	/// Ground resolution in meters per pixel
	double resolution(double latitude, double zoom);
	/// Great-circle distance in meters
	double distance(LatLon a, LatLon b);
	/// EPSG code of the WGS 84 / UTM zone containing the coordinate
	int utmEpsg(LatLon coordinate);

	/// Format for display and for the backend's command line
	QString format(LatLon coordinate, int decimals = 6);

	struct Location
	{
		LatLon coordinate;
		std::optional<double> zoom;
	};

	/// Parses decimal degrees, degrees-minutes-seconds with hemispheres, and links to common web maps.
	std::optional<Location> parseLocation(const QString &text);
}
