// A full-width panel row that highlights under the pointer, like the items
// of the system's own menu bar extras (Wi-Fi, Bluetooth).

import SwiftUI

/// A button drawn as a menu row: its title, an optional shortcut on the
/// right, and a rounded highlight behind the whole row while hovered or
/// pressed.
struct MenuRowButtonStyle: ButtonStyle {
    /// Shown dimmed at the trailing edge, e.g. "⌘Q".
    var shortcut: String = ""

    func makeBody(configuration: Configuration) -> some View {
        MenuRow(configuration: configuration, shortcut: shortcut)
    }

    private struct MenuRow: View {
        let configuration: ButtonStyleConfiguration
        let shortcut: String
        @State private var isHovered = false
        @Environment(\.isEnabled) private var isEnabled
        @Environment(\.colorScheme) private var colorScheme

        /// As strong as the system's menu highlight: about 13% white over
        /// a dark panel, 10% black over a light one (darker while pressed).
        private var highlight: Color {
            let dark = colorScheme == .dark
            let base = dark ? 0.13 : 0.10
            let opacity = configuration.isPressed ? base + 0.08 : base
            return (dark ? Color.white : Color.black).opacity(opacity)
        }

        var body: some View {
            HStack {
                configuration.label
                Spacer(minLength: 12)
                if !shortcut.isEmpty {
                    Text(shortcut).foregroundStyle(.secondary)
                }
            }
            .foregroundStyle(isEnabled ? .primary : .tertiary)
            .padding(.horizontal, 8)
            .padding(.vertical, 6)
            .frame(maxWidth: .infinity, alignment: .leading)
            .contentShape(.rect)
            .background {
                RoundedRectangle(cornerRadius: 8, style: .continuous)
                    .fill(highlight)
                    .opacity(isEnabled && (isHovered || configuration.isPressed) ? 1 : 0)
            }
            .onHover { isHovered = $0 }
        }
    }
}
