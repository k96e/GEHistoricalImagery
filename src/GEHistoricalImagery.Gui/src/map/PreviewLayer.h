#pragma once

#include "TileLayer.h"
#include "core/DateEntry.h"

class ServiceClient;

/// What to preview
struct PreviewSource
{
	Provider provider = Provider::TimeMachine;
	QDate date;
	int layerId = 0;
	DateMatch dateMatch = DateMatch::Closest;
	/// The zoom level to export. Zooming in further shows the pixels of the exported image.
	int zoom = 1;

	bool operator==(const PreviewSource &other) const
	{
		return provider == other.provider && date == other.date && layerId == other.layerId && dateMatch == other.dateMatch && zoom == other.zoom;
	}
};

/// Historical imagery loaded by the backend, using the same rules as exports
class PreviewLayer : public TileLayer
{
	Q_OBJECT

public:
	PreviewLayer(const PreviewSource &source, ServiceClient *service, QObject *parent);

	const PreviewSource &source() const { return m_source; }
	QString lastError() const { return m_lastError; }
	/// The preview was drawn with a lower zoom level than the exported image, and may contain other dates.
	bool isApproximate() const { return paintedZoom() < m_source.zoom; }

protected:
	int tileZoom(double mapZoom, double devicePixelRatio) const override;
	void fetch(const TileKey &key) override;

private:
	PreviewSource m_source;
	ServiceClient *m_service;
	QString m_lastError;
};
