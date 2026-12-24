#pragma once

#include "core/AppSettings.h"

#include <QStandardPaths>
#include <QTemporaryDir>

/// Isolates tests from the user's settings, the real backend, and the network
struct TestEnvironment
{
	TestEnvironment()
	{
		QStandardPaths::setTestModeEnabled(true);
		QSettings::setDefaultFormat(QSettings::IniFormat);
		QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, directory.path());
		qputenv("GEHI_BACKEND", FAKE_BACKEND);
		qunsetenv("FAKE_BACKEND_MODE");
		AppSettings &settings = AppSettings::instance();
		settings.setCustomBasemapUrl(QStringLiteral("file:///nonexistent/{z}/{x}/{y}"));
		settings.setValue(QStringLiteral("map/basemap"), QStringLiteral("custom"));
		settings.setValue(QStringLiteral("export/folder"), directory.filePath(QStringLiteral("exports")));
	}

	static void setMode(const char *mode) { qputenv("FAKE_BACKEND_MODE", mode); }

	QTemporaryDir directory;
};
