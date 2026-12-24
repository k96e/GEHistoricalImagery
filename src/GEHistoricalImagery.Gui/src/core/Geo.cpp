#include "Geo.h"

#include <QRegularExpression>
#include <QtMath>
#include <cmath>

QString providerId(Provider provider)
{
	return provider == Provider::Wayback ? QStringLiteral("Wayback") : QStringLiteral("TM");
}

Provider providerFromId(const QString &id)
{
	return id.compare(QLatin1String("Wayback"), Qt::CaseInsensitive) == 0 ? Provider::Wayback : Provider::TimeMachine;
}

namespace Geo
{

double latitudeToWorldY(double latitude)
{
	const double radians = qDegreesToRadians(qBound(-MaxLatitude, latitude, MaxLatitude));
	return 0.5 - std::log(std::tan(M_PI / 4 + radians / 2)) / (2 * M_PI);
}

QPointF toWorld(LatLon coordinate)
{
	return {coordinate.lon / 360 + 0.5, latitudeToWorldY(coordinate.lat)};
}

LatLon toLatLon(QPointF world)
{
	const double latitude = qRadiansToDegrees(2 * std::atan(std::exp((0.5 - world.y()) * 2 * M_PI)) - M_PI / 2);
	return {latitude, (world.x() - 0.5) * 360};
}

double resolution(double latitude, double zoom)
{
	return EarthCircumference * std::cos(qDegreesToRadians(latitude)) / (TileSize * std::exp2(zoom));
}

double distance(LatLon a, LatLon b)
{
	constexpr double radius = 6371008.8;
	const double lat1 = qDegreesToRadians(a.lat), lat2 = qDegreesToRadians(b.lat);
	const double sinLat = std::sin((lat2 - lat1) / 2);
	const double sinLon = std::sin(qDegreesToRadians(b.lon - a.lon) / 2);
	return 2 * radius * std::asin(std::sqrt(sinLat * sinLat + std::cos(lat1) * std::cos(lat2) * sinLon * sinLon));
}

int utmEpsg(LatLon coordinate)
{
	const double longitude = coordinate.lon - 360 * std::floor((coordinate.lon + 180) / 360);
	const int zone = qBound(1, int(std::floor((longitude + 180) / 6)) + 1, 60);
	return (coordinate.lat >= 0 ? 32600 : 32700) + zone;
}

QString format(LatLon coordinate, int decimals)
{
	return QString::number(coordinate.lat, 'f', decimals) + QLatin1Char(',') + QString::number(coordinate.lon, 'f', decimals);
}

static bool isValid(LatLon c)
{
	return std::abs(c.lat) <= 90 && std::abs(c.lon) <= 360;
}

static std::optional<Location> parseLink(const QString &text)
{
	//https://www.google.com/maps/@39.63,-104.84,15z   https://earth.google.com/web/@39.63,-104.84,1700a,...
	static const QRegularExpression atLink(QStringLiteral("@(-?\\d+(?:\\.\\d+)?),(-?\\d+(?:\\.\\d+)?)(?:,(\\d+(?:\\.\\d+)?)z)?"));
	//https://www.openstreetmap.org/#map=15/39.63/-104.84
	static const QRegularExpression osmLink(QStringLiteral("#map=(\\d+(?:\\.\\d+)?)/(-?\\d+(?:\\.\\d+)?)/(-?\\d+(?:\\.\\d+)?)"));

	if (const auto m = atLink.match(text); m.hasMatch())
	{
		Location location{{m.captured(1).toDouble(), m.captured(2).toDouble()}, {}};
		if (!m.captured(3).isEmpty())
			location.zoom = m.captured(3).toDouble();
		return isValid(location.coordinate) ? std::optional(location) : std::nullopt;
	}
	if (const auto m = osmLink.match(text); m.hasMatch())
	{
		const Location location{{m.captured(2).toDouble(), m.captured(3).toDouble()}, m.captured(1).toDouble()};
		return isValid(location.coordinate) ? std::optional(location) : std::nullopt;
	}
	return {};
}

std::optional<Location> parseLocation(const QString &input)
{
	QString text = input.trimmed();
	if (text.contains(QLatin1String("://")))
		return parseLink(text);

	//Full-width punctuation is what Chinese input methods produce.
	text.replace(QChar(0xFF0C), QLatin1Char(','))
		.replace(QChar(0xFF1B), QLatin1Char(','))
		.replace(QChar(0x3001), QLatin1Char(','))
		.replace(QChar(0x5EA6), QChar(0xB0))
		.replace(QChar(0x5206), QLatin1Char('\''))
		.replace(QChar(0x79D2), QLatin1Char('"'))
		.replace(QChar(0x2032), QLatin1Char('\''))
		.replace(QChar(0x2019), QLatin1Char('\''))
		.replace(QChar(0x2033), QLatin1Char('"'))
		.replace(QChar(0x201D), QLatin1Char('"'));

	//One angle: optional hemisphere, degrees, optional minutes and seconds, optional hemisphere
	static const QString angle = QStringLiteral(
		"([NSEW])?\\s*([+-]?\\d+(?:\\.\\d+)?)\\s*°?\\s*(?:(\\d+(?:\\.\\d+)?)\\s*'\\s*)?(?:(\\d+(?:\\.\\d+)?)\\s*(?:\"|'')\\s*)?([NSEW])?");
	static const QRegularExpression pair(
		QStringLiteral("^%1(?:\\s*[,;/]\\s*|\\s+|(?<=[NSEW]))%1$").arg(angle), QRegularExpression::CaseInsensitiveOption);

	const auto m = pair.match(text);
	if (!m.hasMatch())
		return {};

	double values[2];
	QChar hemispheres[2];
	for (int i = 0; i < 2; i++)
	{
		const int group = 1 + i * 5;
		const QString before = m.captured(group), after = m.captured(group + 4);
		if (!before.isEmpty() && !after.isEmpty())
			return {};

		const double degrees = m.captured(group + 1).toDouble();
		const double minutes = m.captured(group + 2).toDouble();
		const double seconds = m.captured(group + 3).toDouble();
		if (minutes >= 60 || seconds >= 60)
			return {};

		const bool negative = m.captured(group + 1).startsWith(QLatin1Char('-'));
		values[i] = std::abs(degrees) + minutes / 60 + seconds / 3600;
		if (negative)
			values[i] = -values[i];

		const QString hemisphere = (before + after).toUpper();
		if (!hemisphere.isEmpty())
		{
			hemispheres[i] = hemisphere[0];
			if (negative)
				return {};
			if (hemisphere == QLatin1String("S") || hemisphere == QLatin1String("W"))
				values[i] = -values[i];
		}
	}

	const auto isLongitude = [](QChar c) { return c == QLatin1Char('E') || c == QLatin1Char('W'); };
	const auto isLatitude = [](QChar c) { return c == QLatin1Char('N') || c == QLatin1Char('S'); };
	if ((isLongitude(hemispheres[0]) && isLongitude(hemispheres[1])) || (isLatitude(hemispheres[0]) && isLatitude(hemispheres[1])))
		return {};

	//Latitude comes first unless the hemispheres say otherwise,
	//or the first number can't be a latitude (e.g. "116.39, 39.9")
	const bool swapped = isLongitude(hemispheres[0]) || isLatitude(hemispheres[1])
		|| (hemispheres[0].isNull() && hemispheres[1].isNull() && std::abs(values[0]) > 90 && std::abs(values[1]) <= 90);
	const LatLon coordinate = swapped ? LatLon{values[1], values[0]} : LatLon{values[0], values[1]};
	if (!isValid(coordinate))
		return {};
	return Location{coordinate, {}};
}

}
