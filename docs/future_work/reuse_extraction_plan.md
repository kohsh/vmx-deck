# Reuse Extraction Plan: Generic Code into Embr and VMX

**Status:** in progress. Milestones 1 (VMX 0.4.0), 2 (VMX 0.5.0), 3
(Embr 1.4.0) and 4 (Embr 1.5.0) are done; each later milestone waits for a
go-ahead.

## Goal

Move the deck's code that isn't specific to the deck into the two libraries
it builds on, so the next product starts with it:

- **[Embr](https://github.com/kohsh/embr)** becomes a library for
  general-purpose embedded development. It covers the device side (OS, HAL,
  drivers, boards, Embr Boot), and also the reusable parts of the host-side
  programs and tests that work with an embedded device: finding it, talking
  to it over a serial or network link, pairing with it, updating it, and
  emulating it.
- **[VMX](https://github.com/kohsh/vmx)** takes what the deck built around
  its mixer that belongs in the mixer itself: sharing one mixer's peak
  meters between observers, remembering app volumes on macOS, and test
  doubles.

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
2. **The web transport stays in the deck:** `web_service` (`WebListener`,
   `WebSocketTransport`, `WebOriginPolicy`), `web_assets`,
   `tools/cmake/embed_files.cmake` and `tests/support/WebSocketTestClient`
   (decided 2026-12-14). They build on Embr's transport interface once it
   moves (milestone 3).
3. **Volume memory is part of VMX's mixer**, not a library on top of it
   (decided 2026-12-16). It's opt-in, with the save file's path as its
   argument; only the macOS backend acts on it, because Windows already
   remembers each app's volume. Every platform accepts the option, so the
   apps' UI code is the same on both. The deck always turns it on in its
   apps (users have no setting for it); the CLI server keeps
   `--app-volumes-file`.
5. **No restore echo window.** VMX knows which volume changes it made
   itself, so the 2-second window `AppVolumeMemory` uses to ignore the echo
   of its own restore goes (decided 2026-12-16).
6. **Peak rates belong to the mixer observer** (decided 2026-12-16). An
   observer asks for a rate when it registers with the mixer and can change
   it later; its request lives exactly as long as its registration. The
   mixer samples at the fastest rate any live observer wants, and each
   observer still receives peaks at the rate it asked for. Details are
   under "What moves to VMX" below.
7. **Peak rates are a fixed ladder** in which each rate divides the next
   (decided 2026-12-16), so a slower observer's peaks fall on whole ticks of
   the sampling thread.
8. **`mixer_host` is deleted**, not moved (decided 2026-12-16): with
   decision 6 a plain `shared_ptr` shares a mixer.
9. **`local_mixer` stays in the deck** as its apps' UI model, renamed
   `mixer_model` (`MixerModel`) (decided 2026-12-16; PR #31).
10. **The test doubles' target is `vmx::mock`** (decided 2026-12-16), not
    `vmx::testing`: the mock also runs in the real programs
    (`server --mock-mixer`, the apps' `--mock`).
11. **Embr's host link part is `link`**, with modules `link_transport`,
    `link_serial`, and later `link_secure` and `link_pairing`, in namespace
    `embr::link` (decided 2026-12-16).
12. **Embr Link sits behind `EMBR_WITH_LINK`** (decided 2026-12-16), on by
    default only in Embr's own builds, like `EMBR_WITH_BOOT`, so a
    firmware-only consumer never fetches Asio. `EMBR_WITH_BOOT` builds it
    too, since the updater runs on it.
13. **A product's protocol identity is data it passes in** (decided
    2026-12-16): the channel's hello magic and key label
    (`embrLinkChannelIdentity_t`), and the tags the host key and pairing
    files start with. Embr appends its own format version to the tags. The
    deck passes its current values (`vmxdeck::secure_identity`), so the wire
    format, host keys and paired phones carry over unchanged.
14. **The channel and its transports are separate modules** (decided
    2026-12-16): `link_channel` (C11, the only Embr Link module an
    Emscripten build gets, for the web mixer) and `link_secure` (the C++
    transports), next to `link_pairing`.

## What moves to VMX

Three things in two releases: the test doubles in VMX 0.4.0, then peak
rates and volume memory together in 0.5.0 (breaking, as 0.x allows).

### Test doubles (`vmx::mock`)

`mixer_mock` (`MockVolumeMixer`, about 400 lines: a synthetic mixer with
animated devices and apps, behind `server --mock-mixer` and the apps'
`--mock`) and `tests/unit/FakeVmx.h` (deterministic in-memory fakes for unit
tests). `MockVolumeMixerTest` moves with them. VMX's own tests and its FTXUI
example can use the mock at once (the example then runs without audio
permissions). The deck's tests that use `FakeVmx.h` (`ClientHostTest`,
`ServerSessionTest`, `ClientModelTest` and others) include it from VMX.

### Peak rates on the mixer observer

Today `VolumeMixer::setPeakSamplingPeriod()` sets one period for the whole
mixer (the last caller wins), and every device and session observer gets
`onPeakSample` at that rate. The deck works around it with `MixerHost`'s
`PeakRateArbiter`, whose requests aren't tied to any observer. In VMX:

- **A rate per registration.** `addObserver(pObserver, bNotifyNow, rate)`
  on `VolumeMixer`, `Off` by default, and `setPeakRate(pObserver, rate)` to
  change it (when a meter opens or closes).
- **Arbitration over live observers.** The sampling thread runs at the
  fastest rate any live, registered observer wants, and stops when none
  wants peaks. `removeObserver` recomputes it at once; an observer whose
  `weak_ptr` has expired is pruned on the next tick.
- **Delivery to the mixer observer.** `VolumeMixer::Observer` gains
  `onPeakSample(deviceId, sessionId, peak)` (an empty session for a
  device's own level), called at that observer's own rate with the loudest
  sample since its last call, so short transients still show on slower
  meters. `onPeakSample` leaves `AudioDevice::Observer` and
  `AudioSession::Observer`, and `setPeakSamplingPeriod()` becomes a
  backend-only hook.
- **The ladder:**

  | Rate | Period | Ticks at 40 Hz |
  | :-- | --: | --: |
  | `Hz40` | 25 ms | 1 |
  | `Hz20` | 50 ms | 2 |
  | `Hz10` | 100 ms | 4 |
  | `Hz5` | 200 ms | 8 |
  | `Hz2_5` | 400 ms | 16 |

- **The one-mixer rule** (on macOS each mixer opens its own audio tap per
  app, so a process creates one and shares it) moves from `MixerHost`'s
  comments into `createVolumeMixer()`'s.

`MixerHostTest`'s cases become VMX tests of arbitration and per-observer
delivery, on the mock.

### Volume memory (macOS)

An opt-in setting with the save file's path (for example an option to
`createVolumeMixer()`), and a getter for the last save error. The logic is
an internal VMX class that only `MacOSVolumeMixer` uses, so shared code has
no platform `#if`; on Windows the option does nothing. Inside the mixer it
needs no observers: the base class already holds every session and sees
every volume change. `AppVolumeStoreTest` moves; `AppVolumeMemoryTest`'s
cases move without the echo-window ones. `app-volumes.txt` keeps its format
and location, so a user's remembered volumes survive.

### In the deck

- Deletes `mixer_mock`, `mixer_host` and `volume_memory`. Its tests, the
  server (`--mock-mixer`) and `app_core` (`--mock`) link `vmx::mock`.
- `mixer_model` (`MixerModel`, formerly `local_mixer`) and `VmxBridge`
  register their one mixer observer with a rate, and take peaks from its
  `onPeakSample`.
- The wire protocol keeps sending a peak period in milliseconds, so released
  firmware works unchanged; `VmxBridge` rounds it to the nearest rate (the
  firmware's 20 ms becomes 25, the test client's 125 becomes 100).
- `app_core` and the CLI server turn on volume memory through the mixer's
  option instead of `AppVolumeMemory`. VMX takes the file when the mixer is
  made, so the apps pass it to `AppCore::create()` and
  `AppSettings::appVolumesFile` is gone; the server keeps
  `--app-volumes-file`.

## What moves to Embr

### Host link (new part: `link`)

`server_transport` doesn't depend on the deck's protocol; only its secure
transports use `client_auth` and `secure_channel`, which move too.

| Proposed module | From the deck | What it is |
| :-- | :-- | :-- |
| `embr::link_transport` | `ITransport`, `InMemoryTransport`, `TcpListener`, `TcpClientTransport`, `TcpServerTransport`, `TcpConnectionTransport`, `TcpStreamSession` | Byte streams for host programs on Asio behind one interface, plus an in-memory pair for tests |
| `embr::link_serial` | `SerialTransport`, `SerialEnumerator` (macOS, Windows, Linux), `SerialPortControl`, `SerialPortWatcher`, `SerialDiscovery`, `SerialTouch` | Serial ports: listing them with their USB strings, watching them come and go, picking the device's port by a score, and the 1200-baud touch |
| `embr::link_channel` | `secure_channel` (C11) | The encrypted channel (X25519 and XChaCha20-Poly1305 on Monocypher); host and WebAssembly |
| `embr::link_secure` | `SecureLink`, `OrderedSender` (only the secure transports use it), `SecureHostTransport`, `SecureClientTransport` | The transports that wrap another transport in the channel |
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
- **`client_auth`'s one tie to the deck.** `PairingTypes.h` took its token
  size from `VMXDECK_TOKEN_SIZE` in the deck's message header. The size,
  the code's digits and the longest name are Embr's constants now
  (`kAccessTokenSize`, `kPairingCodeDigits`, `kMaxDeviceNameLength`), and
  the deck's `ServerSession.cpp` checks that its own agree.
- **The web mixer's wasm build** links the channel, so `embr::link_channel`
  builds with Emscripten (decision 14); the deck's `web` preset turns on
  `EMBR_WITH_LINK` and gets only that module.
- **The deck's web transport** (decision 3) implements
  `embr::link_transport`'s `ITransport` from here on.

The tests move with the code: `TransportTest`, `TcpListenerTest` and
`SerialPortWatcherTest` (moved in milestone 3, with a copy of
`EndpointRecorder.h`), then `SecureChannelTest` and `ClientAuthTest`
(milestone 4, as Embr's `SecureChannelTest` and `PairingTest`).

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
- `server`, `server_test_client`, `host_service` (`ClientHost`, `BoardCatalog`),
  `app_core`, and `mixer_model` (the apps' model of the mixer, their UI state).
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
| 1 | VMX | Done. 0.4.0: `vmx::mock`, from `mixer_mock` and `FakeVmx.h`. Smallest, and VMX's own tests and example can use them at once |
| 2 | VMX | Done. 0.5.0: peak rates on the mixer observer, and volume memory on macOS. The deck deletes `mixer_host` and `volume_memory` |
| 3 | Embr | Done. 1.4.0: `link_transport` and `link_serial` (behind `EMBR_WITH_LINK`), the product identity as data (`SerialMatchCriteria`; `embr_boot_tool --usb-*`), and `boot_update` and `embr_boot_tool` on them. The deck's `web_service` is on Embr's `ITransport` |
| 4 | Embr | Done. 1.5.0: `link_channel` (with its wasm build), `link_pairing` and `link_secure`, each product's protocol identity and file tags passed in (decisions 13 and 14). The deck deletes `secure_channel`, `client_auth` and `server_transport`, and keeps its names in `secure_identity` |
| 5 | Embr | `gfx_core` and the golden-frame helper |
| 6 | Embr | `ReleaseCatalog`, then `AppCore`, then both apps |
| 7 | Embr | The panel simulator review |

The deck's build graph (`docs/build_dependency_graph.svg`), the components
in `src/README.md`, `testing_strategy.md` and `build_architecture.md` change
with each deck PR.

## Open decisions

Ask one at a time, as each milestone reaches it:

1. Embr's names for the graphics part (`gfx_core`), which is a proposal.
2. Whether `ReleaseCatalog` assumes GitHub Releases, or takes any release
   list in a small JSON shape that a GitHub adapter produces.
