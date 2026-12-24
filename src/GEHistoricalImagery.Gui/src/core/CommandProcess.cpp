#include "CommandProcess.h"

#include "AppSettings.h"

#include <QJsonDocument>
#include <QTimer>

/// Tiles which are already downloading must complete first, but don't let a stalled connection block forever.
static constexpr int CancelTimeoutMs = 8000;

static void requestCancel(QProcess *process)
{
	process->write("cancel\n");
	QTimer::singleShot(CancelTimeoutMs, process, &QProcess::kill);
}

CommandProcess::CommandProcess(QObject *parent)
	: QObject(parent)
{
}

CommandProcess::~CommandProcess()
{
	if (!m_process)
		return;
	//Let it outlive this object until it has cleaned up.
	m_process->disconnect(this);
	m_process->setParent(nullptr);
	connect(m_process, &QProcess::finished, m_process, &QObject::deleteLater);
	requestCancel(m_process);
}

void CommandProcess::start(const QStringList &arguments)
{
	Q_ASSERT(!m_process);
	const AppSettings &settings = AppSettings::instance();
	const QString path = settings.backendPath();
	m_cancelled = false;
	m_hasResult = false;
	m_error.clear();

	m_process = new QProcess(this);
	if (path.isEmpty())
	{
		QTimer::singleShot(0, this, [this] { finish(Status::Failed, tr("The GEHistoricalImagery command line program was not found.")); });
		return;
	}

	m_process->setProcessEnvironment(settings.backendEnvironment());
	m_process->setStandardErrorFile(QProcess::nullDevice());
	connect(m_process, &QProcess::readyReadStandardOutput, this, &CommandProcess::readEvents);
	connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
		if (error == QProcess::FailedToStart)
			finish(Status::Failed, m_process->errorString());
	});
	connect(m_process, &QProcess::finished, this, [this] {
		readEvents();
		if (m_hasResult)
			finish(m_status, m_error);
		else if (m_cancelled)
			finish(Status::Cancelled, {});
		else
			finish(Status::Failed, tr("The backend has stopped unexpectedly."));
	});
	m_process->start(path, arguments + QStringList{QStringLiteral("--json")});
}

void CommandProcess::cancel()
{
	if (!m_process || m_cancelled)
		return;
	m_cancelled = true;
	requestCancel(m_process);
}

void CommandProcess::finish(Status status, const QString &error)
{
	if (!m_process)
		return;
	m_process->disconnect(this);
	m_process->deleteLater();
	m_process = nullptr;
	emit finished(status, error);
}

void CommandProcess::readEvents()
{
	while (m_process && m_process->canReadLine())
	{
		const QJsonObject json = QJsonDocument::fromJson(m_process->readLine()).object();
		const QString type = json[QStringLiteral("event")].toString();
		if (type == QLatin1String("progress"))
		{
			emit progress(json[QStringLiteral("stage")].toString(), json[QStringLiteral("value")].toDouble());
		}
		else if (type == QLatin1String("log"))
		{
			emit message(json[QStringLiteral("message")].toString());
		}
		else if (type == QLatin1String("finished"))
		{
			const QString status = json[QStringLiteral("status")].toString();
			m_hasResult = true;
			m_status = status == QLatin1String("Ok") ? Status::Succeeded
				: status == QLatin1String("Empty") ? Status::Empty
				: status == QLatin1String("Cancelled") ? Status::Cancelled
				: Status::Failed;
			m_error = json[QStringLiteral("message")].toString();
		}
		else if (!type.isEmpty())
		{
			emit eventReceived(type, json);
		}
	}
}
