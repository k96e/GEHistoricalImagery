namespace GEHistoricalImagery.Json;

/// <summary>
/// Limits how often an action runs, without losing the last call.
/// </summary>
internal class Throttle : IDisposable
{
	private readonly Lock locker = new();
	private readonly TimeSpan interval;
	private readonly Action action;
	private readonly Timer timer;
	private DateTime lastRun = DateTime.MinValue;
	private bool pending;

	public Throttle(TimeSpan interval, Action action)
	{
		this.interval = interval;
		this.action = action;
		timer = new Timer(_ => Flush());
	}

	/// <summary> Run the action now, or as soon as the interval since the last time has elapsed </summary>
	public void Invoke()
	{
		lock (locker)
		{
			TimeSpan remaining = lastRun + interval - DateTime.UtcNow;
			if (remaining <= TimeSpan.Zero)
			{
				Run();
			}
			else if (!pending)
			{
				pending = true;
				timer.Change(remaining, Timeout.InfiniteTimeSpan);
			}
		}
	}

	/// <summary> Run the action now if it's waiting for the interval to elapse </summary>
	public void Flush()
	{
		lock (locker)
		{
			if (pending)
				Run();
		}
	}

	private void Run()
	{
		pending = false;
		lastRun = DateTime.UtcNow;
		action();
	}

	public void Dispose()
	{
		lock (locker)
		{
			pending = false;
			timer.Dispose();
		}
	}
}
