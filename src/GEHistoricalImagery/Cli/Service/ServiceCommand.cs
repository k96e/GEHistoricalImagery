using CommandLine;
using GEHistoricalImagery.Cli.Download;
using GEHistoricalImagery.Json;
using LibEsri;
using LibGoogleEarth;
using LibMapCommon;
using LibMapCommon.Geometry;
using OSGeo.GDAL;
using OSGeo.OGR;
using System.Reflection;
using System.Text;
using System.Text.Json;

namespace GEHistoricalImagery.Cli.Service;

/// <summary>
/// Answers short requests from the graphical user interface until stdin is closed.
/// Long-running operations use the other commands with the --json option.
/// </summary>
[Verb("service", Hidden = true, HelpText = "Answer JSON requests read from stdin")]
internal class ServiceCommand : OptionsBase
{
	/// <summary> Only count the tiles inside of regions if it can be done in an instant </summary>
	private const int MaxExactTileCount = 2_000;
	private const int MaxZoom = 23;
	/// <summary>
	/// Files in the cache are locked by blocking a thread. With the default number of threads,
	/// several simultaneous requests have to wait for the thread pool to grow, which takes seconds.
	/// </summary>
	private const int MinThreads = 64;

	private readonly SharedTask<DbRoot> keyhole;
	private readonly SharedTask<WayBack> wayback;

	public ServiceCommand()
	{
		keyhole = new(() => DbRoot.CreateAsync(Database.TimeMachine, CacheDir));
		wayback = new(() => WayBack.CreateAsync(CacheDir));
	}

	protected override IEnumerable<string> GetValidationErrors()
	{
		if (!Json)
			yield return "The service command requires the --json option";
	}

	public override async Task RunAsync()
	{
		ThrowIfInvalid();
		GdalLib.Register();
		ThreadPool.SetMinThreads(MinThreads, MinThreads);

		//Console.In uses a legacy code page on Windows.
		using StreamReader input = new(Console.OpenStandardInput(), Encoding.UTF8);
		while (await input.ReadLineAsync() is string line)
		{
			if (!string.IsNullOrWhiteSpace(line))
				_ = Task.Run(() => HandleAsync(line));
		}
	}

	private async Task HandleAsync(string line)
	{
		int id = 0;
		try
		{
			var request = JsonSerializer.Deserialize(line, JsonContext.Default.ServiceRequest)
				?? throw new CommandException("Empty request");
			id = request.Id;

			switch (request.Method)
			{
				case "hello":
					JsonOutput.Write(GetHello(id), JsonContext.Default.HelloResponse);
					break;
				case "layers":
					JsonOutput.Write(await GetLayersAsync(id), JsonContext.Default.LayersResponse);
					break;
				case "tile":
					JsonOutput.Write(await GetTileAsync(request), JsonContext.Default.TileResponse);
					break;
				case "regionStats":
					JsonOutput.Write(GetRegionStats(request), JsonContext.Default.RegionStatsResponse);
					break;
				case "placemarks":
					JsonOutput.Write(GetPlacemarks(request), JsonContext.Default.PlacemarksResponse);
					break;
				default:
					throw new CommandException($"Unknown method '{request.Method}'");
			}
		}
		catch (Exception ex)
		{
			JsonOutput.Write(new ErrorResponse(id, ex.GetBaseException().Message), JsonContext.Default.ErrorResponse);
		}
	}

	private HelloResponse GetHello(int id)
	{
		var drivers = GdalLib.EnumerateRasterDrivers()
			.Where(d => d.GetMetadataItem(GdalConst.GDAL_DCAP_RASTER, null) == "YES"
				&& (d.GetMetadataItem(GdalConst.GDAL_DCAP_CREATECOPY, null) == "YES" || d.GetMetadataItem(GdalConst.GDAL_DCAP_CREATE, null) == "YES"))
			.Select(d => new RasterDriverInfo(d.ShortName, d.LongName,
				(d.GetMetadataItem(GdalConst.GDAL_DMD_EXTENSIONS, null) ?? "").Split(' ', StringSplitOptions.RemoveEmptyEntries)))
			.OrderBy(d => d.Name)
			.ToArray();
		var version = Assembly.GetExecutingAssembly().GetName().Version?.ToString(3) ?? "";
		return new(id, version, Environment.ProcessorCount, CacheDir, drivers);
	}

	private async Task<LayersResponse> GetLayersAsync(int id)
		=> new(id, (await wayback.GetAsync()).Layers.OrderByDescending(l => l.Date).Select(l => new LayerInfo(l.ID, l.Title, l.Date)).ToArray());

	private async Task<TileResponse> GetTileAsync(ServiceRequest request)
	{
		if (request.Provider is Provider.Wayback)
		{
			var service = await wayback.GetAsync();
			var layer = service.Layers.FirstOrDefault(l => l.ID == request.LayerId)
				?? throw new CommandException($"Unknown layer {request.LayerId}");
			try
			{
				var bytes = await service.DownloadTileAsync(layer, EsriTile.Create(request.Row, request.Column, request.Zoom));
				return new(request.Id, bytes, layer.Date, true, request.Zoom);
			}
			catch (HttpRequestException ex) when (ex.StatusCode is System.Net.HttpStatusCode.NotFound)
			{
				return new(request.Id, null, null, false, request.Zoom);
			}
		}

		var tile = KeyholeTile.Create(request.Row, request.Column, request.Zoom);
		var match = await KeyholeTileMatch.FindAsync(await keyhole.GetAsync(), tile, request.Dates ?? [], request.DateMatch);
		if (match?.ImageBytes is null)
			return new(request.Id, null, null, false, request.Zoom);

		DateOnly date = match.Match.DatedElement.Date;
		return new(request.Id, match.ImageBytes, date == default ? null : date, match.Match.IsExactMatch, match.Tile.Level);
	}

	private static RegionStatsResponse GetRegionStats(ServiceRequest request)
	{
		using var region = GetRegion(request);
		if (request.Provider is Provider.Wayback)
		{
			using var mercator = region.Transform<WebMercator>();
			return new(request.Id, region.GeodesicArea, GetZoomStats<EsriTile, WebMercator>(mercator, region));
		}
		return new(request.Id, region.GeodesicArea, GetZoomStats<KeyholeTile, Wgs1984>(region, region));
	}

	private static ZoomStats[] GetZoomStats<TTile, TCoordinate>(GeoRegion<TCoordinate> region, GeoRegion<Wgs1984> wgsRegion)
		where TTile : IGeoTile<TTile, TCoordinate>
		where TCoordinate : IGeoCoordinate<TCoordinate>
	{
		double width = region.RightMostX - region.LeftMostX;
		if (width < 0)
			width += TCoordinate.Equator;
		double boundingBoxFill = Math.Min(1, region.Area / (width * (region.MaxY - region.MinY)));
		double cosLatitude = Math.Cos((wgsRegion.MinY + wgsRegion.MaxY) / 2 * Math.PI / 180);

		var levels = new ZoomStats[MaxZoom];
		for (int zoom = 1; zoom <= MaxZoom; zoom++)
		{
			long globalPixels = 256L << zoom;
			long tiles = region.GetRectangularRegionStats<TTile>(zoom).TileCount;
			bool exact = tiles <= MaxExactTileCount;
			tiles = exact
				? region.EnumerateTiles<TTile>(zoom).LongCount()
				: (long)(tiles * boundingBoxFill);

			levels[zoom - 1] = new(zoom, tiles, exact,
				(long)Math.Round(width / TCoordinate.Equator * globalPixels),
				(long)Math.Round((region.MaxY - region.MinY) / TCoordinate.Equator * globalPixels),
				WebMercator.Equator * cosLatitude / globalPixels);
		}
		return levels;
	}

	private static GeoRegion<Wgs1984> GetRegion(ServiceRequest request)
	{
		if (request.Path is not null)
		{
			using var kml = OpenKml(request.Path);
			var placemark = kml.EnclosedPlacemarks.ElementAtOrDefault(request.Placemark ?? 0)
				?? throw new CommandException("Placemark not found");
			return GeoRegion<Wgs1984>.Create(placemark);
		}
		if (request.Region is not { Length: >= 3 } points)
			throw new CommandException("A region requires at least three vertices");
		return GeoRegion<Wgs1984>.Create(points.Select(p => new Wgs1984(p[0], p[1])).ToArray());
	}

	private static PlacemarksResponse GetPlacemarks(ServiceRequest request)
	{
		using var kml = OpenKml(request.Path);
		return new(request.Id, kml.EnclosedPlacemarks.Select((p, i) => new PlacemarkInfo(i, p.Name, p.GeodesicArea, p.Geometry.ToCoordinateArrays())).ToArray());
	}

	private static KmlFile OpenKml(string? path)
		=> KmlFile.Parse(path ?? throw new CommandException("No file specified"))
		?? throw new CommandException("The file doesn't contain any polygons or lines");

	/// <summary>
	/// Shares the result of a task between all requests, and tries again if it failed.
	/// </summary>
	private class SharedTask<T>(Func<Task<T>> factory)
	{
		private readonly Lock locker = new();
		private Task<T>? task;

		public Task<T> GetAsync()
		{
			lock (locker)
			{
				if (task is null || task.IsFaulted || task.IsCanceled)
					task = factory();
				return task;
			}
		}
	}
}
