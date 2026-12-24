//A stand-in for the GEHistoricalImagery command line program.
//The environment variable FAKE_BACKEND_MODE changes its behavior: "empty", "fail", "slow", or "crash"

#include <QBuffer>
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThread>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

static void write(const QJsonObject &json)
{
	const QByteArray line = QJsonDocument(json).toJson(QJsonDocument::Compact) + '\n';
	fwrite(line.constData(), 1, size_t(line.size()), stdout);
	fflush(stdout);
}

/// An array with one element. QJsonArray{array} is either that or a copy of the array, depending on the compiler.
static QJsonArray arrayOf(const QJsonValue &element)
{
	QJsonArray array;
	array.append(element);
	return array;
}

static int finish(const QString &status, const QString &message = {})
{
	write({{"event", "finished"}, {"status", status}, {"message", message}});
	return 0;
}

static QJsonObject respond(const QJsonObject &request)
{
	const QString method = request["method"].toString();
	QJsonObject response{{"event", "response"}, {"id", request["id"]}};
	if (method == "hello")
	{
		response["version"] = "1.2.3";
		response["drivers"] = QJsonArray{
			QJsonObject{{"name", "GTiff"}, {"description", "GeoTIFF"}, {"extensions", QJsonArray{"tif", "tiff"}}},
			QJsonObject{{"name", "PNG"}, {"description", "Portable Network Graphics"}, {"extensions", QJsonArray{"png"}}}};
	}
	else if (method == "layers")
	{
		response["layers"] = QJsonArray{
			QJsonObject{{"id", 3}, {"date", "2023-06-01"}, {"title", "c"}},
			QJsonObject{{"id", 1}, {"date", "2021-06-01"}, {"title", "a"}},
			QJsonObject{{"id", 2}, {"date", "2022-06-01"}, {"title", "b"}}};
	}
	else if (method == "regionStats")
	{
		if (request["region"][0][0].toDouble() > 80)
		{
			response["error"] = "The region is too far north";
			return response;
		}
		QJsonArray levels;
		for (int zoom = 1; zoom <= 23; zoom++)
		{
			const qint64 tiles = zoom < 14 ? 1 : qint64(1) << (2 * (zoom - 13));
			levels.append(QJsonObject{{"zoom", zoom}, {"tiles", tiles}, {"exact", tiles < 2000}, {"width", 512}, {"height", 512}, {"metersPerPixel", 0.5}});
		}
		response["areaSquareMeters"] = 1e6;
		response["levels"] = levels;
	}
	else if (method == "placemarks")
	{
		const QJsonArray ring{10, 50, 11, 50, 11, 51, 10, 50};
		response["placemarks"] = QJsonArray{QJsonObject{{"index", 0}, {"name", "Test"}, {"areaSquareMeters", 1e9}, {"polygons", arrayOf(arrayOf(ring))}}};
	}
	else if (method == "tile")
	{
		//1x1 pixel
		response["data"] = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNkYPhfDwAChwGA60e6kgAAAABJRU5ErkJggg==";
		response["date"] = request["dates"][0];
		response["exact"] = true;
		response["level"] = request["zoom"];
	}
	else
	{
		response["error"] = "Unknown method";
	}
	return response;
}

static QString option(const QStringList &arguments, const QString &name)
{
	const qsizetype index = arguments.indexOf(name);
	return index < 0 ? QString() : arguments.value(index + 1);
}

int main(int argc, char *argv[])
{
	QCoreApplication app(argc, argv);
	const QStringList arguments = app.arguments();
	const QString command = arguments.value(1), mode = qEnvironmentVariable("FAKE_BACKEND_MODE");

	if (command == "service")
	{
		std::string line;
		while (std::getline(std::cin, line))
			write(respond(QJsonDocument::fromJson(QByteArray::fromStdString(line)).object()));
		return 0;
	}

	if (mode == "crash")
		return 42;
	if (mode == "fail")
		return finish("Failed", "Something went wrong");
	if (mode == "empty")
		return finish("Empty", "Nothing here");
	if (mode == "slow")
	{
		std::atomic<bool> cancelled = false;
		QThread *reader = QThread::create([&cancelled] {
			std::string line;
			while (std::getline(std::cin, line))
			{
				if (line == "cancel")
					cancelled = true;
			}
		});
		reader->start();
		for (int i = 0; i < 1000 && !cancelled; i++)
		{
			write({{"event", "progress"}, {"stage", "DownloadingTiles"}, {"value", i / 1000.0}});
			QThread::msleep(20);
		}
		finish("Cancelled");
		//The thread may still be waiting for input
		std::_Exit(1);
	}

	write({{"event", "progress"}, {"stage", "FindingTiles"}, {"value", 1}});
	if (command == "availability" && option(arguments, "--provider") == "Wayback")
	{
		//The results arrive from oldest to newest.
		const QJsonObject older{{"date", "2021-06-01"}, {"layerId", 1}, {"complete", true}, {"coverage", 1}, {"captures", QJsonArray{QJsonObject{{"date", "2020-05-05"}, {"coverage", 1}}}}};
		const QJsonObject newer{{"date", "2022-06-01"}, {"layerId", 2}, {"complete", false}, {"coverage", 1},
			{"captures", QJsonArray{QJsonObject{{"date", "2021-07-07"}, {"coverage", 0.6}, {"polygons", arrayOf(arrayOf(QJsonArray{10, 50, 10.5, 50, 10.5, 51, 10, 50}))}}, QJsonObject{{"date", "2020-05-05"}, {"coverage", 0.4}}}}};
		write({{"event", "availability"}, {"partial", true}, {"entries", QJsonArray{older}}});
		write({{"event", "availability"}, {"partial", false}, {"entries", QJsonArray{newer, older}}});
	}
	else if (command == "availability")
	{
		const QJsonArray rect{10, 50, 11, 51};
		write({{"event", "availability"}, {"partial", false}, {"entries", QJsonArray{
			QJsonObject{{"date", "2024-01-01"}, {"complete", false}, {"coverage", 0.5}, {"rects", arrayOf(rect)}},
			QJsonObject{{"date", "2020-01-01"}, {"complete", true}, {"coverage", 1}, {"rects", arrayOf(rect)}},
			QJsonObject{{"date", "2010-01-01"}, {"complete", true}, {"coverage", 1}, {"rects", arrayOf(rect)}}}}});
	}
	else if (command == "download")
	{
		QFile file(option(arguments, "--output"));
		if (!file.open(QIODevice::WriteOnly))
			return finish("Failed", "Error saving file");
		file.write(arguments.mid(1).join(' ').toUtf8());
		write({{"event", "log"}, {"message", "Substituting imagery"}});
		write({{"event", "result"}, {"path", file.fileName()}, {"tilesTotal", 4}, {"tilesDownloaded", 3}, {"tilesSubstituted", 1},
			{"dates", QJsonArray{QJsonObject{{"date", "2020-01-01"}, {"count", 2}}, QJsonObject{{"count", 1}}}}});
	}
	return finish("Ok");
}
