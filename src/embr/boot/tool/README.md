# Embr Boot Tool

**Container** (C++20, host executable `embr_boot_tool`). The test host
over [Embr Boot Update](../update/README.md), printing `key=value`
lines for scripts:

- `keygen`, `pubkey`: Ed25519 signing keys (32-byte seed, hex)
- `pack`, `inspect`: build and check `.embr` packages
- `info`, `update`, `reboot`: talk to a bootloader on `--port` (`update --no-host-checks` sends what this computer would refuse, to
  test the device's own checks)
  (a serial device or `tcp:HOST:PORT`)
- `enter`: the 1200-baud touch
