// The Add Device content: a pairing offer's QR code, its code and when it
// expires. Shown by Settings' dialog and the tray's Add Device window.

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Shapes;
using PairingOffer = VmxDeck.Kit.PairingOffer;

namespace VmxDeck.Mixer;

/// <summary>Builds the view of a pairing offer.</summary>
internal static class PairingCodeView
{
    /// <summary>The view of <paramref name="offer"/>, or a failure notice
    /// when there is none.</summary>
    public static FrameworkElement Build(PairingOffer? offer)
    {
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
        return content;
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
}
