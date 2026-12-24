using CommandLine;
using GEHistoricalImagery.Cli;
using GEHistoricalImagery.Cli.Availability;
using GEHistoricalImagery.Cli.Download;
using GEHistoricalImagery.Cli.Dump;
using GEHistoricalImagery.Cli.Info;
using GEHistoricalImagery.Cli.Service;
using GEHistoricalImagery.Json;
using OSGeo.GDAL;
using System.Diagnostics.CodeAnalysis;
using System.Runtime.InteropServices;
using System.Text;

namespace GEHistoricalImagery;

public enum ExitCode
{
	ProcessCompletedSuccessfully = 0,
	NonRunNonError = 1,
	ParseError = 2,
	RunTimeError = 3
}

internal class Program
{
	private static void ConfigureParser(ParserSettings settings)
	{
		settings.AutoVersion = true;
		settings.AutoHelp = true;
		settings.HelpWriter = Console.Error;
		settings.AllowMultiInstance = true;
		settings.CaseInsensitiveEnumValues = true;
	}

	[STAThread]
	[DynamicDependency(DynamicallyAccessedMemberTypes.All, typeof(InfoCommand))]
	[DynamicDependency(DynamicallyAccessedMemberTypes.All, typeof(AvailabilityCommand))]
	[DynamicDependency(DynamicallyAccessedMemberTypes.All, typeof(DownloadCommand))]
	[DynamicDependency(DynamicallyAccessedMemberTypes.All, typeof(DumpCommand))]
	[DynamicDependency(DynamicallyAccessedMemberTypes.All, typeof(ServiceCommand))]
	private static async Task Main(string[] args)
	{
		Console.OutputEncoding = Encoding.UTF8;

		Parser parser = new(ConfigureParser);
		ParserResult<object> result = parser.ParseArguments<InfoCommand, AvailabilityCommand, DownloadCommand, DumpCommand, ServiceCommand>(args);
		if (result.Value is OptionsBase { Json: true } jsonOptions)
		{
			Environment.ExitCode = (int)await RunJsonAsync(jsonOptions);
			return;
		}

		if (result.Tag is ParserResultType.NotParsed && args.Contains("--json"))
		{
			//The help text doesn't belong to any event.
			JsonOutput.Write(new(FinishedStatus.Failed, "Invalid command line options"), JsonContext.Default.FinishedEvent);
			Environment.ExitCode = (int)ExitCode.ParseError;
			return;
		}

		if (result.Value is OptionsBase { Quiet: true })
		{
			Console.SetError(TextWriter.Null);
		}
		else
		{
			ProgressWriter.Instance.SetErrorStream(Console.OpenStandardError());
			Console.SetError(ProgressWriter.Instance);
		}

		try
		{
			ConfigureGdal();
			await result.WithParsedAsync<OptionsBase>(opt => opt.RunAsync());
		}
		catch (CommandException ex)
		{
			Console.Error.WriteLine(ex.Message);
		}
		catch (Exception ex)
		{
			Console.Error.WriteLine("An error occurred:" + Environment.NewLine + Environment.NewLine + ex.ToString());
		}
		finally
		{
			Gdal.SetErrorHandler(null, 0);
		}
	}

	/// <summary>
	/// Run a command for another program. Everything written to stdout is a JSON object, and the last one is always a <see cref="FinishedEvent"/>.
	/// </summary>
	private static async Task<ExitCode> RunJsonAsync(OptionsBase options)
	{
		ProgressWriter.Instance = new JsonProgressWriter();
		Console.SetError(ProgressWriter.Instance);

		using CancellationTokenSource cancellation = new();
		options.CancellationToken = cancellation.Token;
		if (options is not ServiceCommand)
			CancelOnStdIn(cancellation);

		FinishedEvent finished;
		try
		{
			ConfigureGdal();
			await options.RunAsync();
			finished = new(FinishedStatus.Ok, null);
		}
		catch (Exception) when (cancellation.IsCancellationRequested)
		{
			finished = new(FinishedStatus.Cancelled, null);
		}
		catch (NoImageryException ex)
		{
			finished = new(FinishedStatus.Empty, ex.Message);
		}
		catch (CommandException ex)
		{
			finished = new(FinishedStatus.Failed, ex.Message);
		}
		catch (Exception ex)
		{
			Console.Error.WriteLine(ex.ToString());
			finished = new(FinishedStatus.Failed, ex.GetBaseException().Message);
		}
		finally
		{
			Gdal.SetErrorHandler(null, 0);
		}

		JsonOutput.Write(finished, JsonContext.Default.FinishedEvent);
		return finished.Status is FinishedStatus.Ok ? ExitCode.ProcessCompletedSuccessfully
			: finished.Status is FinishedStatus.Failed ? ExitCode.RunTimeError
			: ExitCode.NonRunNonError;
	}

	private static void CancelOnStdIn(CancellationTokenSource cancellation)
	{
		//Not a thread pool task because it blocks for as long as the command runs.
		new Thread(() =>
		{
			//Reaching the end of stdin is not a cancellation, so that it may be redirected from /dev/null
			while (Console.In.ReadLine() is string line)
			{
				if (line.Trim().Equals("cancel", StringComparison.OrdinalIgnoreCase))
				{
					try { cancellation.Cancel(); }
					catch (ObjectDisposedException) { /* The command has already finished */ }
					return;
				}
			}
		})
		{ IsBackground = true }.Start();
	}

	private static void ConfigureGdal()
	{
#if DEBUG
		Gdal.SetConfigOption("CPL_DEBUG", "ON");
#endif
		Gdal.SetErrorHandler(GdalMessageHandler, 0);
		Gdal.SetConfigOption("GDAL_DISABLE_READDIR_ON_OPEN", "TRUE");
	}

	private static void GdalMessageHandler(int eclass, int code, nint msg)
	{
		CPLErr level = (CPLErr)eclass;
		if (level > CPLErr.CE_Log) unsafe
		{
			var msgBts = MemoryMarshal.CreateReadOnlySpanFromNullTerminated((byte*)msg);
			var message = Encoding.UTF8.GetString(msgBts);
			string levelStr = level.ToString()[3..];
			Console.Error.WriteLine($"GDAL {levelStr}: {message}");
		}
	}
}