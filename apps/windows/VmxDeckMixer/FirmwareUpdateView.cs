// A deck firmware update in progress (or how the last one ended), shown in
// the flyout's Connections section and in Settings > Devices.

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using VmxDeck.Bridge;
using VmxDeck.Kit;

namespace VmxDeck.Mixer;

/// <summary>Builds the view of a firmware update.</summary>
internal static class FirmwareUpdateView
{
    /// <summary>The title, a progress bar while it runs, and what it is doing.</summary>
    public static StackPanel Build(FirmwareUpdateInfo update)
    {
        var caption = (Style)Application.Current.Resources["CaptionTextBlockStyle"];
        var panel = new StackPanel { Spacing = 2 };
        var title = update.IsRunning ? $"Firmware {update.Version}: {update.Percent}%" : $"Firmware {update.Version}";
        panel.Children.Add(new TextBlock { Text = title, Style = caption });
        if (update.IsRunning)
        {
            panel.Children.Add(new ProgressBar { Minimum = 0, Maximum = 100, Value = update.Percent });
        }
        var text = new TextBlock
        {
            Text = update.StepText,
            TextWrapping = TextWrapping.Wrap,
            Style = caption,
            Opacity = update.Step == FirmwareUpdateStep.Failed ? 1.0 : 0.7,
        };
        if (update.Step == FirmwareUpdateStep.Failed)
        {
            text.Foreground = (Brush)Application.Current.Resources["VmxDeckBadBrush"];
        }
        panel.Children.Add(text);
        return panel;
    }
}
