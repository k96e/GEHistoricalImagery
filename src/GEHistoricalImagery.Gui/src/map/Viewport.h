#pragma once

#include "core/Geo.h"

#include <QSizeF>
#include <cmath>

/// The visible part of the map
struct Viewport
{
	/// World coordinates
	QPointF center{0.5, 0.5};
	double zoom = 3;
	QSizeF size;

	/// Size of the whole world in pixels
	double scale() const { return Geo::TileSize * std::exp2(zoom); }

	QPointF toScreen(QPointF world) const
	{
		return (world - center) * scale() + QPointF(size.width() / 2, size.height() / 2);
	}

	QPointF toWorld(QPointF screen) const
	{
		return (screen - QPointF(size.width() / 2, size.height() / 2)) / scale() + center;
	}

	QRectF worldRect() const { return {toWorld({0, 0}), size / scale()}; }

	/// Whole number of worlds to add to X so that a shape is displayed as close to the center as possible
	double wrapOffset(double worldX) const { return std::round(center.x() - worldX); }
};
