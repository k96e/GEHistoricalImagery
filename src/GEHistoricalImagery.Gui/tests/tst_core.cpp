#include "core/DateEntry.h"
#include "core/ExportRequest.h"
#include "core/Geo.h"
#include "core/Region.h"
#include "map/Viewport.h"

#include <QTest>

class CoreTest : public QObject
{
	Q_OBJECT

private slots:
	void parseLocation_data()
	{
		QTest::addColumn<QString>("text");
		QTest::addColumn<double>("latitude");
		QTest::addColumn<double>("longitude");

		QTest::newRow("decimal") << "39.6313, -104.8404" << 39.6313 << -104.8404;
		QTest::newRow("space") << " 39.6313  -104.8404 " << 39.6313 << -104.8404;
		QTest::newRow("full-width comma") << QString::fromUtf8("39.9042，116.4074") << 39.9042 << 116.4074;
		QTest::newRow("longitude first") << "116.4074, 39.9042" << 39.9042 << 116.4074;
		QTest::newRow("hemispheres") << "39.5S 104.25W" << -39.5 << -104.25;
		QTest::newRow("hemispheres first") << "N39.5, W104.25" << 39.5 << -104.25;
		QTest::newRow("hemispheres swapped") << "104.25E, 39.5N" << 39.5 << 104.25;
		QTest::newRow("dms") << QString::fromUtf8("39°37'30\"N 104°30'0\"W") << 39.625 << -104.5;
		QTest::newRow("dms with primes") << QString::fromUtf8("39°37′30″N, 104°30′W") << 39.625 << -104.5;
		QTest::newRow("dms in Chinese") << QString::fromUtf8("39度37分30秒N 104度30分E") << 39.625 << 104.5;
		QTest::newRow("negative dms") << QString::fromUtf8("-0°30'0\", 10°0'0\"") << -0.5 << 10.0;
		QTest::newRow("google maps") << "https://www.google.com/maps/@39.63,-104.84,15z" << 39.63 << -104.84;
		QTest::newRow("openstreetmap") << "https://www.openstreetmap.org/#map=15/39.63/-104.84" << 39.63 << -104.84;
		QTest::newRow("across the antimeridian") << "-16.8, 180.03" << -16.8 << 180.03;
	}

	void parseLocation()
	{
		QFETCH(QString, text);
		const auto location = Geo::parseLocation(text);
		QVERIFY(location);
		QTEST(location->coordinate.lat, "latitude");
		QTEST(location->coordinate.lon, "longitude");
	}

	void parseLocationZoom()
	{
		QCOMPARE(Geo::parseLocation("https://www.google.com/maps/@39.63,-104.84,15.5z")->zoom.value(), 15.5);
		QVERIFY(!Geo::parseLocation("39.63, -104.84")->zoom);
	}

	void rejectInvalidLocations()
	{
		for (const char *text : {"", "Denver", "39.6", "1, 2, 3", "95, 95", "39.6N 10N", "39N-10, 5", "39°75'N 10°E", "https://example.com/39,104", "12 Main Street"})
			QVERIFY2(!Geo::parseLocation(QString::fromUtf8(text)), text);
	}

	void projection()
	{
		for (const LatLon c : {LatLon{0, 0}, LatLon{39.6, -104.8}, LatLon{-80, 179}, LatLon{10, 185}})
		{
			const LatLon roundTrip = Geo::toLatLon(Geo::toWorld(c));
			QVERIFY(qAbs(roundTrip.lat - c.lat) < 1e-9);
			QVERIFY(qAbs(roundTrip.lon - c.lon) < 1e-9);
		}
		QCOMPARE(Geo::toWorld({0, 0}), QPointF(0.5, 0.5));
	}

	void viewport()
	{
		Viewport viewport;
		viewport.size = {800, 600};
		viewport.zoom = 12.3;
		viewport.center = Geo::toWorld({39.6, -104.8});
		QCOMPARE(viewport.toScreen(viewport.center), QPointF(400, 300));
		const QPointF world = viewport.toWorld({10, 20});
		QVERIFY(QLineF(viewport.toScreen(world), QPointF(10, 20)).length() < 1e-6);
	}

	void utm()
	{
		QCOMPARE(Geo::utmEpsg({39.6, -104.8}), 32613);
		QCOMPARE(Geo::utmEpsg({-33.9, 151.2}), 32756);
		QCOMPARE(Geo::utmEpsg({0, 180}), 32601);
		QCOMPARE(Geo::utmEpsg({0, 185}), 32601);
	}

	void rectangle()
	{
		const Region region = Region::rectangle({40, -104}, {39, -105});
		QCOMPARE(region.toArguments(), QStringList({"--lower-left", "39.0000000,-105.0000000", "--upper-right", "40.0000000,-104.0000000"}));
		QCOMPARE(region.vertices().size(), 4);
		QVERIFY(qAbs(region.size().height() - 111195) < 10);

		//The opposite corner stays in place
		const Region moved = region.withVertexMoved(2, {41, -103});
		QCOMPARE(moved.bounds(), QRectF(QPointF(-105, 39), QPointF(-103, 41)));
		QCOMPARE(moved.kind(), Region::Kind::Rectangle);
	}

	void rectangleAcrossAntimeridian()
	{
		//Drawn to the east from 179° to 181°
		QCOMPARE(Region::rectangle({-17, 179}, {-16, 181}).toArguments(), QStringList({"--lower-left", "-17.0000000,179.0000000", "--upper-right", "-16.0000000,-179.0000000"}));
		//The map was scrolled around the world
		QCOMPARE(Region::rectangle({39, 255}, {40, 256}).toArguments(), QStringList({"--lower-left", "39.0000000,-105.0000000", "--upper-right", "40.0000000,-104.0000000"}));
	}

	void polygon()
	{
		QVERIFY(Region::polygon({{0, 0}, {1, 1}}).isEmpty());
		//The closing vertex is redundant
		Region region = Region::polygon({{0, 0}, {0, 1}, {1, 1}, {0, 0}});
		QCOMPARE(region.vertices().size(), 3);
		QCOMPARE(region.toArguments(), QStringList({"--region", "0.0000000,0.0000000+0.0000000,1.0000000+1.0000000,1.0000000"}));
		region = region.withVertexInserted(1, {0, 0.5});
		QCOMPARE(region.vertices().size(), 4);
		region = region.withVertexRemoved(1);
		QCOMPARE(region.vertices().size(), 3);
		QCOMPARE(region.withVertexRemoved(0).vertices().size(), 3);
	}

	void placemark()
	{
		const GeoPolygon simple{{{0, 0}, {0, 1}, {1, 1}}};
		QCOMPARE(Region::placemark("a.kml", 2, "A", {simple}).kind(), Region::Kind::Polygon);

		//Holes and multiple polygons can't be passed as a list of vertices
		const Region complex = Region::placemark("a.kml", 2, "A", {simple, simple});
		QCOMPARE(complex.kind(), Region::Kind::Placemark);
		QVERIFY(!complex.isEditable());
		QCOMPARE(complex.toArguments(), QStringList({"--region-file", "a.kml", "--placemark", "2"}));
	}

	void regionJson()
	{
		for (const Region &region : {Region::rectangle({39, -105}, {40, -104}), Region::polygon({{0, 0}, {0, 1}, {1, 1}}), Region()})
			QCOMPARE(Region::fromJson(region.toJson()), region);
	}

	void regionKml()
	{
		const QString kml = Region::polygon({{0, 0}, {0, 1}, {1, 2}}).toKml();
		QVERIFY(kml.contains("<coordinates>0.0000000,0.0000000,0 1.0000000,0.0000000,0 2.0000000,1.0000000,0 0.0000000,0.0000000,0</coordinates>"));
	}

	void vertexList()
	{
		QCOMPARE(parseVertexList("1,2\n\n3,4\n5,6")->size(), 3);
		QCOMPARE(parseVertexList("1,2+3,4+5,6")->size(), 3);
		QVERIFY(!parseVertexList("1,2\nfoo"));
	}

	void imageArguments()
	{
		ExportRequest request;
		request.region = Region::polygon({{0, 0}, {0, 1}, {1, 1}});
		request.zoom = 18;
		request.dates = {QDate(2020, 1, 2), QDate(2019, 3, 4)};
		request.output = "/tmp/a.tif";
		const QStringList region = request.region.toArguments();
		QCOMPARE(request.toArguments(), QStringList({"download", "--provider", "TM"}) + region + QStringList({"--zoom", "18", "--date", "2020/01/02,2019/03/04", "--output", "/tmp/a.tif"}));

		request.dateMatch = DateMatch::ClosestBefore;
		request.format = "PNG";
		request.creationOptions = QStringList{"A=1", "B=2"};
		request.targetSpatialReference = "EPSG:32613";
		request.scale = 0.5;
		request.offsetX = -10.25;
		request.scaleFirst = true;
		request.concurrency = 3;
		QCOMPARE(request.toArguments(), QStringList({"download", "--provider", "TM"}) + region
			+ QStringList({"--zoom", "18", "--date", "2020/01/02,2019/03/04", "--date-match", "ClosestBefore", "--output", "/tmp/a.tif", "--target-sr", "EPSG:32613", "--parallel", "3",
				"--of", "PNG", "--co", "A=1", "--co", "B=2", "--scale", "0.5", "--offset-x", "-10.25", "--scale-first"}));
	}

	void tileArguments()
	{
		ExportRequest request;
		request.type = ExportRequest::Type::Tiles;
		request.provider = Provider::Wayback;
		request.region = Region::rectangle({0, 0}, {1, 1});
		request.zoom = 12;
		request.dates = {QDate(2020, 1, 2)};
		request.output = "/tmp/a";
		request.fileNameFormat = "{c}-{r}.jpg";
		request.worldFiles = true;
		request.databaseFile = "/tmp/a.db";
		QCOMPARE(request.toArguments(), QStringList({"dump", "--provider", "Wayback"}) + request.region.toArguments()
			+ QStringList({"--zoom", "12", "--date", "2020/01/02", "--layer-date", "--date-match", "Exact", "--output", "/tmp/a", "--format", "{c}-{r}.jpg", "--world", "--dump-db", "/tmp/a.db"}));
	}

	void shellCommand()
	{
#ifdef Q_OS_WIN
		QCOMPARE(toShellCommand({"a", "b c", "1,2+3,4"}), QString("a \"b c\" 1,2+3,4"));
#else
		QCOMPARE(toShellCommand({"a", "b c", "it's", "1,2+3,4", "{c}"}), QString("a 'b c' 'it'\\''s' 1,2+3,4 '{c}'"));
#endif
	}

	void fileNames()
	{
		const QVector<QDate> date{QDate(2020, 1, 2)};
		QCOMPARE(expandFileName("{provider}_{date}_z{zoom}", date, Provider::TimeMachine, 17, {}), QString("GE_2020-01-02_z17"));
		QCOMPARE(expandFileName("{name}_{date}", date, Provider::Wayback, 17, "a/b:c"), QString("a_b_c_2020-01-02"));
		QCOMPARE(expandFileName("{name}_{date}", date, Provider::Wayback, 17, {}), QString("2020-01-02"));
		QCOMPARE(expandFileName("../{date}", date, Provider::Wayback, 17, {}), QString("2020-01-02"));
		QCOMPARE(expandFileName({}, date, Provider::Wayback, 17, {}), QString("2020-01-02"));
		QCOMPARE(expandFileName("{date}", {QDate(2020, 1, 2), QDate(2019, 1, 1)}, Provider::TimeMachine, 17, {}), QString("2020-01-02_+1"));
	}
};

QTEST_GUILESS_MAIN(CoreTest)
#include "tst_core.moc"
