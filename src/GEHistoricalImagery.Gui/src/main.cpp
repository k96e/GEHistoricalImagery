#include "core/AppSettings.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>

int main(int argc, char *argv[])
{
	QApplication app(argc, argv);
	QApplication::setApplicationName(QStringLiteral("GEHistoricalImageryGui"));
	QApplication::setApplicationDisplayName(QStringLiteral("GEHistoricalImagery"));
	QApplication::setApplicationVersion(QStringLiteral(GEHI_VERSION));
	QApplication::setWindowIcon(QIcon(QStringLiteral(":/app.svg")));

	const AppSettings &settings = AppSettings::instance();
	const QLocale locale = settings.language().isEmpty() ? QLocale::system() : QLocale(settings.language());
	QLocale::setDefault(locale);
	QTranslator qtTranslator, translator;
	if (qtTranslator.load(locale, QStringLiteral("qtbase"), QStringLiteral("_"), QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
		QApplication::installTranslator(&qtTranslator);
	if (translator.load(locale, QStringLiteral("gehi"), QStringLiteral("_"), QStringLiteral(":/i18n")))
		QApplication::installTranslator(&translator);

	QCommandLineParser parser;
	parser.addHelpOption();
	parser.addVersionOption();
	parser.addPositionalArgument(QStringLiteral("file"), QCoreApplication::translate("main", "KML or KMZ file with the region of interest"), QStringLiteral("[file]"));
	parser.process(app);

	Theme::apply(settings.theme());
	settings.applyProxy();

	MainWindow window;
	window.show();
	if (!parser.positionalArguments().isEmpty())
		window.openRegionFile(parser.positionalArguments().first());
	return QApplication::exec();
}
