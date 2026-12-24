#pragma once

#include <QObject>
#include <QProcessEnvironment>
#include <QSettings>

/// User preferences, saved between sessions
class AppSettings : public QObject
{
	Q_OBJECT

public:
	enum class Theme { System, Light, Dark };
	enum class ProxyMode { System, None, Manual };

	static AppSettings &instance();

	/// Generic access for the state of individual widgets
	QVariant value(const QString &key, const QVariant &defaultValue = {}) const { return m_settings.value(key, defaultValue); }
	void setValue(const QString &key, const QVariant &value) { m_settings.setValue(key, value); }

	/// Empty = system language
	QString language() const { return value(QStringLiteral("language")).toString(); }
	void setLanguage(const QString &language) { setValue(QStringLiteral("language"), language); }

	Theme theme() const { return Theme(value(QStringLiteral("theme"), 0).toInt()); }
	void setTheme(Theme theme) { setValue(QStringLiteral("theme"), int(theme)); }

	ProxyMode proxyMode() const { return ProxyMode(value(QStringLiteral("proxy/mode"), 0).toInt()); }
	QString proxyUrl() const { return value(QStringLiteral("proxy/url")).toString(); }
	void setProxy(ProxyMode mode, const QString &url);

	/// Path of the backend chosen by the user. Empty = find it automatically
	QString backendOverride() const { return value(QStringLiteral("backend")).toString(); }
	void setBackendOverride(const QString &path) { setValue(QStringLiteral("backend"), path); }
	/// Empty if the backend was not found
	QString backendPath() const;

	bool cacheEnabled() const { return value(QStringLiteral("cache/enabled"), true).toBool(); }
	void setCacheEnabled(bool enabled) { setValue(QStringLiteral("cache/enabled"), enabled); }
	QString cacheDirectory() const;
	void setCacheDirectory(const QString &path) { setValue(QStringLiteral("cache/directory"), path); }

	/// 0 = number of processors
	int concurrency() const { return value(QStringLiteral("concurrency"), 0).toInt(); }
	void setConcurrency(int concurrency) { setValue(QStringLiteral("concurrency"), concurrency); }

	QString customBasemapUrl() const { return value(QStringLiteral("map/customUrl")).toString(); }
	void setCustomBasemapUrl(const QString &url) { setValue(QStringLiteral("map/customUrl"), url); }

	/// Backend options which apply to all commands
	QStringList commonArguments() const;
	QProcessEnvironment backendEnvironment() const;
	/// Make this process' network requests use the proxy
	void applyProxy() const;

	/// Tell the rest of the application that something was changed in the settings dialog
	void notifyChanged() { emit changed(); }

signals:
	void changed();

private:
	AppSettings();
	QSettings m_settings;
};
