// Acrylic that stays acrylic, for the flyout.

using Microsoft.UI.Composition;
using Microsoft.UI.Composition.SystemBackdrops;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Media;

namespace VmxDeck.Mixer;

/// <summary>Desktop acrylic that always looks focused.</summary>
/// <remarks><see cref="DesktopAcrylicBackdrop"/> draws a solid colour while
/// its window doesn't have the focus, and fades to acrylic once it does. The
/// flyout gets the focus as it opens, so that fade ran behind its slide: dark
/// grey first, acrylic only after. The flyout closes when it loses the focus,
/// as the system's own flyouts do, so it is never seen unfocused: its acrylic
/// can stay in the focused look from the first frame.</remarks>
internal sealed class FlyoutAcrylicBackdrop : SystemBackdrop
{
    private DesktopAcrylicController? _controller;
    private SystemBackdropConfiguration? _configuration;
    private FrameworkElement? _root;

    protected override void OnTargetConnected(ICompositionSupportsSystemBackdrop connectedTarget, XamlRoot xamlRoot)
    {
        base.OnTargetConnected(connectedTarget, xamlRoot);
        _configuration = new SystemBackdropConfiguration { IsInputActive = true };
        _root = xamlRoot.Content as FrameworkElement;
        if (_root is not null)
        {
            _root.ActualThemeChanged += OnThemeChanged;
        }
        UpdateTheme();
        _controller = new DesktopAcrylicController();
        _controller.SetSystemBackdropConfiguration(_configuration);
        _controller.AddSystemBackdropTarget(connectedTarget);
    }

    protected override void OnTargetDisconnected(ICompositionSupportsSystemBackdrop disconnectedTarget)
    {
        base.OnTargetDisconnected(disconnectedTarget);
        if (_root is not null)
        {
            _root.ActualThemeChanged -= OnThemeChanged;
            _root = null;
        }
        _controller?.RemoveSystemBackdropTarget(disconnectedTarget);
        _controller?.Dispose();
        _controller = null;
    }

    private void OnThemeChanged(FrameworkElement sender, object args) => UpdateTheme();

    // The acrylic's tint follows the app's light or dark theme.
    private void UpdateTheme()
    {
        if (_configuration is null)
        {
            return;
        }
        _configuration.Theme = _root?.ActualTheme switch
        {
            ElementTheme.Light => SystemBackdropTheme.Light,
            ElementTheme.Dark => SystemBackdropTheme.Dark,
            _ => SystemBackdropTheme.Default,
        };
    }
}
