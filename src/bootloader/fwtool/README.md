# fwtool

**Container** (C++20, host executable `vmxdeck_fwtool`). The test host
over [Firmware Update](../firmware_update/README.md), printing `key=value`
lines for scripts:

- `keygen`, `pubkey`: Ed25519 signing keys (32-byte seed, hex)
- `pack`, `inspect`: build and check `.vxfw` packages
- `info`, `update`, `reboot`: talk to a bootloader on `--port` (`update --no-host-checks` sends what this computer would refuse, to
  test the deck's own checks)
  (a serial device or `tcp:HOST:PORT`)
- `enter`: the 1200-baud touch
