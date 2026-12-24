using LibGoogleEarth;
using LibMapCommon;

namespace GEHistoricalImagery.Cli.Download;

/// <param name="Tile">The tile that was found. Its zoom level is lower than requested if there was no imagery at the requested level.</param>
/// <param name="Match">The imagery closest to the desired dates</param>
/// <param name="ImageBytes">The tile's jpeg image. Null if an exact match was required but not found.</param>
internal record KeyholeTileMatch(KeyholeTile Tile, DateMatchResult<DatedTile> Match, byte[]? ImageBytes)
{
	/// <summary>
	/// Find and download the imagery which best matches the desired dates
	/// </summary>
	/// <returns>Null if no imagery is available for the tile</returns>
	public static async Task<KeyholeTileMatch?> FindAsync(DbRoot root, KeyholeTile tile, IEnumerable<DateOnly> desiredDates, DateMatchType dateMatch)
	{
		KeyholeTile gotTile = tile;
		TileNode? node;

		while ((node = await root.GetNodeAsync(gotTile)) is null &&
				tile.Level - gotTile.Level < 2 && gotTile.Level >= 2)
		{
			gotTile = KeyholeTile.Create(gotTile.Row / 2, gotTile.Column / 2, gotTile.Level - 1);
		}

		if (node is null)
			return null;

		foreach (var dt in node.GetAllDatedTiles().SortByNearestDates(desiredDates, dateMatch))
		{
			if (dateMatch is DateMatchType.Exact && !dt.IsExactMatch)
				return new(gotTile, dt, null);

			try
			{
				if (await root.GetEarthAssetAsync(dt.DatedElement) is byte[] imageBts)
					return new(gotTile, dt, imageBts);
			}
			catch (HttpRequestException)
			{ /* Failed to get a dated tile image. Try again with the next nearest date.*/ }
		}

		return null;
	}
}
