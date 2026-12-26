## Downloads

| Platform | File | Notes |
| :-- | :-- | :-- |
| macOS 26 (Apple silicon) | `VMX-Deck-@VERSION@-macos.dmg` | Open it and drag VMX Deck to Applications. |
| Windows 10 (2004) and 11, x64 | `VMX-Deck-@VERSION@-windows-x64-setup.exe` | Installs for the current user; no administrator rights. `VMX-Deck-@VERSION@-windows-x64.zip` is the same app, portable. |
| Server (command line) | `vmxdeck-server-@VERSION@-{macos-arm64,windows-x64,linux-x64}` | VMX Deck for Linux: run `./server --install`. Elsewhere, the host without a desktop app; `server --help`. |
| Hardware deck firmware (all 6 boards) | `vmxdeck-firmware-@VERSION@-<tag>.embr` | Signed USB update packages for each supported board (`blackpill-f411`, `weact-g474`, `pico2-rp2350-arm`, `pico2-rp2350-riscv`, `esp32p4-pico`, `esp32s3-feather`). The desktop apps bundle all six and match your deck automatically by board ID; or run `server --update-firmware <file>`. |
| Hardware deck full images (one-time install) | `vmxdeck-firmware-@VERSION@-<tag>-full.{hex,uf2,bin}` | Bootloader + app combined for first-time flashing: `.hex` over SWD (`blackpill-f411`, `weact-g474`), `.uf2` over BOOTSEL USB (`pico2-rp2350-arm`, `pico2-rp2350-riscv`), or `.bin` via `esptool` (`esp32p4-pico`, `esp32s3-feather`). `….elf` holds debug symbols. |
| Software bill of materials | `vmxdeck-@VERSION@.spdx.json` | What is in each file: every library, with its version and licence (SPDX 2.3). |

### One-Time Bootloader Install

Every supported board runs the Embr USB bootloader so future updates go over
USB from the desktop apps with no debug probe. For a brand-new board (or a
Black Pill on v0.4.0 or earlier), install the matching `-full` image once:

- **STM32F411 Black Pill / STM32G474 WeAct (SWD):**
  `python3 tools/firmware/install_bootloader.py --mcu stm32f4|stm32g4 --image vmxdeck-firmware-@VERSION@-<tag>-full.hex`
- **Raspberry Pi Pico 2 ARM / RISC-V (BOOTSEL USB):**
  Hold BOOTSEL while plugging in and copy `vmxdeck-firmware-@VERSION@-pico2-rp2350-<isa>-full.uf2` onto the `RP2350` drive (or flash with `picotool`).
- **Waveshare ESP32-P4-Pico / Adafruit ESP32-S3 Feather (`esptool`):**
  `python3 tools/firmware/install_bootloader.py --mcu esp32p4|esp32s3 --image vmxdeck-firmware-@VERSION@-<tag>-full.bin --port <port>`

After that, updates come straight from the desktop apps. See
[Flashing](https://kohsh.github.io/vmx-deck/topic_hardware.html#flashing).

Checksums are in `SHA256SUMS`. Each file's build provenance can be checked
with `gh attestation verify <file> -R kohsh/vmx-deck`.

### Unsigned builds

These builds aren't signed with a Developer ID or Windows code-signing
certificate yet, so the first launch needs one extra step:

- **macOS:** open VMX Deck once, then System Settings > Privacy & Security >
  "Open Anyway". Or run `xattr -dr com.apple.quarantine "/Applications/VMX Deck.app"`.
- **Windows:** on "Windows protected your PC", choose More info > Run anyway.
