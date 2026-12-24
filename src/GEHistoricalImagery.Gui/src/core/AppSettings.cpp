#include "AppSettings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QNetworkProxyFactory>
#include <QStandardPaths>
#include <QUrl>

AppSettings::AppSettings()
	: m_settings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("GEHistoricalImagery"), QStringLiteral("GEHistoricalImageryGui"))
{
}

AppSettings &AppSettings::instance()
{
	static AppSettings settings;
	return settings;
}

void AppSettings::setProxy(ProxyMode mode, const QString &url)
{
	setValue(QStringLiteral("proxy/mode"), int(mode));
	setValue(QStringLiteral("proxy/url"), url);
}

QString AppSettings::backendPath() const
{
#ifdef Q_OS_WIN
	const QString name = QStringLiteral("GEHistoricalImagery.exe");
#else
	const QString name = QStringLiteral("GEHistoricalImagery");
#endif

	const auto isExecutable = [](const QString &path) {
		const QFileInfo info(path);
		return info.isFile() && info.isExecutable();
	};

	if (const QString path = backendOverride(); !path.isEmpty())
		return isExecutable(path) ? path : QString();
	if (const QString path = qEnvironmentVariable("GEHI_BACKEND"); !path.isEmpty())
		return isExecutable(path) ? path : QString();

	const QDir dir(QCoreApplication::applicationDirPath());
	const QString candidates[] = {
		//Release bundles
		dir.filePath(QStringLiteral("gdal/") + name),
		dir.filePath(QStringLiteral("../gdal/") + name),
		dir.filePath(QStringLiteral("../../gdal/") + name),
		dir.filePath(QStringLiteral("../Resources/gdal/") + name),
		dir.filePath(name),
#ifdef GEHI_SOURCE_BACKEND_DIR
		//Running from the build tree
		QStringLiteral(GEHI_SOURCE_BACKEND_DIR "/bin/Release/") + name,
		QStringLiteral(GEHI_SOURCE_BACKEND_DIR "/bin/Debug/") + name,
#endif
	};
	for (const QString &path : candidates)
	{
		if (isExecutable(path))
			return QDir::cleanPath(path);
	}
	return QStandardPaths::findExecutable(name);
}

QString AppSettings::cacheDirectory() const
{
	if (const QString path = value(QStringLiteral("cache/directory")).toString(); !path.isEmpty())
		return path;
	if (const QString path = qEnvironmentVariable("GEHistoricalImagery_Cache"); !path.isEmpty())
		return path;
	return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/imagery");
}

QStringList AppSettings::commonArguments() const
{
	return cacheEnabled() ? QStringList() : QStringList{QStringLiteral("--no-cache")};
}

QProcessEnvironment AppSettings::backendEnvironment() const
{
	QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
	environment.insert(QStringLiteral("GEHistoricalImagery_Cache"), cacheDirectory());

	//.NET's HttpClient and GDAL's curl both read these variables.
	const QString proxyVariables[] = {
		QStringLiteral("http_proxy"), QStringLiteral("https_proxy"), QStringLiteral("all_proxy"),
		QStringLiteral("HTTP_PROXY"), QStringLiteral("HTTPS_PROXY"), QStringLiteral("ALL_PROXY")};
	if (proxyMode() != ProxyMode::System)
	{
		for (const QString &variable : proxyVariables)
			environment.remove(variable);
	}
	if (proxyMode() == ProxyMode::Manual)
	{
		for (const QString &variable : proxyVariables)
			environment.insert(variable, proxyUrl());
	}
	else if (proxyMode() == ProxyMode::None)
	{
		//Also overrides the operating system's proxy settings
		environment.insert(QStringLiteral("NO_PROXY"), QStringLiteral("*"));
		environment.insert(QStringLiteral("no_proxy"), QStringLiteral("*"));
	}
	return environment;
}

void AppSettings::applyProxy() const
{
	switch (proxyMode())
	{
	case ProxyMode::System:
		QNetworkProxyFactory::setUseSystemConfiguration(true);
		break;
	case ProxyMode::None:
		QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
		break;
	case ProxyMode::Manual:
	{
		const QUrl url(proxyUrl());
		const bool socks = url.scheme().startsWith(QLatin1String("socks"));
		QNetworkProxy proxy(socks ? QNetworkProxy::Socks5Proxy : QNetworkProxy::HttpProxy, url.host(), quint16(url.port(socks ? 1080 : 8080)), url.userName(), url.password());
		QNetworkProxy::setApplicationProxy(proxy);
		break;
	}
	}
}
