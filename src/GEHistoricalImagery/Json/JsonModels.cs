using GEHistoricalImagery.Cli;
using System.Text.Json.Serialization;

namespace GEHistoricalImagery.Json;

/*
 * Every line written to stdout in --json mode is one of these objects.
 * Keep docs/json.md in sync when changing them.
 */

internal record ProgressEvent(ProgressStage Stage, double Value, string Text) { [JsonPropertyOrder(-1)] public string Event => "progress"; }

internal record LogEvent(string Message) { [JsonPropertyOrder(-1)] public string Event => "log"; }

internal enum FinishedStatus { Ok, Empty, Failed, Cancelled }

internal record FinishedEvent(FinishedStatus Status, string? Message) { [JsonPropertyOrder(-1)] public string Event => "finished"; }

internal record InfoLevelEvent(int Level, int Column, int Row, string? Path, InfoTile[] Tiles) { [JsonPropertyOrder(-1)] public string Event => "infoLevel"; }

internal record InfoTile(DateOnly ImageryDate, DateOnly? LayerDate, string? LayerName, int? LayerId, string? Provider, int? Epoch);

/// <param name="Partial">True while the query is still running. Each event replaces the entries of the previous one.</param>
internal record AvailabilityEvent(bool Partial, AvailabilityEntry[] Entries) { [JsonPropertyOrder(-1)] public string Event => "availability"; }

/// <summary>
/// Imagery which may be selected by date. For Time Machine <paramref name="Date"/> is the capture date.
/// For Wayback it's the layer's release date, and <paramref name="Captures"/> are the capture dates of its imagery.
/// </summary>
/// <param name="Coverage">Fraction [0,1] of the region with imagery</param>
/// <param name="Rects">Covered areas as [west, south, east, north] in degrees</param>
internal record AvailabilityEntry(DateOnly Date, bool Complete, double Coverage, double[][]? Rects, string? LayerTitle, int? LayerId, CaptureRegion[]? Captures);

/// <param name="Coverage">Fraction [0,1] of the region captured on this date. Null if it's not known yet.</param>
/// <param name="Polygons">Polygons -> rings -> flat list of alternating longitudes and latitudes in degrees</param>
internal record CaptureRegion(DateOnly Date, double? Coverage, double[][][]? Polygons);

internal record DateCount(DateOnly? Date, int Count);

/// <param name="Dates">Number of tiles used from each imagery date</param>
internal record DownloadResultEvent(string Path, int TilesTotal, int TilesDownloaded, int TilesSubstituted, DateCount[] Dates) { [JsonPropertyOrder(-1)] public string Event => "result"; }

internal record FileResultEvent(string Path) { [JsonPropertyOrder(-1)] public string Event => "result"; }

internal record ServiceRequest
{
	public int Id { get; init; }
	public string? Method { get; init; }
	public Provider Provider { get; init; }
	public int Zoom { get; init; }
	public int Column { get; init; }
	public int Row { get; init; }
	public DateOnly[]? Dates { get; init; }
	public LibMapCommon.DateMatchType DateMatch { get; init; }
	public int? LayerId { get; init; }
	public string? Path { get; init; }
	public int? Placemark { get; init; }
	/// <summary>Vertices as [latitude, longitude]</summary>
	public double[][]? Region { get; init; }
}

internal abstract record ServiceResponse(int Id) { [JsonPropertyOrder(-1)] public string Event => "response"; }

internal record ErrorResponse(int Id, string Error) : ServiceResponse(Id);

internal record HelloResponse(int Id, string Version, int CpuCount, string? CacheDirectory, RasterDriverInfo[] Drivers) : ServiceResponse(Id);

internal record RasterDriverInfo(string Name, string Description, string[] Extensions);

internal record LayersResponse(int Id, LayerInfo[] Layers) : ServiceResponse(Id);

internal record LayerInfo(int Id, string Title, DateOnly Date);

internal record TileResponse(int Id, byte[]? Data, DateOnly? Date, bool Exact, int Level) : ServiceResponse(Id);

internal record RegionStatsResponse(int Id, double AreaSquareMeters, ZoomStats[] Levels) : ServiceResponse(Id);

/// <param name="Exact">False if <paramref name="Tiles"/> is an estimate</param>
internal record ZoomStats(int Zoom, long Tiles, bool Exact, long Width, long Height, double MetersPerPixel);

internal record PlacemarksResponse(int Id, PlacemarkInfo[] Placemarks) : ServiceResponse(Id);

/// <param name="Index">The value to pass to --placemark</param>
/// <param name="Polygons">Polygons -> rings -> flat list of alternating longitudes and latitudes in degrees</param>
internal record PlacemarkInfo(int Index, string? Name, double AreaSquareMeters, double[][][] Polygons);

[JsonSourceGenerationOptions(
	PropertyNamingPolicy = JsonKnownNamingPolicy.CamelCase,
	DefaultIgnoreCondition = JsonIgnoreCondition.WhenWritingNull,
	UseStringEnumConverter = true)]
[JsonSerializable(typeof(ProgressEvent))]
[JsonSerializable(typeof(LogEvent))]
[JsonSerializable(typeof(FinishedEvent))]
[JsonSerializable(typeof(InfoLevelEvent))]
[JsonSerializable(typeof(AvailabilityEvent))]
[JsonSerializable(typeof(DownloadResultEvent))]
[JsonSerializable(typeof(FileResultEvent))]
[JsonSerializable(typeof(ServiceRequest))]
[JsonSerializable(typeof(ErrorResponse))]
[JsonSerializable(typeof(HelloResponse))]
[JsonSerializable(typeof(LayersResponse))]
[JsonSerializable(typeof(TileResponse))]
[JsonSerializable(typeof(RegionStatsResponse))]
[JsonSerializable(typeof(PlacemarksResponse))]
internal partial class JsonContext : JsonSerializerContext;
