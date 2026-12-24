#pragma once

#include "DateEntry.h"
#include "Region.h"

#include <QStringList>

/// Everything needed to export imagery to one file or folder
struct ExportRequest
{
	enum class Type
	{
		/// A single georeferenced image
		Image,
		/// A folder of tiles
		Tiles
	};

	Type type = Type::Image;
	Provider provider = Provider::TimeMachine;
	Region region;
	int zoom = 1;
	/// In order of precedence. For Wayback, these are release dates.
	QVector<QDate> dates;
	DateMatch dateMatch = DateMatch::Closest;
	/// File or folder
	QString output;
	/// Empty = don't warp
	QString targetSpatialReference;
	/// 0 = number of processors
	int concurrency = 0;

	//Image
	/// GDAL driver
	QString format = QStringLiteral("GTiff");
	/// NAME=VALUE
	QStringList creationOptions;
	double scale = 1;
	double offsetX = 0;
	double offsetY = 0;
	bool scaleFirst = false;

	//Tiles
	QString fileNameFormat;
	bool worldFiles = false;
	/// Empty = none
	QString databaseFile;

	/// Backend command line, without the options common to all commands
	QStringList toArguments() const;
};

/// Quote arguments for pasting into the platform's shell
QString toShellCommand(const QStringList &arguments);

/// Replace {date}, {provider}, {zoom}, and {name}, and make the result safe to use as a file name
QString expandFileName(const QString &pattern, const QVector<QDate> &dates, Provider provider, int zoom, const QString &regionName);
