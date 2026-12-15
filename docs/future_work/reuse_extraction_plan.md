# Reuse Extraction Plan: Generic Code into Embr and VMX

**Status:** proposed. Each milestone waits for a go-ahead.

## Goal

Move the deck's code that isn't specific to the deck into the two libraries
it builds on, so the next product starts with it:

- **[Embr](https://github.com/kohsh/embr)** becomes a library for
  general-purpose embedded development. It covers the device side (OS, HAL,
  drivers, boards, Embr Boot), and also the reusable parts of the host-side
  programs and tests that work with an embedded device: finding it, talking
  to it over a serial or network link, pairing with it, updating it, and
  emulating it.
- **[VMX](https://github.com/kohsh/vmx)** takes the mixer-level code the
  deck built on top of it: sharing one mixer, a UI-friendly view of it,
  remembering app volumes, and test doubles.

`vmx-deck` keeps what makes it the VMX Deck: its firmware app, its protocol
and UI, its host program and apps, its web mixer, and its tooling and docs.

This continues the [Embr framework plan](../agent_archive/embr_framework_plan.md),
which moved the firmware libraries and the bootloader. That plan left the
host-side libraries in the deck.

## Decisions

1. **Embr's scope** includes reusable host-side and test code, not only
   firmware (decided 2026-12-14).
2. **Tooling and docs stay in the deck:** the Doxygen theme and layout,
   `changelog.py`, the warnings CMake helpers, the CI workflows, the build
   graph, the media and packaging scripts, and the house style
   (`coding_style.md`, `documentation.md`, `AGENTS.md`). Copies in Embr and
   VMX are left as they are (decided 2026-12-14).
3. **The web transport stays in the deck:** `web_service` (`WebListener`,
   `WebSocketTransport`, `WebOriginPolicy`), `web_assets`,
   `tools/cmake/embed_files.cmake` and `tests/support/WebSocketTestClient`
   (decided 2026-12-14). They build on Embr's transport interface once it
   moves (milestone 3).

## What moves to VMX

These libraries include nothing from the deck but each other, and link only
`vmx::core`.

| Deck library | Lines | What it is | Depends on |
| :-- | --: | :-- | :-- |
| `mixer_mock`, and `tests/unit/FakeVmx.h` | ~400 + fakes | `MockVolumeMixer`: a synthetic mixer with animated devices and apps (behind `server --mock-mixer` and the apps' `--mock`); `FakeVmx.h`: deterministic in-memory fakes for unit tests | `vmx::core` |
| `mixer_host` | ~480 | `MixerHost`: one mixer shared by several observers; `PeakRateArbiter` and `PeakRateRequest` settle the mixer-wide peak-meter rate between them | `vmx::core` |
| `local_mixer` | ~1,860 | `LocalMixerObserver`: the apps' view of the mixer (full names, icons, float volumes) through a pull API and one change callback | `mixer_host` |
| `volume_memory` | ~900 | `AppVolumeMemory` and `AppVolumeStore`: remember each app's volume and put it back when it plays again (macOS otherwise forgets it) | `local_mixer`, `mixer_host` |

What changes in VMX:

- New targets beside `vmx::core`, each in VMX's install export
  (`vmxConfig.cmake.in`).
- The unit tests move with the code: `MockVolumeMixerTest`, `MixerHostTest`,
  `LocalMixerObserverTest`, `AppVolumeMemoryTest` and `AppVolumeStoreTest`.
- VMX's CI already runs Ubuntu, macOS and Windows, so the deck's Linux build
  stays covered.
- The FTXUI example can use `MockVolumeMixer` to run without audio
  permissions.
- Documentation, in VMX's style: the public pages for the new headers, and
  an architecture section for sharing a mixer.

What changes in the deck: it links `vmx::…` instead of `vmxdeck::mixer_*`,
`vmxdeck::local_mixer` and `vmxdeck::volume_memory`, and deletes them. The
deck's tests that use `FakeVmx.h` (`ClientHostTest`, `ServerSessionTest`,
`ClientModelTest` and others) include it from VMX. `app-volumes.txt` keeps
its format and location, so a user's remembered volumes survive.

## What moves to Embr

### Host link (new part: `link`)

`server_transport` doesn't depend on the deck's protocol; only its secure
transports use `client_auth` and `secure_channel`, which move too.

| Proposed module | From the deck | What it is |
| :-- | :-- | :-- |
| `embr::link_transport` | `ITransport`, `InMemoryTransport`, `OrderedSender`, `TcpListener`, `TcpClientTransport`, `TcpServerTransport`, `TcpConnectionTransport`, `TcpStreamSession` | Byte streams for host programs on Asio behind one interface, plus an in-memory pair for tests |
| `embr::link_serial` | `SerialTransport`, `SerialEnumerator` (macOS, Windows, Linux), `SerialPortControl`, `SerialPortWatcher`, `SerialDiscovery`, `SerialTouch` | Serial ports: listing them with their USB strings, watching them come and go, picking the device's port by a score, and the 1200-baud touch |
| `embr::link_secure` | `secure_channel` (C11), `SecureLink`, `SecureHostTransport`, `SecureClientTransport` | The encrypted channel (X25519 and XChaCha20-Poly1305 on Monocypher) and the transports that wrap another transport in it |
| `embr::link_pairing` | `client_auth` (`PairingStore`, `HostKey`, `PairingTypes`, `Sha256`, `SecureRandom`, `Hex`) | Six-digit pairing codes, access tokens, the host key, and the token store |

Changes on the way:

- **The product's identity becomes data.** `SerialDiscovery`'s port score
  takes a table the product supplies: USB manufacturer, product and serial
  prefix (today `wire_protocol/usb_identity.h`). The same goes for the
  bootloader's identity. The deck keeps its strings and passes them in.
- **One serial stack.** Embr Boot's updater has its own serial stream and
  touch (`embr::boot_update`'s `StreamTransport`, `touch1200`). It moves
  onto `embr::link_serial`, and `embr_boot_tool` can find a device by its
  identity instead of needing `--port`.
- **`client_auth`'s one tie to the deck.** `PairingTypes.h` takes its token
  size from `VMXDECK_TOKEN_SIZE` in the deck's message header. The size
  becomes Embr's constant, and the deck's header checks that the two agree.
- **The web mixer's wasm build** links `secure_channel`, so
  `embr::link_secure`'s C part must build with Emscripten. The deck's `web`
  preset already builds Embr code.
- **The deck's web transport** (decision 3) implements
  `embr::link_transport`'s `ITransport` from here on.

The tests move with the code: `TransportTest`, `TcpListenerTest`,
`SerialPortWatcherTest`, `SecureChannelTest`, `ClientAuthTest`, and the
helpers `tests/unit/EndpointRecorder.h` and `InMemoryTransport`.

### Graphics (new part: `gfx`)

`client_core/gfx.c` and `font5x7.c` draw RGB565 into a strip
(`vmxDeckGfxBeginStrip`, rectangles, rounded rectangles, text, VU bars).
They include nothing from the deck. As `embr::gfx_core`, they pair with
`embr::drv_st7789`, which flushes each finished strip to the panel. They build for firmware, host and
wasm, as `client_core` does today. The deck's `client_ui` keeps its layout
and widgets.

### Test support (`embr::sim_test_support`)

- A golden-frame helper: render a screen to PPM and compare it with a file
  in the repository, with a switch to rewrite the file. It's taken from
  `ClientUiGoldenTest`, and the deck's test then uses it.
- The panel simulator: `client_front_panel_sim` (about 2,800 lines) already
  sits on `embr::sim_panel`. Review which of its window, layout and knob
  code is generic, and move that into `embr::sim_panel`. The deck keeps its
  panel art and the USB sidebar.

### Firmware release catalog (`embr::boot_update`)

The apps find firmware on GitHub Releases with the same rules written twice
(`FirmwareReleases.swift` and `FirmwareReleases.cs`, about 150 lines each):
the asset name `<product>-firmware-<version>-<board>.embr`, `SHA256SUMS`,
skipping drafts and prereleases, and version order. The rules move into C++
in `embr::boot_update` (`ReleaseCatalog`: parse a release list, pick the
assets for a board, check a download against `SHA256SUMS`). `AppCore`
exposes it, and the apps only download. The deck supplies its product name
and board tags (`host_service/BoardCatalog`).

## What stays in the deck

- The firmware app (`client`), `client_core` (state, protocol engine, UI
  layout) and `wire_protocol`'s messages.
- `server`, `server_test_client`, `host_service` (`ClientHost`, `BoardCatalog`)
  and `app_core`.
- The web mixer (`web_client`, `web_service`, `web_assets`).
- The apps, and their build and signing scripts.
- All tooling, CI and docs (decision 2).

## Milestones

Each milestone is one PR in the library (with its own release) and one PR
in the deck that pins the release and deletes the moved code. Both get a
full gate, CI green, and docs updated in the same PR. Code moves with its
tests; there are no compatibility shims. In Embr, every new module starts
at 1.0.0 with `@since` on its symbols, and the release bumps Embr's minor
version.

| # | Where | Work |
| :-- | :-- | :-- |
| 1 | VMX | `mixer_mock` and `FakeVmx.h` as VMX's test doubles. Smallest, and VMX's own tests and example can use them at once |
| 2 | VMX | `mixer_host`, `local_mixer`, `volume_memory` |
| 3 | Embr | `link_transport` and `link_serial`, the product identity table, and `boot_update` and `embr_boot_tool` on them. The deck's `web_service` moves onto `ITransport` from Embr |
| 4 | Embr | `link_secure` (with its wasm build) and `link_pairing` |
| 5 | Embr | `gfx_core` and the golden-frame helper |
| 6 | Embr | `ReleaseCatalog`, then `AppCore`, then both apps |
| 7 | Embr | The panel simulator review |

The deck's build graph (`docs/build_dependency_graph.svg`), the components
in `src/README.md`, `testing_strategy.md` and `build_architecture.md` change
with each deck PR.

## Open decisions

Ask one at a time, as each milestone reaches it:

1. VMX's target names and namespaces for the moved libraries (for example
   `vmx::testing`, `vmx::host`), and whether they get one target or four.
2. Embr's part and module names above (`link_*`, `gfx_core`), which are
   proposals.
3. Whether Embr's `link_*` modules sit behind an option (like
   `EMBR_WITH_BOOT`), since they bring Asio to consumers that only want
   firmware.
4. Whether `ReleaseCatalog` assumes GitHub Releases, or takes any release
   list in a small JSON shape that a GitHub adapter produces.
