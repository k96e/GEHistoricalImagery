#pragma once

#include "CommandProcess.h"
#include "ExportRequest.h"

#include <QElapsedTimer>
#include <QObject>
#include <QVector>

/// One export
class Job : public QObject
{
	Q_OBJECT

public:
	enum class State
	{
		Queued,
		Running,
		Succeeded,
		Empty,
		Failed,
		Cancelled
	};

	struct DateCount
	{
		/// Invalid = unknown
		QDate date;
		int tiles = 0;
	};

	Job(const ExportRequest &request, QObject *parent);

	const ExportRequest &request() const { return m_request; }
	State state() const { return m_state; }
	bool isFinished() const { return m_state > State::Running; }
	/// Progress of the current stage
	double progress() const { return m_progress; }
	QString stage() const { return m_stage; }
	/// Remaining time of the current stage in seconds. -1 = unknown
	int remainingSeconds() const;
	QString error() const { return m_error; }
	QStringList log() const { return m_log; }

	int tilesTotal() const { return m_tilesTotal; }
	int tilesDownloaded() const { return m_tilesDownloaded; }
	int tilesSubstituted() const { return m_tilesSubstituted; }
	/// Imagery dates of the exported tiles, most frequent first
	const QVector<DateCount> &dates() const { return m_dates; }

	void start();
	void cancel();
	/// Return to the queue
	void reset();

signals:
	void changed();
	void messageLogged(const QString &message);
	void finished();

private:
	void setState(State state);

	ExportRequest m_request;
	CommandProcess *m_process = nullptr;
	State m_state = State::Queued;
	QString m_stage;
	double m_progress = 0;
	QElapsedTimer m_stageTimer;
	QString m_error;
	QStringList m_log;
	int m_tilesTotal = 0;
	int m_tilesDownloaded = 0;
	int m_tilesSubstituted = 0;
	QVector<DateCount> m_dates;
};

/// Runs exports one after another. Each of them already downloads tiles in parallel.
class JobQueue : public QObject
{
	Q_OBJECT

public:
	using QObject::QObject;

	Job *add(const ExportRequest &request);
	void retry(Job *job);
	/// Cancels the job first if it's running
	void remove(Job *job);
	void removeFinished();
	void cancelAll();

	const QVector<Job *> &jobs() const { return m_jobs; }
	/// Number of jobs which are not finished
	int activeCount() const;

signals:
	void jobAdded(Job *job);
	void jobRemoved(Job *job);
	void jobFinished(Job *job);
	/// The last job has finished
	void idle();

private:
	void startNext();

	QVector<Job *> m_jobs;
};
