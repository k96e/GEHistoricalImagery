#include "Region.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QXmlStreamWriter>
#include <cmath>

/// More vertices than this are impractical to edit by hand and make the command line too long.
static constexpr int MaxEditableVertices = 200;

Region Region::rectangle(LatLon a, LatLon b)
{
	Region region;
	region.m_kind = Kind::Rectangle;
	const double south = std::min(a.lat, b.lat), north = std::max(a.lat, b.lat);
	const double west = std::min(a.lon, b.lon), east = std::max(a.lon, b.lon);
	region.m_vertices = {{south, west}, {north, west}, {north, east}, {south, east}};
	region.normalize();
	return region;
}

Region Region::polygon(QVector<LatLon> vertices)
{
	if (vertices.size() > 1 && vertices.first() == vertices.last())
		vertices.removeLast();

	Region region;
	if (vertices.size() < 3)
		return region;
	region.m_kind = Kind::Polygon;
	region.m_vertices = std::move(vertices);
	region.normalize();
	return region;
}

Region Region::placemark(const QString &file, int index, const QString &name, const QVector<GeoPolygon> &polygons)
{
	Region region;
	if (polygons.size() == 1 && polygons[0].size() == 1 && polygons[0][0].size() <= MaxEditableVertices)
	{
		region = polygon(polygons[0][0]);
	}
	else if (!polygons.isEmpty())
	{
		region.m_kind = Kind::Placemark;
		region.m_file = file;
		region.m_placemark = index;
		region.m_polygons = polygons;
	}
	region.m_name = name;
	return region;
}

QVector<GeoPolygon> Region::polygons() const
{
	if (isEmpty())
		return {};
	return m_kind == Kind::Placemark ? m_polygons : QVector<GeoPolygon>{GeoPolygon{m_vertices}};
}

QRectF Region::bounds() const
{
	double west = INFINITY, east = -INFINITY, south = INFINITY, north = -INFINITY;
	for (const GeoPolygon &polygon : polygons())
	{
		for (const LatLon &vertex : polygon.value(0))
		{
			west = std::min(west, vertex.lon);
			east = std::max(east, vertex.lon);
			south = std::min(south, vertex.lat);
			north = std::max(north, vertex.lat);
		}
	}
	return west <= east ? QRectF(QPointF(west, south), QPointF(east, north)) : QRectF();
}

LatLon Region::center() const
{
	const QPointF c = bounds().center();
	return {c.y(), c.x()};
}

QSizeF Region::size() const
{
	const QRectF b = bounds();
	const LatLon c = center();
	return {Geo::resolution(c.lat, 0) * Geo::TileSize * b.width() / 360, Geo::distance({b.top(), c.lon}, {b.bottom(), c.lon})};
}

Region Region::withVertexMoved(int index, LatLon to) const
{
	if (index < 0 || index >= m_vertices.size())
		return *this;

	Region region = *this;
	if (m_kind == Kind::Rectangle)
	{
		region = rectangle(m_vertices[(index + 2) % 4], to);
	}
	else
	{
		region.m_vertices[index] = to;
	}
	return region;
}

Region Region::withVertexInserted(int index, LatLon vertex) const
{
	if (m_kind != Kind::Polygon)
		return *this;
	Region region = *this;
	region.m_vertices.insert(index, vertex);
	return region;
}

Region Region::withVertexRemoved(int index) const
{
	if (m_kind != Kind::Polygon || m_vertices.size() <= 3)
		return *this;
	Region region = *this;
	region.m_vertices.removeAt(index);
	return region;
}

Region Region::translated(QPointF offset) const
{
	if (!isEditable())
		return *this;
	Region region = *this;
	for (LatLon &vertex : region.m_vertices)
		vertex = Geo::toLatLon(Geo::toWorld(vertex) + offset);
	return region;
}

void Region::normalize()
{
	//The backend accepts longitudes in [-360, 360]. Keep the center in [-180, 180].
	const double offset = -360 * std::floor((center().lon + 180) / 360);
	for (LatLon &vertex : m_vertices)
	{
		vertex.lat = qBound(-Geo::MaxLatitude, vertex.lat, Geo::MaxLatitude);
		vertex.lon += offset;
	}
}

QStringList Region::toArguments() const
{
	switch (m_kind)
	{
	case Kind::Rectangle:
	{
		//The backend expects longitudes in [-180, 180] on both sides of the antimeridian for rectangles.
		const auto wrapped = [](LatLon c) {
			if (c.lon > 180)
				c.lon -= 360;
			else if (c.lon < -180)
				c.lon += 360;
			return c;
		};
		return {QStringLiteral("--lower-left"), Geo::format(wrapped(m_vertices[0]), 7), QStringLiteral("--upper-right"), Geo::format(wrapped(m_vertices[2]), 7)};
	}
	case Kind::Polygon:
	{
		QStringList vertices;
		for (const LatLon &vertex : m_vertices)
			vertices += Geo::format(vertex, 7);
		return {QStringLiteral("--region"), vertices.join(QLatin1Char('+'))};
	}
	case Kind::Placemark:
		return {QStringLiteral("--region-file"), m_file, QStringLiteral("--placemark"), QString::number(m_placemark)};
	case Kind::None:
		break;
	}
	return {};
}

void Region::addToRequest(QJsonObject &request) const
{
	if (m_kind == Kind::Placemark)
	{
		request[QStringLiteral("path")] = m_file;
		request[QStringLiteral("placemark")] = m_placemark;
		return;
	}
	QJsonArray vertices;
	for (const LatLon &vertex : m_vertices)
		vertices.append(QJsonArray{vertex.lat, vertex.lon});
	request[QStringLiteral("region")] = vertices;
}

QString Region::toKml() const
{
	QString kml;
	QXmlStreamWriter xml(&kml);
	xml.setAutoFormatting(true);
	xml.writeStartDocument();
	xml.writeDefaultNamespace(QStringLiteral("http://www.opengis.net/kml/2.2"));
	xml.writeStartElement(QStringLiteral("kml"));
	xml.writeStartElement(QStringLiteral("Placemark"));
	xml.writeTextElement(QStringLiteral("name"), m_name.isEmpty() ? QStringLiteral("GEHistoricalImagery") : m_name);

	const auto writeRing = [&xml](const QVector<LatLon> &ring, const QString &boundary) {
		xml.writeStartElement(boundary);
		xml.writeStartElement(QStringLiteral("LinearRing"));
		QStringList coordinates;
		for (const LatLon &vertex : ring)
			coordinates += QStringLiteral("%1,%2,0").arg(vertex.lon, 0, 'f', 7).arg(vertex.lat, 0, 'f', 7);
		if (!ring.isEmpty() && !(ring.first() == ring.last()))
			coordinates += coordinates.first();
		xml.writeTextElement(QStringLiteral("coordinates"), coordinates.join(QLatin1Char(' ')));
		xml.writeEndElement();
		xml.writeEndElement();
	};

	const QVector<GeoPolygon> all = polygons();
	if (all.size() > 1)
		xml.writeStartElement(QStringLiteral("MultiGeometry"));
	for (const GeoPolygon &polygon : all)
	{
		xml.writeStartElement(QStringLiteral("Polygon"));
		for (int i = 0; i < polygon.size(); i++)
			writeRing(polygon[i], i == 0 ? QStringLiteral("outerBoundaryIs") : QStringLiteral("innerBoundaryIs"));
		xml.writeEndElement();
	}
	xml.writeEndDocument();
	return kml;
}

QJsonObject Region::toJson() const
{
	QJsonObject json;
	//Placemarks depend on a file which may have changed by the time they are restored.
	if (isEditable())
	{
		addToRequest(json);
		json[QStringLiteral("rectangle")] = m_kind == Kind::Rectangle;
		json[QStringLiteral("name")] = m_name;
	}
	return json;
}

Region Region::fromJson(const QJsonObject &json)
{
	QVector<LatLon> vertices;
	for (const QJsonValue &v : json[QStringLiteral("region")].toArray())
		vertices.append({v[0].toDouble(), v[1].toDouble()});
	if (vertices.size() < 3)
		return {};

	Region region = json[QStringLiteral("rectangle")].toBool() ? rectangle(vertices[0], vertices[2]) : polygon(vertices);
	region.m_name = json[QStringLiteral("name")].toString();
	return region;
}

bool Region::operator==(const Region &other) const
{
	return m_kind == other.m_kind && m_vertices == other.m_vertices && m_file == other.m_file && m_placemark == other.m_placemark;
}

std::optional<QVector<LatLon>> parseVertexList(const QString &text)
{
	static const QRegularExpression separator(QStringLiteral("[\\n+;]+"));
	QVector<LatLon> vertices;
	for (const QString &line : text.split(separator, Qt::SkipEmptyParts))
	{
		if (line.trimmed().isEmpty())
			continue;
		const auto location = Geo::parseLocation(line);
		if (!location)
			return {};
		vertices.append(location->coordinate);
	}
	return vertices;
}
