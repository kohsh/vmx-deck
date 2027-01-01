// Ends the process if quitting doesn't finish in time.

namespace VmxDeck.Kit;

/// <summary>Runs an action on a pool thread if it isn't disposed within a
/// timeout. Quit arms one before it stops the audio backend: a backend that
/// hangs (as VMX 0.6.1 did when an output went away) would otherwise leave a
/// process with no tray icon and no window.</summary>
public sealed class ShutdownWatchdog : IDisposable
{
    private readonly Timer _timer;

    /// <summary>Calls <paramref name="onTimeout"/> once, after
    /// <paramref name="timeout"/>, unless disposed first.</summary>
    public ShutdownWatchdog(TimeSpan timeout, Action onTimeout)
    {
        ArgumentNullException.ThrowIfNull(onTimeout);
        _timer = new Timer(_ => onTimeout(), null, timeout, Timeout.InfiniteTimeSpan);
    }

    /// <inheritdoc/>
    public void Dispose() => _timer.Dispose();
}
