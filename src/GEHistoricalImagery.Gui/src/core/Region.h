#pragma once

#include "Geo.h"

#include <QJsonObject>
#include <QStringList>

/// The area of interest
class Region
{
public:
	enum class Kind
	{
		None,
		Rectangle,
		Polygon,
		/// A placemark which is too complex to be edited. The backend reads it from the file.
		Placemark
	};

	Region() = default;
	static Region rectangle(LatLon corner, LatLon oppositeCorner);
	static Region polygon(QVector<LatLon> vertices);
	/// Becomes an editable polygon if it's simple enough
	static Region placemark(const QString &file, int index, const QString &name, const QVector<GeoPolygon> &polygons);

	Kind kind() const { return m_kind; }
	bool isEmpty() const { return m_kind == Kind::None; }
	bool isEditable() const { return m_kind == Kind::Rectangle || m_kind == Kind::Polygon; }

	/// For rectangles: southwest, northwest, northeast, southeast
	const QVector<LatLon> &vertices() const { return m_vertices; }
	QVector<GeoPolygon> polygons() const;
	QString name() const { return m_name; }

	/// Bounds in degrees: x = longitude, y = latitude
	QRectF bounds() const;
	LatLon center() const;

	/// Width and height in meters, measured through the center
	QSizeF size() const;

	/// Move a vertex. The opposite corner of a rectangle stays in place.
	Region withVertexMoved(int index, LatLon to) const;
	Region withVertexInserted(int index, LatLon vertex) const;
	Region withVertexRemoved(int index) const;
	/// Move the whole region by an offset in world coordinates, so that its shape on the map stays the same
	Region translated(QPointF worldOffset) const;

	/// Backend command line options
	QStringList toArguments() const;
	/// Adds the region to a backend service request
	void addToRequest(QJsonObject &request) const;

	QString toKml() const;
	QJsonObject toJson() const;
	static Region fromJson(const QJsonObject &json);

	bool operator==(const Region &other) const;
	bool operator!=(const Region &other) const { return !(*this == other); }

private:
	void normalize();

	Kind m_kind = Kind::None;
	QVector<LatLon> m_vertices;
	QString m_name;
	QString m_file;
	int m_placemark = 0;
	QVector<GeoPolygon> m_polygons;
};

/// Parse one coordinate per line, or a list delimited with '+' or ';'
std::optional<QVector<LatLon>> parseVertexList(const QString &text);
