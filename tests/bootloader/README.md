# Bootloader Tests

**Tests** (C++20, executable `vmxdeck_bootloader_tests`). The bootloader's host
tests:

- `FirmwareImageTest`, `BootloaderProtocolTest`: the shared formats
- `BootDecisionTest` (B01-B12), `UpdateFlowTest` (H01-H15): the
  [Embr Boot Core](https://github.com/kohsh/embr/blob/main/src/boot/core/README.md) and
  [Embr Boot Update](https://github.com/kohsh/embr/blob/main/src/boot/update/README.md) on a
  simulated device (`sim/SimDevice`) whose flash (`sim/FakeFlash`) only
  clears bits, takes time to erase and can lose power at any operation
- `PowerCutTest` (X01-X04): a power cut at every flash operation of an
  update; the device must stay safe and converge
- `StreamTransportTest` (H16-H17): an update over TCP

`keys/test_signing_seed.hex` is the test-only signing key, also trusted by
the test bootloader firmware. The Renode end-to-end test is
`sim/renode/run_bootloader_e2e.py`.
