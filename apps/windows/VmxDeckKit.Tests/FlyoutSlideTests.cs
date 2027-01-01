// Tests of the flyout's slide timing.

using Xunit;

namespace VmxDeck.Kit.Tests;

public sealed class FlyoutSlideTests
{
    [Fact]
    public void OpeningStartsHiddenAndEndsOpen()
    {
        Assert.Equal(1.0, FlyoutSlide.Opening(TimeSpan.Zero));
        Assert.Equal(0.0, FlyoutSlide.Opening(FlyoutSlide.OpenDuration));
        Assert.Equal(0.0, FlyoutSlide.Opening(FlyoutSlide.OpenDuration * 3));
    }

    [Fact]
    public void OpeningSlowsToAStop()
    {
        var half = FlyoutSlide.OpenDuration / 2;
        // More than 90% of the way after half the time, and always moving up.
        Assert.True(FlyoutSlide.Opening(half) < 0.1);
        var previous = 1.0;
        for (var ms = 10; ms <= FlyoutSlide.OpenDuration.TotalMilliseconds; ms += 10)
        {
            var now = FlyoutSlide.Opening(TimeSpan.FromMilliseconds(ms));
            Assert.True(now < previous);
            previous = now;
        }
    }

    [Fact]
    public void ClosingStartsOpenAndEndsHidden()
    {
        Assert.Equal(0.0, FlyoutSlide.Closing(TimeSpan.Zero));
        Assert.Equal(1.0, FlyoutSlide.Closing(FlyoutSlide.CloseDuration));
        Assert.True(FlyoutSlide.Closing(FlyoutSlide.CloseDuration / 2) < 0.5, "it speeds up");
        Assert.True(FlyoutSlide.CloseDuration < FlyoutSlide.OpenDuration);
    }

    [Fact]
    public void TheWindowMovesBetweenItsPlaceAndTheTaskbarsEdge()
    {
        // Open at 600, hidden at 1000 (the taskbar's edge).
        Assert.Equal(600, FlyoutSlide.Top(600, 1000, 0.0));
        Assert.Equal(1000, FlyoutSlide.Top(600, 1000, 1.0));
        Assert.Equal(800, FlyoutSlide.Top(600, 1000, 0.5));
    }
}
