#pragma once

#include <QJsonObject>
#include <QObject>
#include <QProcess>

/// Runs one backend command from start to finish and reports its events.
class CommandProcess : public QObject
{
	Q_OBJECT

public:
	enum class Status
	{
		Succeeded,
		/// There is no imagery which matches the request
		Empty,
		Failed,
		Cancelled
	};

	explicit CommandProcess(QObject *parent = nullptr);
	/// Cancels the command without waiting for it to finish
	~CommandProcess() override;

	void start(const QStringList &arguments);
	/// Lets the backend delete incomplete files before it exits. Emits finished when done.
	void cancel();
	bool isRunning() const { return m_process != nullptr; }

signals:
	void progress(const QString &stage, double value);
	void message(const QString &text);
	/// All other events, such as results
	void eventReceived(const QString &type, const QJsonObject &event);
	void finished(CommandProcess::Status status, const QString &error);

private:
	void readEvents();
	void finish(Status status, const QString &error);

	QProcess *m_process = nullptr;
	bool m_cancelled = false;
	bool m_hasResult = false;
	Status m_status = Status::Failed;
	QString m_error;
};
