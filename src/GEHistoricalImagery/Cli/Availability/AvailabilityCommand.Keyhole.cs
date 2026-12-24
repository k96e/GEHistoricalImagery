using GEHistoricalImagery.Json;
using LibGoogleEarth;
using LibGoogleEarth.Geometry;
using LibMapCommon.Geometry;

namespace GEHistoricalImagery.Cli.Availability;

internal partial class AvailabilityCommand
{
	private async Task Run_Keyhole()
	{
		var root = await DbRoot.CreateAsync(Database.TimeMachine, CacheDir);

		var regionTiles = GetTiles(Region);
		var stats = Region.GetRectangularRegionStats<KeyholeTile>(ZoomLevel) with { TileCount = regionTiles.Length };
		var datedRegions = await GetAllKeyholeDatedRegionsAsync(root, stats, regionTiles);
		if (datedRegions.Length == 0)
		{
			throw NoDatedImagery();
		}

		if (SavePath is not null)
		{
			ProgressWriter.Instance.BeginProgress(ProgressStage.ProcessingGeometry, "Flattening dated regions: ");
			int count = 0;
			Parallel.For(0, datedRegions.Length, i =>
			{
				datedRegions[i].Flatten();
				ProgressWriter.Instance.ReportProgress(Interlocked.Increment(ref count) / (double)datedRegions.Length);
			});
			ProgressWriter.Instance.EndProgress();
			SaveDatedRegions(SavePath, datedRegions);
		}

		if (Json)
		{
			JsonOutput.Write(new AvailabilityEvent(false, datedRegions.Select(ToEntry).ToArray()), JsonContext.Default.AvailabilityEvent);
		}
		else if (!Quiet)
		{
			var availabilities = GetKeyholeRegionAvailabilities(stats, datedRegions);
			PresentRegions(availabilities);
		}
	}

	private static AvailabilityEntry ToEntry(DatedRegion region)
	{
		var (rects, count) = MergeTiles(region.HasDataMap, region.Stats);
		return new(region.Date, region.IsComplete, count / (double)region.Stats.TileCount, rects, null, null, null);
	}

	/// <summary>
	/// Merge adjacent tiles into rectangles [west, south, east, north]
	/// </summary>
	internal static (double[][] Rects, int TileCount) MergeTiles(BoolMap map, TileStats stats)
	{
		List<double[]> rects = [];
		//Rectangles whose bottom edge touches the current row, by their first and last column
		Dictionary<(int, int), double[]> open = [];
		double tileSize = 360d / (1 << stats.Zoom);
		int count = 0;

		for (int r = 0; r < map.Height; r++)
		{
			double north = (stats.MaxRow - r + 1) * tileSize - 180;
			Dictionary<(int, int), double[]> current = [];
			for (int c = 0; c < map.Width; c++)
			{
				if (!map[r, c])
					continue;

				int first = c;
				while (c + 1 < map.Width && map[r, c + 1])
					c++;
				count += c - first + 1;

				if (open.TryGetValue((first, c), out var rect))
				{
					rect[1] = north - tileSize;
				}
				else
				{
					//Longitudes are greater than 180 east of the antimeridian if the region crosses it.
					rect = [(stats.MinColumn + first) * tileSize - 180, north - tileSize, (stats.MinColumn + c + 1) * tileSize - 180, north];
					rects.Add(rect);
				}
				current[(first, c)] = rect;
			}
			open = current;
		}
		return (rects.ToArray(), count);
	}

	private static RegionAvailability[] GetKeyholeRegionAvailabilities(TileStats stats, DatedRegion[] datedRegions)
	{
		//Build a map of tiles which hav data on any date. This map is used to
		//draw blanks for tiles which have no data in the entire set.
		BoolMap allData = new(stats.NumColumns, stats.NumRows);
		for (int i = 0; i < datedRegions.Length; i++)
		{
			allData = allData.Or(datedRegions[i].HasDataMap);
		}
		return datedRegions.Select(dr => new RegionAvailability(dr, allData)).ToArray();
	}

	private async Task<DatedRegion[]> GetAllKeyholeDatedRegionsAsync(DbRoot root, TileStats stats, KeyholeTile[] regionTiles)
	{
		ProgressWriter.Instance.BeginProgress(ProgressStage.QueryingDates, "Building dated tile regions: ");
		var progress = new Progress<double>(ProgressWriter.Instance.ReportProgress);
		var datedRegions = await root.GetDateRegionsAsync(regionTiles, ConcurrentDownload, stats, MinDate, MaxDate, progress, CancellationToken);
		root.ClearCache();

		if (CompleteOnly)
		{
			foreach (var unused in datedRegions.Where(r => !r.IsComplete))
			{
				unused.Dispose();
			}
			datedRegions = datedRegions.Where(r => r.IsComplete).ToArray();
		}
		GC.Collect(GC.MaxGeneration, GCCollectionMode.Aggressive);
		ProgressWriter.Instance.EndProgress();

		return datedRegions;
	}
}
