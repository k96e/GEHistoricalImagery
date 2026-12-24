using System.Text.Json;
using System.Text.Json.Serialization.Metadata;

namespace GEHistoricalImagery.Json;

/// <summary>
/// Writes JSON Lines to stdout
/// </summary>
internal static class JsonOutput
{
	private static readonly Lock WriteLock = new();
	private static readonly Stream StdOut = Console.OpenStandardOutput();

	public static void Write<T>(T value, JsonTypeInfo<T> typeInfo)
	{
		byte[] json = JsonSerializer.SerializeToUtf8Bytes(value, typeInfo);
		byte[] line = [.. json, (byte)'\n'];
		lock (WriteLock)
		{
			StdOut.Write(line);
			StdOut.Flush();
		}
	}
}
