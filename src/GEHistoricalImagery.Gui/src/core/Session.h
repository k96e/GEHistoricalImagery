#pragma once

#include "CommandProcess.h"
#include "DateEntry.h"
#include "Region.h"
#include "ServiceClient.h"

#include <QMap>
#include <QObject>
#include <QTimer>

struct ZoomStats
{
	qint64 tiles = 0;
	bool exact = true;
	qint64 width = 0;
	qint64 height = 0;
	double metersPerPixel = 0;
};

struct RasterFormat
{
	QString name;
	QString description;
	QStringList extensions;
};

/// The state of the application: what to look at, and which imagery is available there.
/// Widgets only display it and never talk to each other.
class Session : public QObject
{
	Q_OBJECT

public:
	enum class DatesState
	{
		/// No region
		Idle,
		/// Waiting for the user to start the query
		Pending,
		Querying,
		Ready,
		/// The query found no imagery
		Empty,
		Failed
	};

	static constexpr int MaxZoom = 23;
	/// More tiles than this need to be confirmed by the user, like in the command line program
	static constexpr qint64 LargeTileCount = 100000;

	explicit Session(QObject *parent = nullptr);

	ServiceClient *service() { return &m_service; }

	Provider provider() const { return m_provider; }
	void setProvider(Provider provider);
	int minZoom() const { return m_provider == Provider::Wayback ? 10 : 1; }

	const Region &region() const { return m_region; }
	void setRegion(const Region &region);
	double regionArea() const { return m_area; }
	/// Why the region can't be used, if it can't
	QString regionError() const { return m_regionError; }

	int zoom() const { return m_zoom; }
	void setZoom(int zoom);
	std::optional<ZoomStats> stats(int zoom) const;

	DatesState datesState() const { return m_state; }
	QString datesError() const { return m_datesError; }
	const QVector<DateEntry> &dates() const { return m_dates; }
	/// Wayback only: the list was reduced to releases with different imagery
	bool isAnalyzed() const { return m_analyzed; }
	void queryDates();
	void cancelQuery();

	/// The previewed date
	int current() const { return m_current; }
	const DateEntry *currentEntry() const { return entry(m_current); }
	void setCurrent(int index);
	/// Select a neighboring date in chronological order
	void stepCurrent(int offset);

	/// The date on the right side of the comparison. -1 = basemap
	int compared() const { return m_compared; }
	const DateEntry *comparedEntry() const { return entry(m_compared); }
	void setCompared(int index);

	void setChecked(int index, bool checked);
	void uncheckAll();
	/// Dates to export, newest first: the checked ones, or the current one if none is checked
	QVector<QDate> exportDates() const;
	int checkedCount() const;

	DateMatch dateMatch() const { return m_dateMatch; }
	void setDateMatch(DateMatch match);

	const QVector<RasterFormat> &rasterFormats() const { return m_formats; }
	QString cacheDirectory() const { return m_cacheDirectory; }
	QString backendVersion() const { return m_backendVersion; }

	/// Connect to the backend, or do it again after the settings have changed
	void connectBackend();

signals:
	void providerChanged();
	void regionChanged();
	void zoomChanged();
	/// Tile counts or the region's error have changed
	void statsChanged();
	void datesChanged();
	void datesStateChanged();
	void queryProgress(const QString &stage, double value);
	void currentChanged();
	void comparedChanged();
	void checkedChanged();
	void dateMatchChanged();
	void backendReady();

private:
	const DateEntry *entry(int index) const { return index >= 0 && index < m_dates.size() ? &m_dates[index] : nullptr; }
	int indexOf(QDate date) const;
	/// The entry which replaces the date that was selected before
	int findPreferred() const;
	void invalidateDates();
	void updateStats();
	void autoQuery();
	void setState(DatesState state, const QString &error = {});
	void setDates(QVector<DateEntry> dates);
	void loadLayers();

	ServiceClient m_service;
	CommandProcess *m_query = nullptr;
	QTimer m_statsTimer;
	int m_statsRequest = 0;

	Provider m_provider = Provider::TimeMachine;
	Region m_region;
	double m_area = 0;
	QString m_regionError;
	QMap<int, ZoomStats> m_stats;
	int m_zoom = 17;
	bool m_zoomChosenByUser = false;

	DatesState m_state = DatesState::Idle;
	QString m_datesError;
	QVector<DateEntry> m_dates;
	QVector<DateEntry> m_layers;
	bool m_analyzed = false;
	int m_current = -1;
	int m_compared = -1;
	/// The date chosen by the user, which stays selected after changing the region
	QDate m_preferredDate;
	DateMatch m_dateMatch = DateMatch::Closest;

	QVector<RasterFormat> m_formats;
	QString m_cacheDirectory;
	QString m_backendVersion;
};
