// Tests of the watchdog that ends a Quit that hangs.

using Xunit;

namespace VmxDeck.Kit.Tests;

public sealed class ShutdownWatchdogTests
{
    [Fact]
    public void FiresOnceAfterTheTimeout()
    {
        var fired = 0;
        using var done = new ManualResetEventSlim();
        using var watchdog = new ShutdownWatchdog(TimeSpan.FromMilliseconds(20), () =>
        {
            Interlocked.Increment(ref fired);
            done.Set();
        });
        Assert.True(done.Wait(TimeSpan.FromSeconds(10)));
        Thread.Sleep(100);
        Assert.Equal(1, Volatile.Read(ref fired));
    }

    [Fact]
    public void DoesNotFireOnceDisposed()
    {
        var fired = false;
        var watchdog = new ShutdownWatchdog(TimeSpan.FromMilliseconds(200), () => fired = true);
        watchdog.Dispose();
        Thread.Sleep(400);
        Assert.False(Volatile.Read(ref fired));
    }
}
