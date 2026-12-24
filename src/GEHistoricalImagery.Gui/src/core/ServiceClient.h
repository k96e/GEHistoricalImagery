#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <functional>

/// Sends requests to a backend process which keeps running in the background.
/// See docs/json.md for the protocol.
class ServiceClient : public QObject
{
	Q_OBJECT

public:
	using Callback = std::function<void(const QJsonObject &response, const QString &error)>;

	explicit ServiceClient(QObject *parent = nullptr);
	~ServiceClient() override;

	/// The callback is not called if the context is destroyed before the response arrives.
	void request(const QString &method, QJsonObject parameters, QObject *context, Callback callback);

	/// Use the current settings. Pending requests fail.
	void restart();

signals:
	/// The backend is missing or doesn't start
	void unavailable(const QString &message);

private:
	struct Pending
	{
		QPointer<QObject> context;
		Callback callback;
	};

	bool start();
	void stop();
	void readResponses();
	void failAll(const QString &error);

	QProcess *m_process = nullptr;
	QHash<int, Pending> m_pending;
	int m_nextId = 1;
};
