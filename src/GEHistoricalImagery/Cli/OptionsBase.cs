using CommandLine;

namespace GEHistoricalImagery.Cli;

public enum Provider
{
	TM,
	Wayback
}

internal abstract class OptionsBase
{
	[Option("provider", MetaValue = "<Provider>", Default = Provider.TM, HelpText = "Aerial imagery provider\n [TM]      Google Earth Time Machine\n [Wayback] ESRI World Imagery Wayback")]
	public Provider Provider { get; set; }

	[Option("no-cache", HelpText = "Disable local caching", Default = false)]
	public bool DisableCache { get; set; }

	[Option('q', HelpText = "Quiet mode", Default = false)]
	public bool Quiet { get; set; }

	[Option("json", HelpText = "Write progress, messages, and results to stdout as JSON Lines, and never prompt for input. Write 'cancel' to stdin to cancel", Default = false)]
	public bool Json { get; set; }

	/// <summary> True if the user can't be prompted for input </summary>
	protected bool NonInteractive => Quiet || Json;

	/// <summary> Signalled when the user cancels the command </summary>
	public CancellationToken CancellationToken { get; set; }

	public abstract Task RunAsync();

	string? _cacheDir = null;
	protected string? CacheDir
	{
		get
		{
			if (DisableCache)
			{
				return null;
			}
			else if (_cacheDir is not null)
			{
				return _cacheDir;
			}
			else if (Environment.GetEnvironmentVariable("GEHistoricalImagery_Cache") is string cd)
			{
				_cacheDir = cd.ReplaceUnixHomeDir();
			}
			else
			{
				try
				{
					_cacheDir = Directory.CreateDirectory(Path.Combine(AppContext.BaseDirectory, "GEHI_cache")).FullName;
				}
				catch
				{
					_cacheDir = Directory.CreateDirectory(Path.Combine(Path.GetTempPath(), "GEHI_cache")).FullName;
				}
			}
			return _cacheDir;
		}
	}
	protected abstract IEnumerable<string> GetValidationErrors();

	protected void ThrowIfInvalid()
	{
		string[] errors = GetValidationErrors().ToArray();
		if (errors.Length > 0)
			throw new CommandException(string.Join(Environment.NewLine, errors));
	}
}
