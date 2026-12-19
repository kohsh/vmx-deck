// Settings > Devices: the VMX Deck devices on USB, what each runs, and its
// firmware. A deck under its bootloader can always take the bundled
// firmware (an update, a reinstall or a downgrade) or another published
// release; a downgrade asks first. The same as the macOS app's Devices tab.

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using VmxDeck.Bridge;
using VmxDeck.Kit;

namespace VmxDeck.Mixer;

/// <summary>Fills Settings' Devices page from the model.</summary>
/// <param name="model">The decks and their firmware.</param>
/// <param name="panel">Where the page's content goes.</param>
internal sealed class DevicesPage(VmxDeckModel model, StackPanel panel)
{
    // Why the last install on a deck failed, by client ID; kept across
    // rebuilds of the page.
    private readonly Dictionary<ulong, string> _errors = [];
    private bool _downloading;

    /// <summary>Rebuilds the page; call when the clients, the firmware
    /// update or the release list change.</summary>
    public void Show()
    {
        panel.Children.Clear();
        if (model.FirmwareUpdate.Step != FirmwareUpdateStep.Idle)
        {
            panel.Children.Add(Title("Firmware Update"));
            panel.Children.Add(FirmwareUpdateView.Build(model.FirmwareUpdate));
        }
        var decks = model.Clients.Where(c => c.Kind == ClientKind.Serial).ToList();
        if (decks.Count == 0)
        {
            panel.Children.Add(Title("VMX Deck"));
            panel.Children.Add(new TextBlock { Text = "No VMX Deck is connected over USB.", Opacity = 0.7 });
        }
        foreach (var deck in decks)
        {
            AddDeck(deck);
        }
    }

    private void AddDeck(ClientInfo deck)
    {
        panel.Children.Add(Title(deck.UsbProduct.Length > 0 ? deck.UsbProduct : "VMX Deck"));
        var facts = new Grid { ColumnSpacing = 16, RowSpacing = 4 };
        facts.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
        facts.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
        AddFact(facts, "Board", deck.BoardName);
        AddFact(facts, "Serial number", OrDash(deck.UsbSerialNumber));
        AddFact(facts, "Port", OrDash(deck.Port));
        AddFact(facts, "Connection", deck.State switch
        {
            ClientState.Connected => "Connected",
            ClientState.LinkUp => "Linking",
            _ => "Waiting",
        });
        AddFact(facts, "Firmware", FirmwareText(deck));
        AddFact(facts, "Bootloader", deck.HasBootloader ? OrDash(deck.BootloaderVersion) : "None");
        panel.Children.Add(facts);

        if (deck.HasBootloader)
        {
            panel.Children.Add(Actions(deck));
        }
        else if (deck.State == ClientState.Connected)
        {
            panel.Children.Add(Hint(
                "This deck has no bootloader yet, so it can't take firmware over USB. "
                + "Install it once with a debug probe (see Flashing in the VMX Deck docs)."));
        }
        if (_errors.TryGetValue(deck.Id, out var error))
        {
            panel.Children.Add(new TextBlock
            {
                Text = error,
                TextWrapping = TextWrapping.Wrap,
                Foreground = (Brush)Application.Current.Resources["VmxDeckBadBrush"],
                Style = (Style)Application.Current.Resources["CaptionTextBlockStyle"],
            });
        }
    }

    // Install the bundled firmware, or pick a published release.
    private StackPanel Actions(ClientInfo deck)
    {
        var row = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 8, Margin = new Thickness(0, 6, 0, 0) };
        var enabled = deck.CanInstallFirmware && !_downloading;
        if (model.BundledFirmwareFor(deck) is { } bundled)
        {
            var install = new Button
            {
                Content = Label(deck, bundled.VersionCode, bundled.Version, bundled: true),
                IsEnabled = enabled && bundled.Fits(deck),
            };
            ToolTipService.SetToolTip(install, bundled.Fits(deck)
                ? "The firmware this app came with."
                : "The bundled firmware is for another board.");
            install.Click += async (_, _) =>
                await RequestAsync(deck, bundled.VersionCode, bundled.Version, release: null);
            row.Children.Add(install);
        }

        var flyout = new MenuFlyout();
        switch (model.FirmwareReleasesState)
        {
            case FirmwareReleasesState.NotLoaded or FirmwareReleasesState.Loading:
                flyout.Items.Add(new MenuFlyoutItem { Text = "Checking GitHub…", IsEnabled = false });
                break;
            case FirmwareReleasesState.Failed:
                flyout.Items.Add(new MenuFlyoutItem
                {
                    Text = $"Couldn't list the releases: {model.FirmwareReleasesError}",
                    IsEnabled = false,
                });
                var retry = new MenuFlyoutItem { Text = "Try Again" };
                retry.Click += async (_, _) => await model.LoadFirmwareReleasesAsync();
                flyout.Items.Add(retry);
                break;
            default:
                var releases = model.FirmwareReleasesFor(deck);
                if (releases.Count == 0)
                {
                    flyout.Items.Add(new MenuFlyoutItem
                    {
                        Text = "No other versions are published for this board.",
                        IsEnabled = false,
                    });
                }
                foreach (var release in releases)
                {
                    var item = new MenuFlyoutItem { Text = Label(deck, release.VersionCode, release.Version, bundled: false) };
                    item.Click += async (_, _) => await RequestAsync(deck, release.VersionCode, release.Version, release);
                    flyout.Items.Add(item);
                }
                break;
        }
        row.Children.Add(new DropDownButton { Content = "Other Versions", Flyout = flyout, IsEnabled = enabled });
        return row;
    }

    private static string Label(ClientInfo deck, uint versionCode, string version, bool bundled)
    {
        var suffix = bundled ? "" : "…";
        return FirmwarePackage.KindOfInstall(versionCode, deck) switch
        {
            FirmwareInstallKind.Update => $"Update to {version}{suffix}",
            FirmwareInstallKind.Reinstall => $"Reinstall {version}{suffix}",
            _ => $"Downgrade to {version}{suffix}",
        };
    }

    private async Task RequestAsync(ClientInfo deck, uint versionCode, string version, FirmwareRelease? release)
    {
        _errors.Remove(deck.Id);
        if (FirmwarePackage.KindOfInstall(versionCode, deck) == FirmwareInstallKind.Downgrade)
        {
            var confirm = new ContentDialog
            {
                Title = $"Downgrade this deck to firmware {version}?",
                Content = $"It runs {deck.FirmwareVersion}. The deck restarts into its bootloader, "
                          + "and you press its button to allow the update.",
                PrimaryButtonText = $"Downgrade to {version}",
                CloseButtonText = "Cancel",
                DefaultButton = ContentDialogButton.Close,
                XamlRoot = panel.XamlRoot,
            };
            if (await confirm.ShowAsync() != ContentDialogResult.Primary)
            {
                return;
            }
        }
        if (release is null)
        {
            if (!model.InstallBundledFirmware(deck))
            {
                _errors[deck.Id] = "The update couldn't start (another one may be running).";
            }
            Show();
            return;
        }
        _downloading = true;
        Show();
        try
        {
            await model.InstallReleaseAsync(release, deck);
        }
        catch (Exception e) when (e is HttpRequestException or TaskCanceledException or InvalidDataException
                                      or InvalidOperationException or IOException or UnauthorizedAccessException)
        {
            _errors[deck.Id] = e.Message;
        }
        finally
        {
            _downloading = false;
            Show();
        }
    }

    private static string FirmwareText(ClientInfo deck)
    {
        if (deck.FirmwareVersion.Length == 0)
        {
            return "—";
        }
        if (!deck.HasBootloader)
        {
            return deck.FirmwareVersion;
        }
        return deck.IsConfirmed ? deck.FirmwareVersion : $"{deck.FirmwareVersion} (on trial)";
    }

    private static void AddFact(Grid grid, string name, string value)
    {
        var row = grid.RowDefinitions.Count;
        grid.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
        var label = new TextBlock { Text = name, Opacity = 0.7 };
        var text = new TextBlock { Text = value, IsTextSelectionEnabled = true, TextWrapping = TextWrapping.Wrap };
        Grid.SetRow(label, row);
        Grid.SetRow(text, row);
        Grid.SetColumn(text, 1);
        grid.Children.Add(label);
        grid.Children.Add(text);
    }

    private static TextBlock Title(string text) => new()
    {
        Text = text,
        Style = (Style)Application.Current.Resources["BodyStrongTextBlockStyle"],
        Margin = new Thickness(0, 18, 0, 4),
    };

    private static TextBlock Hint(string text) => new()
    {
        Text = text,
        TextWrapping = TextWrapping.Wrap,
        Opacity = 0.7,
        Style = (Style)Application.Current.Resources["CaptionTextBlockStyle"],
    };

    private static string OrDash(string text) => text.Length > 0 ? text : "—";
}
