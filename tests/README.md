# Tests

**Container.** The automated tests, run by CTest on every host preset. The
[Testing Strategy](../docs/topics/testing_strategy.md) explains the five
tiers and lists every suite.

| Folder | What |
| :-- | :-- |
| `unit/` | `vmxdeck_unit_tests`: GoogleTest suites for every library, with fakes such as `MockWireClient.h` (the mixer fakes come from `vmx::mock`) |
| `integration/` | Two-process tests in Python and Node: server and test client over TCP and pseudo-terminals, and browsers against `server --web` |
| `tools/` | Python tests of the repository's own tooling: the `CHANGELOG.md` upkeep in `tools/release/changelog.py` (`Tools.Changelog`) |
| `wasm/` | The C libraries' tests compiled to WebAssembly, under Node (`web` preset) |
| `support/` | Test helpers with per-platform files (pseudo-terminals, sockets, a WebSocket client) |

```console
ctest --preset host-debug      # also host-release, host-asan, host-tsan
python3 sim/renode/run_e2e.py  # Tier 5: the firmware in Renode
```
