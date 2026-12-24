#include "ExportRequest.h"

#include <QRegularExpression>

QStringList ExportRequest::toArguments() const
{
	QStringList arguments{type == Type::Image ? QStringLiteral("download") : QStringLiteral("dump")};
	arguments << QStringLiteral("--provider") << providerId(provider);
	arguments << region.toArguments();
	arguments << QStringLiteral("--zoom") << QString::number(zoom);

	QStringList dateList;
	for (const QDate &date : dates)
		dateList += date.toString(QStringLiteral("yyyy'/'MM'/'dd"));
	arguments << QStringLiteral("--date") << dateList.join(QLatin1Char(','));

	if (provider == Provider::Wayback)
	{
		//Release dates come from the list of layers, so there is always an exact match.
		arguments << QStringLiteral("--layer-date") << QStringLiteral("--date-match") << dateMatchId(DateMatch::Exact);
	}
	else if (dateMatch != DateMatch::Closest)
	{
		arguments << QStringLiteral("--date-match") << dateMatchId(dateMatch);
	}

	arguments << QStringLiteral("--output") << output;
	if (!targetSpatialReference.isEmpty())
		arguments << QStringLiteral("--target-sr") << targetSpatialReference;
	if (concurrency > 0)
		arguments << QStringLiteral("--parallel") << QString::number(concurrency);

	if (type == Type::Image)
	{
		if (format != QLatin1String("GTiff"))
			arguments << QStringLiteral("--of") << format;
		for (const QString &option : creationOptions)
			arguments << QStringLiteral("--co") << option;
		if (scale != 1)
			arguments << QStringLiteral("--scale") << QString::number(scale, 'g', 15);
		if (offsetX != 0)
			arguments << QStringLiteral("--offset-x") << QString::number(offsetX, 'g', 15);
		if (offsetY != 0)
			arguments << QStringLiteral("--offset-y") << QString::number(offsetY, 'g', 15);
		if (scaleFirst)
			arguments << QStringLiteral("--scale-first");
	}
	else
	{
		if (!fileNameFormat.isEmpty())
			arguments << QStringLiteral("--format") << fileNameFormat;
		if (worldFiles)
			arguments << QStringLiteral("--world");
		if (!databaseFile.isEmpty())
			arguments << QStringLiteral("--dump-db") << databaseFile;
	}
	return arguments;
}

QString toShellCommand(const QStringList &arguments)
{
	static const QRegularExpression safe(QStringLiteral("^[\\w@%+=:,./\\\\-]+$"));
	QStringList quoted;
	for (const QString &argument : arguments)
	{
		if (safe.match(argument).hasMatch())
		{
			quoted += argument;
			continue;
		}
#ifdef Q_OS_WIN
		quoted += QLatin1Char('"') + QString(argument).replace(QLatin1Char('"'), QLatin1String("\\\"")) + QLatin1Char('"');
#else
		quoted += QLatin1Char('\'') + QString(argument).replace(QLatin1Char('\''), QLatin1String("'\\''")) + QLatin1Char('\'');
#endif
	}
	return quoted.join(QLatin1Char(' '));
}

QString expandFileName(const QString &pattern, const QVector<QDate> &dates, Provider provider, int zoom, const QString &regionName)
{
	QString date = dates.isEmpty() ? QString() : isoDate(dates.first());
	if (dates.size() > 1)
		date += QStringLiteral("_+%1").arg(dates.size() - 1);

	QString name = pattern;
	name.replace(QLatin1String("{date}"), date)
		.replace(QLatin1String("{provider}"), provider == Provider::Wayback ? QStringLiteral("Wayback") : QStringLiteral("GE"))
		.replace(QLatin1String("{zoom}"), QString::number(zoom))
		.replace(QLatin1String("{name}"), regionName);

	static const QRegularExpression invalid(QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1f]+"));
	name.replace(invalid, QStringLiteral("_"));
	//Remove what's left around empty placeholders
	static const QRegularExpression edges(QStringLiteral("^[\\s_.-]+|[\\s_.-]+$"));
	name.remove(edges);
	return name.isEmpty() ? date : name;
}
