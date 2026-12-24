#include "ServiceClient.h"

#include "AppSettings.h"

#include <QJsonDocument>
#include <QTimer>

ServiceClient::ServiceClient(QObject *parent)
	: QObject(parent)
{
}

ServiceClient::~ServiceClient()
{
	m_pending.clear();
	stop();
}

bool ServiceClient::start()
{
	if (m_process)
		return true;

	const AppSettings &settings = AppSettings::instance();
	const QString path = settings.backendPath();
	if (path.isEmpty())
	{
		emit unavailable(tr("The GEHistoricalImagery command line program was not found."));
		return false;
	}

	m_process = new QProcess(this);
	m_process->setProcessEnvironment(settings.backendEnvironment());
	m_process->setStandardErrorFile(QProcess::nullDevice());
	connect(m_process, &QProcess::readyReadStandardOutput, this, &ServiceClient::readResponses);
	connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
		if (error == QProcess::FailedToStart)
		{
			const QString message = tr("%1 can't be started: %2").arg(m_process->program(), m_process->errorString());
			m_process->deleteLater();
			m_process = nullptr;
			failAll(message);
			emit unavailable(message);
		}
	});
	connect(m_process, &QProcess::finished, this, [this] {
		//It will be started again by the next request.
		m_process->deleteLater();
		m_process = nullptr;
		failAll(tr("The backend has stopped unexpectedly."));
	});
	m_process->start(path, QStringList{QStringLiteral("service"), QStringLiteral("--json")} + settings.commonArguments());
	//On Windows, a failure to start has already been handled at this point.
	return m_process != nullptr;
}

void ServiceClient::stop()
{
	if (!m_process)
		return;
	m_process->disconnect(this);
	m_process->closeWriteChannel();
	if (!m_process->waitForFinished(500))
	{
		m_process->kill();
		m_process->waitForFinished(500);
	}
	m_process->deleteLater();
	m_process = nullptr;
}

void ServiceClient::restart()
{
	stop();
	failAll(tr("Cancelled"));
}

void ServiceClient::failAll(const QString &error)
{
	const QHash<int, Pending> pending = std::exchange(m_pending, {});
	for (const Pending &request : pending)
	{
		if (request.context)
			request.callback({}, error);
	}
}

void ServiceClient::request(const QString &method, QJsonObject parameters, QObject *context, Callback callback)
{
	if (!start())
	{
		//Always asynchronous, so that callers don't have to handle reentrancy
		QTimer::singleShot(0, context, [callback = std::move(callback)] { callback({}, tr("The backend is not available.")); });
		return;
	}

	const int id = m_nextId++;
	parameters[QStringLiteral("id")] = id;
	parameters[QStringLiteral("method")] = method;
	m_pending.insert(id, {context, std::move(callback)});
	m_process->write(QJsonDocument(parameters).toJson(QJsonDocument::Compact) + '\n');
}

void ServiceClient::readResponses()
{
	const QPointer<QProcess> process = m_process;
	while (process && process == m_process && process->canReadLine())
	{
		const QJsonObject response = QJsonDocument::fromJson(process->readLine()).object();
		if (response[QStringLiteral("event")] != QLatin1String("response"))
			continue;

		const auto pending = m_pending.constFind(response[QStringLiteral("id")].toInt());
		if (pending == m_pending.constEnd())
			continue;

		const Pending request = *pending;
		m_pending.erase(pending);
		if (request.context)
			request.callback(response, response[QStringLiteral("error")].toString());
	}
}
