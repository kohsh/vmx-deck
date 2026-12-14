// A deck firmware update in progress (or how the last one ended), shown in
// the menu's Connections section and in Settings > Devices.

import SwiftUI
import VmxDeckKit

struct FirmwareUpdateRow: View {
    let update: FirmwareUpdateInfo

    var body: some View {
        VStack(alignment: .leading, spacing: 3) {
            HStack(spacing: 6) {
                Image(systemName: "arrow.down.circle").foregroundStyle(.secondary).frame(width: 16)
                Text("Firmware \(update.version)")
                Spacer()
                if update.isRunning {
                    Text("\(update.percent)%").foregroundStyle(.secondary).monospacedDigit()
                }
            }
            if update.isRunning {
                ProgressView(value: Double(update.percent), total: 100)
            }
            Text(update.stepText)
                .foregroundStyle(update.step == .failed ? .red : .secondary)
                .fixedSize(horizontal: false, vertical: true)
        }
    }
}
