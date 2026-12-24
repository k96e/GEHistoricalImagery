using GEHistoricalImagery.Json;

namespace GEHistoricalImagery;

/// <summary>
/// Keeps track of the imagery dates of all downloaded tiles
/// </summary>
internal class DownloadSummary
{
	private readonly Dictionary<DateOnly, int> dateCounts = [];
	public int TilesDownloaded { get; private set; }
	public int TilesSubstituted { get; private set; }

	public void AddTile(ITileDataset tile)
	{
		TilesDownloaded++;

		//All downloaded tiles with a message are substitutes for the requested date or zoom level.
		if (tile.Message is not null)
			TilesSubstituted++;

		var date = tile.LayerDate ?? tile.TileDate;
		dateCounts[date] = dateCounts.GetValueOrDefault(date) + 1;
	}

	public void WriteResult(string path, int tilesTotal)
	{
		var dates = dateCounts
			.OrderByDescending(d => d.Value)
			.Select(d => new DateCount(d.Key == default ? null : d.Key, d.Value))
			.ToArray();
		JsonOutput.Write(new DownloadResultEvent(path, tilesTotal, TilesDownloaded, TilesSubstituted, dates), JsonContext.Default.DownloadResultEvent);
	}
}
