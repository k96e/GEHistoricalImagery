#include "JobQueue.h"

#include "AppSettings.h"

#include <QJsonArray>
#include <algorithm>

/// Large exports may log a message for every tile.
static constexpr int MaxLogLines = 5000;

Job::Job(const ExportRequest &request, QObject *parent)
	: QObject(parent)
	, m_request(request)
{
}

void Job::setState(State state)
{
	m_state = state;
	emit changed();
	if (isFinished())
		emit finished();
}

int Job::remainingSeconds() const
{
	if (m_state != State::Running || m_progress <= 0.01 || m_progress >= 1 || m_stageTimer.elapsed() < 1500)
		return -1;
	return int(m_stageTimer.elapsed() / 1000.0 * (1 - m_progress) / m_progress);
}

void Job::start()
{
	m_process = new CommandProcess(this);
	connect(m_process, &CommandProcess::progress, this, [this](const QString &stage, double value) {
		if (stage != m_stage)
			m_stageTimer.start();
		m_stage = stage;
		m_progress = value;
		emit changed();
	});
	connect(m_process, &CommandProcess::message, this, [this](const QString &message) {
		if (m_log.size() < MaxLogLines)
		{
			m_log.append(message);
			emit messageLogged(message);
		}
	});
	connect(m_process, &CommandProcess::eventReceived, this, [this](const QString &type, const QJsonObject &event) {
		if (type != QLatin1String("result"))
			return;
		m_tilesTotal = event[QStringLiteral("tilesTotal")].toInt();
		m_tilesDownloaded = event[QStringLiteral("tilesDownloaded")].toInt();
		m_dates.clear();
		for (const QJsonValue &date : event[QStringLiteral("dates")].toArray())
			m_dates.append({QDate::fromString(date[QStringLiteral("date")].toString(), Qt::ISODate), date[QStringLiteral("count")].toInt()});
	});
	connect(m_process, &CommandProcess::finished, this, [this](CommandProcess::Status status, const QString &error) {
		m_process->deleteLater();
		m_process = nullptr;
		m_error = error;
		switch (status)
		{
		case CommandProcess::Status::Succeeded:
			setState(State::Succeeded);
			break;
		case CommandProcess::Status::Empty:
			setState(State::Empty);
			break;
		case CommandProcess::Status::Failed:
			setState(State::Failed);
			break;
		case CommandProcess::Status::Cancelled:
			setState(State::Cancelled);
			break;
		}
	});
	//On Windows, the job has already finished when start returns if the process can't be started.
	setState(State::Running);
	m_process->start(m_request.toArguments() + AppSettings::instance().commonArguments());
}

void Job::cancel()
{
	if (m_state == State::Queued)
		setState(State::Cancelled);
	else if (m_process)
		m_process->cancel();
}

void Job::reset()
{
	if (!isFinished())
		return;
	m_stage.clear();
	m_progress = 0;
	m_error.clear();
	m_log.clear();
	m_dates.clear();
	setState(State::Queued);
}

Job *JobQueue::add(const ExportRequest &request)
{
	Job *job = new Job(request, this);
	m_jobs.append(job);
	connect(job, &Job::finished, this, [this, job] {
		emit jobFinished(job);
		if (activeCount() == 0)
			emit idle();
		startNext();
	});
	emit jobAdded(job);
	startNext();
	return job;
}

void JobQueue::startNext()
{
	Job *next = nullptr;
	for (Job *job : std::as_const(m_jobs))
	{
		if (job->state() == Job::State::Running)
			return;
		if (!next && job->state() == Job::State::Queued)
			next = job;
	}
	if (next)
		next->start();
}

void JobQueue::retry(Job *job)
{
	job->reset();
	startNext();
}

void JobQueue::remove(Job *job)
{
	if (!m_jobs.removeOne(job))
		return;
	emit jobRemoved(job);
	//Also cancels it
	delete job;
	startNext();
}

void JobQueue::removeFinished()
{
	const QVector<Job *> jobs = m_jobs;
	for (Job *job : jobs)
	{
		if (job->isFinished())
			remove(job);
	}
}

void JobQueue::cancelAll()
{
	//Not in order, because the next job starts when the running one finishes
	const QVector<Job *> jobs = m_jobs;
	for (auto job = jobs.rbegin(); job != jobs.rend(); ++job)
		(*job)->cancel();
}

int JobQueue::activeCount() const
{
	return int(std::count_if(m_jobs.cbegin(), m_jobs.cend(), [](const Job *job) { return !job->isFinished(); }));
}
