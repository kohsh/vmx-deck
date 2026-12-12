## Downloads

| Platform | File | Notes |
| :-- | :-- | :-- |
| macOS 26 (Apple silicon) | `VMX-Deck-@VERSION@-macos.dmg` | Open it and drag VMX Deck to Applications. |
| Windows 10 (2004) and 11, x64 | `VMX-Deck-@VERSION@-windows-x64-setup.exe` | Installs for the current user; no administrator rights. `VMX-Deck-@VERSION@-windows-x64.zip` is the same app, portable. |
| Server (command line) | `vmxdeck-server-@VERSION@-{macos-arm64,windows-x64,linux-x64}` | The host without a desktop app; `server --help`. |
| Hardware deck (Black Pill STM32F411) | `vmxdeck-firmware-@VERSION@-blackpill-f411.{elf,bin,hex}` | Flash with `python3 vmxdeck.py` or see [Flashing](https://kohsh.github.io/vmx-deck/topic_hardware.html). |

Checksums are in `SHA256SUMS`. Each file's build provenance can be checked
with `gh attestation verify <file> -R kohsh/vmx-deck`.

### Unsigned builds

These builds aren't signed with a Developer ID or Windows code-signing
certificate yet, so the first launch needs one extra step:

- **macOS:** open VMX Deck once, then System Settings > Privacy & Security >
  "Open Anyway". Or run `xattr -dr com.apple.quarantine "/Applications/VMX Deck.app"`.
- **Windows:** on "Windows protected your PC", choose More info > Run anyway.
