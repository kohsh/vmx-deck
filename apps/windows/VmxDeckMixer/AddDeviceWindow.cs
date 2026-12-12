// Add Device from the tray flyout, without opening Settings: the pairing
// code and its QR code in a small window of their own.

using System.ComponentModel;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using VmxDeck.Kit;

namespace VmxDeck.Mixer;

/// <summary>A window showing a new pairing code; it closes once a device
/// pairs, and withdraws the code when closed.</summary>
internal sealed class AddDeviceWindow : Window
{
    private readonly VmxDeckModel _model;
    private readonly int _pairedAtStart;

    /// <summary>Offers a pairing code from <paramref name="model"/>.</summary>
    public AddDeviceWindow(VmxDeckModel model)
    {
        _model = model;
        _pairedAtStart = model.PairedClients.Count;
        Title = "Add Device";
        AppWindow.SetIcon(System.IO.Path.Combine(AppContext.BaseDirectory, "Assets", "AppIcon.ico"));

        var done = new Button
        {
            Content = "Done",
            HorizontalAlignment = HorizontalAlignment.Center,
            Style = (Style)Application.Current.Resources["AccentButtonStyle"],
        };
        done.Click += (_, _) => Close();
        var root = new StackPanel { Spacing = 16, Padding = new Thickness(24) };
        root.Children.Add(new TextBlock
        {
            Text = "Add Device",
            HorizontalAlignment = HorizontalAlignment.Center,
            Style = (Style)Application.Current.Resources["SubtitleTextBlockStyle"],
        });
        root.Children.Add(PairingCodeView.Build(model.BeginPairing()));
        root.Children.Add(done);
        Content = root;

        WindowChrome.ApplyBackdrop(this, root, BackdropKind.Window);
        var scale = WindowChrome.Scale(this);
        AppWindow.Resize(new Windows.Graphics.SizeInt32((int)(380 * scale), (int)(500 * scale)));

        _model.PropertyChanged += OnModelChanged;
        Closed += (_, _) =>
        {
            _model.PropertyChanged -= OnModelChanged;
            _model.CancelPairing();
        };
    }

    private void OnModelChanged(object? sender, PropertyChangedEventArgs e)
    {
        if (e.PropertyName is nameof(VmxDeckModel.PairedClients) && _model.PairedClients.Count > _pairedAtStart)
        {
            Close(); // Paired: done.
        }
    }
}
