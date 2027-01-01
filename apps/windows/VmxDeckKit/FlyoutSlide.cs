// The timing of the flyout's slide, as the Windows 11 tray flyouts move.

namespace VmxDeck.Kit;

/// <summary>Where the flyout is while it slides up from the taskbar to open,
/// or back down to close, as a fraction of the distance between the two
/// places: 0 is open, 1 is hidden behind the taskbar's edge.</summary>
/// <remarks>Opening slows to a stop, as Windows' own flyouts do; closing
/// speeds up and is quicker. Windows skips both when animation effects are
/// off, as they are over Remote Desktop, and so does the app.</remarks>
public static class FlyoutSlide
{
    /// <summary>How long opening takes.</summary>
    public static readonly TimeSpan OpenDuration = TimeSpan.FromMilliseconds(250);

    /// <summary>How long closing takes.</summary>
    public static readonly TimeSpan CloseDuration = TimeSpan.FromMilliseconds(150);

    /// <summary>The part of the distance still to go, <paramref name="elapsed"/>
    /// into opening: 1 at the start, 0 from <see cref="OpenDuration"/> on.</summary>
    public static double Opening(TimeSpan elapsed)
    {
        var left = 1.0 - Progress(elapsed, OpenDuration);
        return left * left * left * left;
    }

    /// <summary>The part of the distance gone, <paramref name="elapsed"/>
    /// into closing: 0 at the start, 1 from <see cref="CloseDuration"/> on.</summary>
    public static double Closing(TimeSpan elapsed)
    {
        var t = Progress(elapsed, CloseDuration);
        return t * t * t;
    }

    /// <summary>The window's top, in pixels, at <paramref name="fraction"/>
    /// of the way from <paramref name="openTop"/> down to
    /// <paramref name="hiddenTop"/>.</summary>
    public static int Top(int openTop, int hiddenTop, double fraction) =>
        openTop + (int)Math.Round((hiddenTop - openTop) * Math.Clamp(fraction, 0.0, 1.0));

    private static double Progress(TimeSpan elapsed, TimeSpan duration) =>
        duration <= TimeSpan.Zero ? 1.0 : Math.Clamp(elapsed / duration, 0.0, 1.0);
}
