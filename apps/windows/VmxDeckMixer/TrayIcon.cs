// The notification-area icon: click toggles the flyout, right-click offers
// Open, Settings and Quit.

using System.ComponentModel;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Runtime.InteropServices;
using H.NotifyIcon;
using H.NotifyIcon.Core;
using Microsoft.UI.Xaml.Controls;
using Microsoft.Win32;
using VmxDeck.Bridge;
using VmxDeck.Kit;

namespace VmxDeck.Mixer;

/// <summary>The tray icon (H.NotifyIcon): three mixer faders, with a status dot
/// while a VMX Deck device or network client is connected, as in the macOS
/// menu bar; in the taskbar's light or dark theme.</summary>
/// <remarks>The faders are drawn here as rectangles on whole pixels, at the
/// size the notification area shows (16 px at 100 % scaling, more at higher
/// scaling), so they stay sharp. A font glyph, or a larger image that Windows
/// shrinks, comes out blurred at that size.</remarks>
internal sealed class TrayIcon : IDisposable
{
    private const int SmallIconMetric = 49; // SM_CXSMICON

    // The design, on a 16-unit grid scaled to the icon: each fader is a
    // one-unit track from 1 to 15 with a 3 x 5 knob; the knobs sit at
    // different heights, like a mix.
    private const double Grid = 16;
    private static readonly double[] s_trackX = [3, 8, 13];
    private static readonly double[] s_knobTop = [8, 2, 6];
    private const double KnobWidth = 3;
    private const double KnobHeight = 5;

    // The status dot, top right, with a clear unit around it so it stands
    // apart from the right fader's track (whose knob sits below it).
    private const double DotLeft = 11;
    private const double DotSize = 5;
    private const double DotRing = 1;

    private readonly VmxDeckModel _model;
    private readonly Color _color;
    private readonly TaskbarIcon _icon;
    private Icon _image;
    private bool _connected;

    public TrayIcon(VmxDeckModel model, Action toggle, Action open, Action settings, Action quit)
    {
        _model = model;
        _color = TaskbarIsLight() ? Color.Black : Color.White;
        _connected = IsConnected(model);
        _image = DrawIcon(_color, _connected);

        var menu = new MenuFlyout();
        menu.Items.Add(Item("Open VMX Deck", open));
        menu.Items.Add(Item("Settings…", settings));
        menu.Items.Add(new MenuFlyoutSeparator());
        menu.Items.Add(Item("Quit", quit));

        _icon = new TaskbarIcon
        {
            ToolTipText = "VMX Deck",
            Icon = _image,
            ContextMenuMode = ContextMenuMode.PopupMenu,
            ContextFlyout = menu,
            NoLeftClickDelay = true,
            LeftClickCommand = new Command(toggle),
        };
        _icon.ForceCreate(enablesEfficiencyMode: false);
        _model.PropertyChanged += OnModelChanged;
    }

    public void Dispose()
    {
        _model.PropertyChanged -= OnModelChanged;
        _icon.Dispose();
        _image.Dispose();
    }

    private static MenuFlyoutItem Item(string text, Action action) =>
        new() { Text = text, Command = new Command(action) };

    private static bool IsConnected(VmxDeckModel model) =>
        model.Clients.Any(c => c.State == ClientState.Connected);

    /// <summary>Shows or hides the status dot as clients come and go.</summary>
    private void OnModelChanged(object? sender, PropertyChangedEventArgs e)
    {
        if (e.PropertyName != nameof(VmxDeckModel.Clients))
        {
            return;
        }
        var connected = IsConnected(_model);
        if (connected == _connected)
        {
            return;
        }
        _connected = connected;
        var old = _image;
        _image = DrawIcon(_color, connected);
        _icon.Icon = _image;
        _icon.ToolTipText = connected ? "VMX Deck, connected" : "VMX Deck";
        old.Dispose();
    }

    /// <summary>The faders in <paramref name="color"/>, at the notification
    /// area's icon size for the system DPI.</summary>
    private static Icon DrawIcon(Color color, bool connected)
    {
        var size = GetSystemMetricsForDpi(SmallIconMetric, GetDpiForSystem());
        var scale = size / Grid;
        int Px(double units) => (int)Math.Round(units * scale);

        using var bitmap = new Bitmap(size, size);
        using (var graphics = Graphics.FromImage(bitmap))
        using (var brush = new SolidBrush(color))
        {
            for (var i = 0; i < s_trackX.Length; i++)
            {
                var x = s_trackX[i];
                var trackLeft = Px(x);
                graphics.FillRectangle(brush, trackLeft, Px(1), Math.Max(1, Px(x + 1) - trackLeft), Px(15) - Px(1));
                var knob = Rectangle.FromLTRB(
                    Px(x + 0.5 - (KnobWidth / 2)), Px(s_knobTop[i]),
                    Px(x + 0.5 + (KnobWidth / 2)), Px(s_knobTop[i] + KnobHeight));
                graphics.FillRectangle(brush, knob);
                RoundCorners(bitmap, knob);
            }

            if (connected)
            {
                var dot = Rectangle.FromLTRB(Px(DotLeft), 0, size, Px(DotSize));
                graphics.CompositingMode = CompositingMode.SourceCopy;
                using (var clear = new SolidBrush(Color.Transparent))
                {
                    graphics.FillRectangle(clear, Rectangle.FromLTRB(Px(DotLeft - DotRing), 0, size, Px(DotSize + DotRing)));
                }
                graphics.CompositingMode = CompositingMode.SourceOver;
                if (dot.Width >= 7)
                {
                    graphics.SmoothingMode = SmoothingMode.AntiAlias;
                    graphics.FillEllipse(brush, dot);
                    graphics.SmoothingMode = SmoothingMode.None;
                }
                else
                {
                    // Too small for a smooth circle: a square with its corners off.
                    graphics.FillRectangle(brush, dot);
                    RoundCorners(bitmap, dot);
                }
            }
        }

        var handle = bitmap.GetHicon();
        try
        {
            using var borrowed = Icon.FromHandle(handle);
            return (Icon)borrowed.Clone();
        }
        finally
        {
            _ = DestroyIcon(handle);
        }
    }

    /// <summary>Clears the corner pixels of <paramref name="rect"/>, which reads
    /// as rounded at this size.</summary>
    private static void RoundCorners(Bitmap bitmap, Rectangle rect)
    {
        if (rect.Width < 3 || rect.Height < 3)
        {
            return;
        }
        foreach (var (x, y) in new[] { (rect.Left, rect.Top), (rect.Right - 1, rect.Top), (rect.Left, rect.Bottom - 1), (rect.Right - 1, rect.Bottom - 1) })
        {
            bitmap.SetPixel(x, y, Color.Transparent);
        }
    }

    /// <summary>True when the taskbar uses the light theme (Windows 10 1903
    /// and later; the taskbar is dark otherwise).</summary>
    private static bool TaskbarIsLight()
    {
        using var key = Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize");
        return key?.GetValue("SystemUsesLightTheme") is int light && light != 0;
    }

    [DllImport("user32.dll")]
    private static extern int GetSystemMetricsForDpi(int index, uint dpi);

    [DllImport("user32.dll")]
    private static extern uint GetDpiForSystem();

    [DllImport("user32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool DestroyIcon(nint handle);

    /// <summary>An always-enabled command.</summary>
    private sealed class Command(Action action) : System.Windows.Input.ICommand
    {
        public event EventHandler? CanExecuteChanged { add { } remove { } }

        public bool CanExecute(object? parameter) => true;

        public void Execute(object? parameter) => action();
    }
}
