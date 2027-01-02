# Tests

**Container.** The automated tests, run by CTest on every host preset. The
[Testing Strategy](../docs/topics/testing_strategy.md) explains the five
tiers and lists every suite.

| Folder | What |
| :-- | :-- |
| `unit/` | `vmxdeck_unit_tests`: GoogleTest suites for every library, with fakes such as `MockWireClient.h` (the mixer fakes come from `vmx::mock`; generic Embr Link/Boot/Panel suites live in Embr). `DeckPanel*Test.cpp` are a program of their own, `vmxdeck_front_panel_tests`, as only they need SDL2. `snapshots/` holds the drawings that tests compare with |
| `fuzz/` | LibFuzzer harnesses (`df01_decode`..`df17_app_core`) built in `host-fuzz`, plus `<name>_replay` targets that replay `tests/fuzz/corpus/<name>/` under `ctest -L fuzz-corpus` in every host preset |
| `bootloader/` | `vmxdeck_bootloader_tests`: VMX Deck's bootloader host integration tests (`DeckFirmwareUpdate`, `ClientHost::updateFirmware()`, USB identity; see [tests/bootloader](bootloader/README.md)) |
| `integration/` | Two-process tests in Python and Node: server and test client over TCP and pseudo-terminals, and browsers against `server --web` |
| `tools/` | Python tests of the repository's own tooling: `Tools.Changelog` (`tools/release/changelog.py`), `Tools.FirmwareTools` (`tools/firmware/full_image.py`, `install_bootloader.py` and `validate_images.py` wrappers over `embr.boot.*`) `Tools.ReleasePackage` (`tools/release/package.py`'s multi-board firmware assets and checks) and `Tools.Boards` (`tools/board/boards.py`'s board table, `board_pins.py`'s pins and the wiring diagrams drawn from them) |
| `wasm/` | The C libraries' tests compiled to WebAssembly, under Node (`web` preset) |
| `support/` | `WebSocketTestClient` for `WebListenerTest` (cross-platform PTY and socket test helpers come from Embr's `embr::sim_test_support`) |

```console
ctest --preset host-debug                               # also host-release, host-asan, host-tsan
python3 sim/renode/run_e2e.py --board <board>           # Tier 5: firmware in Renode (10 checks, any of 6 boards)
python3 sim/renode/run_bootloader_e2e.py --board <board> # Tier 5: bootloader & deck updates in Renode (E1-E14)
```
