// The settings window: launch at login, the serial port, network clients,
// the web mixer and paired devices. Every change is saved and applied at once.

using System.ComponentModel;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Shapes;
using VmxDeck.Bridge;
using VmxDeck.Kit;
using PairedClient = VmxDeck.Kit.PairedClient;
using PairingOffer = VmxDeck.Kit.PairingOffer;

namespace VmxDeck.Mixer;

/// <summary>The app's settings, the same as the macOS app's.</summary>
public sealed partial class SettingsWindow : Window
{
    private readonly VmxDeckModel _model;
    private readonly SettingsStore _store;
    private readonly LaunchAtLogin _launch;
    // True until loaded: controls raise change events while being built.
    private bool _loading = true;

    /// <summary>Shows <paramref name="store"/>'s settings, applying changes
    /// to <paramref name="model"/>.</summary>
    public SettingsWindow(VmxDeckModel model, SettingsStore store, LaunchAtLogin launch)
    {
        InitializeComponent();
        AppWindow.SetIcon(System.IO.Path.Combine(System.AppContext.BaseDirectory, "Assets", "AppIcon.ico"));
        _model = model;
        _store = store;
        _launch = launch;

        WindowChrome.ApplyBackdrop(this, Root, BackdropKind.Window);
        var scale = WindowChrome.Scale(this);
        AppWindow.Resize(new Windows.Graphics.SizeInt32((int)(520 * scale), (int)(600 * scale)));

        Load();
        _model.PropertyChanged += OnModelChanged;
        Closed += (_, _) => _model.PropertyChanged -= OnModelChanged;
        ShowWebStatus();
        ShowPairedClients();
    }

    /// <summary>The window's content, for snapshots.</summary>
    public FrameworkElement SnapshotRoot => Root;

    /// <summary>Shows the tab named <paramref name="tag"/> ("General",
    /// "Network" or "Pairing").</summary>
    public void ShowTab(string tag)
    {
        foreach (var item in Tabs.Items)
        {
            item.IsSelected = (item.Tag as string) == tag;
        }
    }

    private void OnTabChanged(SelectorBar sender, SelectorBarSelectionChangedEventArgs args)
    {
        var tag = sender.SelectedItem?.Tag as string ?? "General";
        GeneralPage.Visibility = tag == "General" ? Visibility.Visible : Visibility.Collapsed;
        NetworkPage.Visibility = tag == "Network" ? Visibility.Visible : Visibility.Collapsed;
        PairingPage.Visibility = tag == "Pairing" ? Visibility.Visible : Visibility.Collapsed;
    }

    private void Load()
    {
        _loading = true;
        var s = _store.Settings;
        LaunchAtLoginSwitch.IsOn = _launch.IsEnabled;
        SerialSwitch.IsOn = s.SerialEnabled;
        SerialPortBox.Text = s.SerialPort;
        TcpSwitch.IsOn = s.TcpEnabled;
        Select(TcpReach, s.TcpBindHost);
        TcpPortBox.Value = s.TcpPort;
        MaxClientsBox.Value = s.MaxTcpClients;
        WebSwitch.IsOn = s.WebEnabled;
        Select(WebReach, s.WebBindHost);
        WebPortBox.Value = s.WebPort;
        RequirePairingSwitch.IsOn = s.RequirePairing;
        ShowEnabled();
        _loading = false;
    }

    private static void Select(ComboBox box, string bindHost) =>
        box.SelectedItem = box.Items.OfType<ComboBoxItem>()
            .FirstOrDefault(i => (string)i.Tag == bindHost) ?? box.Items[0];

    private static string Selected(ComboBox box) =>
        (box.SelectedItem as ComboBoxItem)?.Tag as string ?? HostSettings.Loopback;

    private static ushort Port(NumberBox box, ushort fallback) =>
        double.IsNaN(box.Value) ? fallback : (ushort)Math.Clamp(box.Value, 0, 65535);

    private void ShowEnabled()
    {
        SerialPortBox.IsEnabled = SerialSwitch.IsOn;
        TcpReach.IsEnabled = TcpPortBox.IsEnabled = MaxClientsBox.IsEnabled = TcpSwitch.IsOn;
        WebReach.IsEnabled = WebPortBox.IsEnabled = WebSwitch.IsOn;
        AddDeviceButton.IsEnabled = RequirePairingSwitch.IsOn;
        PairingHint.Text = RequirePairingSwitch.IsOn
            ? "Phones, tablets and computers on the network connect only after pairing. Apps on this PC never need to."
            : "Anyone who can reach this PC can connect and change volumes. Turn this off only on networks you trust.";
    }

    private void Save()
    {
        if (_loading)
        {
            return;
        }
        var old = _store.Settings;
        var next = old with
        {
            SerialEnabled = SerialSwitch.IsOn,
            SerialPort = SerialPortBox.Text.Trim(),
            TcpEnabled = TcpSwitch.IsOn,
            TcpBindHost = Selected(TcpReach),
            TcpPort = Port(TcpPortBox, old.TcpPort),
            MaxTcpClients = double.IsNaN(MaxClientsBox.Value) ? old.MaxTcpClients : (uint)Math.Clamp(MaxClientsBox.Value, 1, 64),
            WebEnabled = WebSwitch.IsOn,
            WebBindHost = Selected(WebReach),
            WebPort = Port(WebPortBox, old.WebPort),
            RequirePairing = RequirePairingSwitch.IsOn,
        };
        ShowEnabled();
        if (next == old)
        {
            return;
        }
        _store.Settings = next;
        _model.Apply(next);
    }

    private void OnChanged(object sender, RoutedEventArgs e) => Save();

    private void OnSelectionChanged(object sender, SelectionChangedEventArgs e) => Save();

    private void OnNumberChanged(NumberBox sender, NumberBoxValueChangedEventArgs args) => Save();

    private void OnLaunchAtLoginToggled(object sender, RoutedEventArgs e)
    {
        if (_loading)
        {
            return;
        }
        var exe = Environment.ProcessPath ?? "";
        if (!_launch.Set(LaunchAtLoginSwitch.IsOn, exe))
        {
            _loading = true;
            LaunchAtLoginSwitch.IsOn = _launch.IsEnabled;
            _loading = false;
        }
    }

    private void OnModelChanged(object? sender, PropertyChangedEventArgs e)
    {
        if (e.PropertyName is nameof(VmxDeckModel.Web) or nameof(VmxDeckModel.Tcp) or nameof(VmxDeckModel.LastError))
        {
            ShowWebStatus();
        }
        if (e.PropertyName is nameof(VmxDeckModel.PairedClients))
        {
            ShowPairedClients();
            _pairingDialog?.Hide(); // Paired: done.
        }
    }

    private ContentDialog? _pairingDialog;

    private void ShowPairedClients()
    {
        PairedList.Children.Clear();
        if (_model.PairedClients.Count == 0)
        {
            PairedList.Children.Add(new TextBlock { Text = "No paired devices", Opacity = 0.7 });
        }
        foreach (var client in _model.PairedClients)
        {
            var row = new Grid { ColumnSpacing = 12 };
            row.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
            row.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
            var text = new StackPanel();
            text.Children.Add(new TextBlock { Text = client.Name });
            text.Children.Add(new TextBlock
            {
                Text = $"Last connected {client.LastSeen.LocalDateTime:g}",
                Style = (Style)Application.Current.Resources["CaptionTextBlockStyle"],
                Opacity = 0.7,
            });
            var revoke = new Button { Content = "Revoke", VerticalAlignment = VerticalAlignment.Center };
            revoke.Click += (_, _) => _model.Revoke(client);
            Grid.SetColumn(revoke, 1);
            row.Children.Add(text);
            row.Children.Add(revoke);
            PairedList.Children.Add(row);
        }
    }

    private async void OnAddDevice(object sender, RoutedEventArgs e)
    {
        var offer = _model.BeginPairing();
        var content = new StackPanel { Spacing = 12, HorizontalAlignment = HorizontalAlignment.Center };
        if (offer is null)
        {
            content.Children.Add(new TextBlock { Text = "Could not make a pairing code." });
        }
        else
        {
            if (offer.QrSize > 0)
            {
                content.Children.Add(QrCode(offer, 200));
            }
            content.Children.Add(new TextBlock
            {
                Text = offer.QrSize > 0
                    ? "Scan with the phone's camera, or open the web mixer and enter:"
                    : "On the device, enter this code when VMX Deck asks for it:",
                TextWrapping = TextWrapping.Wrap,
                TextAlignment = TextAlignment.Center,
                Opacity = 0.7,
            });
            content.Children.Add(new TextBlock
            {
                Text = $"{offer.Code[..3]} {offer.Code[3..]}",
                FontSize = 40,
                FontFamily = new FontFamily("Consolas"),
                HorizontalAlignment = HorizontalAlignment.Center,
                IsTextSelectionEnabled = true,
            });
            content.Children.Add(new TextBlock
            {
                Text = $"Expires at {offer.ExpiresAt.LocalDateTime:t}",
                HorizontalAlignment = HorizontalAlignment.Center,
                Opacity = 0.7,
            });
        }
        _pairingDialog = new ContentDialog
        {
            Title = "Add Device",
            Content = content,
            CloseButtonText = "Done",
            DefaultButton = ContentDialogButton.Close,
            XamlRoot = Root.XamlRoot,
        };
        try
        {
            await _pairingDialog.ShowAsync();
        }
        finally
        {
            _pairingDialog = null;
            _model.CancelPairing();
        }
    }

    /// <summary>A pairing offer's QR code, with its quiet zone, <paramref name="size"/> pixels square.</summary>
    private static FrameworkElement QrCode(PairingOffer offer, double size)
    {
        const int quiet = 4;
        var cell = size / (offer.QrSize + 2 * quiet);
        var canvas = new Canvas { Width = size, Height = size, Background = new SolidColorBrush(Microsoft.UI.Colors.White) };
        var dark = new SolidColorBrush(Microsoft.UI.Colors.Black);
        for (var row = 0; row < offer.QrSize; row++)
        {
            for (var column = 0; column < offer.QrSize; column++)
            {
                if (!offer.IsDark(row, column))
                {
                    continue;
                }
                var module = new Rectangle { Width = cell + 0.5, Height = cell + 0.5, Fill = dark };
                Canvas.SetLeft(module, (column + quiet) * cell);
                Canvas.SetTop(module, (row + quiet) * cell);
                canvas.Children.Add(module);
            }
        }
        canvas.SetValue(Microsoft.UI.Xaml.Automation.AutomationProperties.NameProperty, "Pairing QR code");
        return canvas;
    }

    // The web mixer's URLs (as links) while it listens, and any source error.
    private void ShowWebStatus()
    {
        WebLinks.Children.Clear();
        if (_model.Web.State == NetworkSourceState.Listening)
        {
            foreach (var url in LocalNetwork.WebMixerUrls(_model.Web.Endpoint, LocalNetwork.Ipv4Addresses()))
            {
                WebLinks.Children.Add(new HyperlinkButton { Content = url, NavigateUri = new Uri(url), Padding = new Thickness(0, 4, 0, 4) });
            }
        }
        var errors = new[] { _model.Tcp, _model.Web }
            .Where(s => s.State == NetworkSourceState.Error && s.Error.Length > 0)
            .Select(s => s.Error)
            .ToList();
        ErrorText.Text = string.Join("\n", errors);
        ErrorText.Visibility = errors.Count > 0 ? Visibility.Visible : Visibility.Collapsed;
    }
}
