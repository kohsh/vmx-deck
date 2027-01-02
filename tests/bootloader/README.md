# Bootloader Tests

**Tests** (C++20, executable `vmxdeck_bootloader_tests`). VMX Deck's own
bootloader host integration tests:

- `BootloaderUsbIdentity`: the bootloader's USB strings avoid released-host
  matching and stay in sync with `usb_identity.h`
- `DeckFirmwareUpdateTest` / `DeckFirmwareUpdateNames`: VMX Deck's `VXD-` /
  `VXB-` identity and busy hint wired into
  [Embr Boot Update](https://github.com/kohsh/embr/blob/main/src/boot/update/README.md)'s
  `DeviceUpdater`, against the deck's board layout on Embr's simulated board
  (`embr::boot_sim`; `SimHelpers.h` gives it the deck's layout, board ID and
  app bodies)
- `ClientHostFirmwareUpdate` (D08): `ClientHost::updateFirmware()` pausing the
  serial source, updating the simulated deck, and resuming
- `PortListingTest` / `FirmwareUpdateCommandTest`
  (`FirmwareUpdateCommandTest.cpp`): `server --list-ports` (`PortListing.h`)
  and `server --update-firmware` (`FirmwareUpdateCommand.h`) with fake port
  discovery (no deck, one deck, two decks, explicit port) and against
  `embr::boot_sim` (whole update with stage and percentage progress text,
  unsigned-package consent prompt, refused bad-signature / wrong-board
  packages, a dropped link mid-write, and `TcpSimServer` over the default
  `StreamTransport`)

Generic Embr Boot image, protocol, boot-decision (B01-B12), update-flow
(H01-H17), power-cut (X01-X04), and `DeviceUpdater` host tests run in
[Embr's boot test suite](https://github.com/kohsh/embr/blob/main/src/boot/tests/README.md).

`keys/test_signing_seed.hex` is the test-only signing key, also trusted by
the test bootloader firmware. The Renode end-to-end test is
`sim/renode/run_bootloader_e2e.py --board <board>` across all six supported
boards.
