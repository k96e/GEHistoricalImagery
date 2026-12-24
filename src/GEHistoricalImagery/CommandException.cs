namespace GEHistoricalImagery;

/// <summary>
/// An expected failure (bad options, inaccessible output file, etc.) whose message is meant to be read by the user.
/// </summary>
internal class CommandException(string message) : Exception(message);

/// <summary>
/// The command ran correctly, but the provider has no imagery matching the request.
/// </summary>
internal class NoImageryException(string message) : CommandException(message);
