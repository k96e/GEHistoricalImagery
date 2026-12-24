using System.Text;

namespace GEHistoricalImagery.Json;

/// <summary>
/// Reports progress and log messages as JSON events instead of drawing them on the terminal
/// </summary>
internal class JsonProgressWriter : ProgressWriter
{
	private readonly Lock reportLock = new();
	private readonly StringBuilder partialLine = new();
	private readonly Throttle throttle;
	private ProgressEvent current = new(default, 0, string.Empty);

	public JsonProgressWriter()
	{
		throttle = new Throttle(TimeSpan.FromMilliseconds(100), () => JsonOutput.Write(current, JsonContext.Default.ProgressEvent));
	}

	public override void WriteLine(string? message)
	{
		lock (partialLine)
		{
			message = partialLine.Append(message).ToString();
			partialLine.Clear();
		}
		if (!string.IsNullOrWhiteSpace(message))
			JsonOutput.Write(new LogEvent(message), JsonContext.Default.LogEvent);
	}

	public override void Write(ReadOnlySpan<char> buffer)
	{
		lock (partialLine)
			partialLine.Append(buffer);
	}

	public override void BeginProgress(ProgressStage stage, string text)
	{
		lock (reportLock)
		{
			throttle.Flush();
			current = new ProgressEvent(stage, 0, text.TrimEnd(' ', ':'));
		}
		throttle.Invoke();
	}

	public override void ReportProgress(double progress)
	{
		lock (reportLock)
		{
			//Progress may be reported out of order by parallel tasks
			if (progress <= current.Value)
				return;
			current = current with { Value = Math.Min(1, progress) };
		}
		throttle.Invoke();
	}

	public override void EndProgress()
	{
		ReportProgress(1);
		throttle.Flush();
	}
}
