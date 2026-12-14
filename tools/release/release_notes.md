## Downloads

| Platform | File | Notes |
| :-- | :-- | :-- |
| macOS 26 (Apple silicon) | `VMX-Deck-@VERSION@-macos.dmg` | Open it and drag VMX Deck to Applications. |
| Windows 10 (2004) and 11, x64 | `VMX-Deck-@VERSION@-windows-x64-setup.exe` | Installs for the current user; no administrator rights. `VMX-Deck-@VERSION@-windows-x64.zip` is the same app, portable. |
| Server (command line) | `vmxdeck-server-@VERSION@-{macos-arm64,windows-x64,linux-x64}` | The host without a desktop app; `server --help`. |
| Hardware deck (Black Pill STM32F411) | `vmxdeck-firmware-@VERSION@-blackpill-f411.embr` | The deck's firmware update. The apps carry it and offer **Update Firmware** to a deck running older firmware; Settings > Devices installs it or any other release on any deck with the bootloader; or `server --update-firmware <file>`. |
| | `vmxdeck-firmware-@VERSION@-blackpill-f411-full.hex` | The USB bootloader with this firmware installed, for the one-time install over SWD (below). `….elf` holds the symbols. |

### Decks on v0.4.0 or earlier: a one-time install

From this release the deck runs a USB bootloader, which installs firmware
updates over USB with no debug probe. A deck from v0.4.0 or earlier doesn't
have it yet, and moves over once, with a debug probe on its SWD header
(SWDIO, SWCLK, GND), such as the WeAct Mini Debugger:

```
python3 tools/firmware/install_bootloader.py --image vmxdeck-firmware-@VERSION@-blackpill-f411-full.hex
```

(from a checkout of the repository at this tag, with OpenOCD installed; add
`--probe stlink` for an ST-Link). After that, updates come from the apps.
See [Flashing](https://kohsh.github.io/vmx-deck/topic_hardware.html).

Checksums are in `SHA256SUMS`. Each file's build provenance can be checked
with `gh attestation verify <file> -R kohsh/vmx-deck`.

### Unsigned builds

These builds aren't signed with a Developer ID or Windows code-signing
certificate yet, so the first launch needs one extra step:

- **macOS:** open VMX Deck once, then System Settings > Privacy & Security >
  "Open Anyway". Or run `xattr -dr com.apple.quarantine "/Applications/VMX Deck.app"`.
- **Windows:** on "Windows protected your PC", choose More info > Run anyway.
