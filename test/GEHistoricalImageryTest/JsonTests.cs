using GEHistoricalImagery;
using GEHistoricalImagery.Cli;
using GEHistoricalImagery.Cli.Availability;
using GEHistoricalImagery.Json;
using LibEsri;
using LibGoogleEarth;
using LibMapCommon;
using LibMapCommon.Geometry;
using System.Text.Json;
using System.Xml.Linq;

namespace GEHistoricalImageryTest;

[TestClass]
public class JsonTests
{
	private static TileStats CreateStats(int columns, int rows, int minColumn = 100, int minRow = 200)
		=> new(10, columns, rows, minRow, minRow + rows - 1, minColumn, minColumn + columns - 1, columns * rows);

	[TestMethod]
	//One rectangle
	[DataRow("111", "111", "111", 1)]
	//The second row is split
	[DataRow("111", "101", "111", 4)]
	//Staircase
	[DataRow("100", "110", "111", 3)]
	[DataRow("000", "000", "000", 0)]
	//Not adjacent
	[DataRow("111", "000", "111", 2)]
	public void MergeTiles(string row0, string row1, string row2, int expectedRects)
	{
		string[] rows = [row0, row1, row2];
		BoolMap map = new(3, 3);
		for (int r = 0; r < 3; r++)
			for (int c = 0; c < 3; c++)
				map[r, c] = rows[r][c] == '1';

		var stats = CreateStats(3, 3);
		var (rects, count) = AvailabilityCommand.MergeTiles(map, stats);

		Assert.HasCount(expectedRects, rects);
		Assert.AreEqual(rows.Sum(r => r.Count(c => c == '1')), count);

		//The center of every tile must be inside of exactly one rectangle if it has data
		for (int r = 0; r < 3; r++)
		{
			for (int c = 0; c < 3; c++)
			{
				//The first row is the northernmost one
				var center = new KeyholeTile(stats.MaxRow - r, stats.MinColumn + c, stats.Zoom).Center;
				int matches = rects.Count(b => center.X > b[0] && center.X < b[2] && center.Y > b[1] && center.Y < b[3]);
				Assert.AreEqual(map[r, c] ? 1 : 0, matches);
			}
		}
	}

	[TestMethod]
	public void MergeTilesAcrossAntimeridian()
	{
		BoolMap map = new(2, 1, [true, true]);
		var (rects, _) = AvailabilityCommand.MergeTiles(map, new TileStats(10, 2, 1, 500, 500, 1023, 0, 2));

		var rect = Assert.ContainsSingle(rects);
		Assert.IsLessThan(180, rect[0]);
		Assert.IsGreaterThan(180, rect[2]);
	}

	private static Layer CreateLayer(int id, string date)
	{
		XNamespace wmts = "https://www.opengis.net/wmts/1.0", ows = "https://www.opengis.net/ows/1.1";
		return Layer.Parse(new XElement(wmts + "Layer", new XAttribute("xmlns", wmts.NamespaceName),
			new XElement(ows + "Title", $"World Imagery (Wayback {date})"),
			new XElement(ows + "Identifier", $"WB_{id}"),
			new XElement(wmts + "Format", "image/jpeg"),
			new XElement(wmts + "ResourceURL", new XAttribute("template", $"https://wayback.maptiles.arcgis.com/arcgis/rest/services/World_Imagery/MapServer/tile/{id}/0/0/0"))));
	}

	[TestMethod]
	public void FindVersions()
	{
		DateOnly a = new(2012, 1, 1), b = new(2013, 1, 1);
		DateOnLayer[] create(int id, string date, params DateOnly[] captures)
		{
			var layer = CreateLayer(id, date);
			return captures.Select((c, i) => new DateOnLayer(layer, c, i, captures.Length == 1, "", default)).ToArray();
		}

		//Not sorted, like the results of parallel queries
		var versions = AvailabilityCommand.FindVersions([
			.. create(3, "2016-01-01", a, b),
			.. create(1, "2014-01-01", a),
			.. create(5, "2018-01-01", a),
			.. create(2, "2015-01-01", a),
			//The same dates in a different order, and one of them twice
			.. create(4, "2017-01-01", b, a, b)]);

		CollectionAssert.AreEqual(new[] { 5, 3, 1 }, versions.Select(v => v[0].Layer.ID).ToArray());
	}

	[TestMethod]
	public void ThrottleKeepsLastCall()
	{
		int value = 0;
		List<int> reported = [];
		using (Throttle throttle = new(TimeSpan.FromMilliseconds(50), () => { lock (reported) reported.Add(value); }))
		{
			for (value = 1; value < 10; value++)
				throttle.Invoke();
			value = 9;
			Assert.IsTrue(SpinWait.SpinUntil(() => { lock (reported) return reported.Count == 2; }, 5000));
			CollectionAssert.AreEqual(new[] { 1, 9 }, reported);

			value = 10;
			throttle.Invoke();
			throttle.Flush();
			//Nothing is waiting anymore
			throttle.Flush();
		}
		Assert.AreEqual(10, reported[^1]);
		Assert.HasCount(3, reported);
	}

	[TestMethod]
	public void EventFormat()
	{
		//The user interface depends on these names.
		Assert.AreEqual("""{"event":"progress","stage":"DownloadingTiles","value":0.5,"text":"Text"}""",
			JsonSerializer.Serialize(new ProgressEvent(ProgressStage.DownloadingTiles, 0.5, "Text"), JsonContext.Default.ProgressEvent));
		Assert.AreEqual("""{"event":"finished","status":"Ok"}""",
			JsonSerializer.Serialize(new FinishedEvent(FinishedStatus.Ok, null), JsonContext.Default.FinishedEvent));
		Assert.AreEqual("""{"event":"result","path":"a.tif","tilesTotal":3,"tilesDownloaded":2,"tilesSubstituted":1,"dates":[{"date":"2020-01-02","count":1},{"count":1}]}""",
			JsonSerializer.Serialize(new DownloadResultEvent("a.tif", 3, 2, 1, [new DateCount(new(2020, 1, 2), 1), new DateCount(null, 1)]), JsonContext.Default.DownloadResultEvent));
	}

	[TestMethod]
	public void RequestFormat()
	{
		var request = JsonSerializer.Deserialize("""
			{"id":5,"method":"tile","provider":"Wayback","zoom":17,"column":1,"row":2,"layerId":3,"dates":["2020-01-02"],"dateMatch":"ClosestBefore","region":[[1.5,2.5]]}
			""", JsonContext.Default.ServiceRequest)!;

		Assert.AreEqual(5, request.Id);
		Assert.AreEqual(Provider.Wayback, request.Provider);
		Assert.AreEqual(3, request.LayerId);
		Assert.AreEqual(new DateOnly(2020, 1, 2), request.Dates![0]);
		Assert.AreEqual(DateMatchType.ClosestBefore, request.DateMatch);
		Assert.AreEqual(1.5, request.Region![0][0]);
	}
}
