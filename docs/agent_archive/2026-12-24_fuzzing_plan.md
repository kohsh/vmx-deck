# Fuzzing Plan: VMX Deck

**Status:** built (2026-12-25): DF-01 to DF-17 run in CI for 30 seconds on every
pull request and for an hour each week. DF-04 ran for
eight hours on 2026-12-25, 276 million inputs, without a finding. The first
hour-long runs in CI, the same day, found nothing in any of the 17 targets. Fuzzing found that a change made while a
snapshot was being sent could reach the deck before it, which then undid the
change; `ServerSessionTest.AChangeDuringASnapshotArrivesAfterIt` covers it. Two more
fixes followed from the work: a deck that lost the end of a snapshot, or items
in it, asks for it again (`ClientCoreTest`).

The desktop side can listen on the network: TCP for decks, and HTTP and
WebSocket for the web mixer. With `--web`, `server` listens on all interfaces
by default. The deck, for its part, trusts whatever computer it is plugged
into. This plan covers both directions, starting with what a stranger on the
network can reach.

It builds on
[Embr's fuzzing plan](https://github.com/kohsh/embr/blob/main/docs/agent_archive/2026-12-24_fuzzing_plan.md),
which covers the bootloader, the encrypted channel, the pairing store, framing
and the USB driver. Those targets are not repeated here.

## Targets

Priority: **P1** is reachable from the network before a client has paired,
**P2** handles data from a paired client or a connected computer, **P3** is
local input.

Every target checks for crashes, over-reads, undefined behaviour, leaks and
hangs, plus the property in the last column.

### Wire protocol

| ID | Pri | Interface | Input | Must always hold |
| :-- | :-- | :-- | :-- | :-- |
| DF-01 | P1 | `vmxDeckDecodePacket()` | Raw packets; valid ones with changed lengths, counts and masks | An accepted message encodes and decodes back to the same message; names are terminated and within `VMXDECK_MAX_NAME_LEN`; peak counts within `VMXDECK_MAX_PEAK_BATCH_ENTRIES`; volumes at most `VMXDECK_UQ1_15_ONE` |
| DF-02 | P2 | `vmxDeckEncodePacket()`, `vmxDeckEncodeMessage()`, `vmxDeckCopyName()` | Any `vmxDeckMessage_t`, any output capacity, names with broken UTF-8 | Never writes past the capacity; success always decodes; names are never cut inside a character |
| DF-03 | P1 | `vmxDeckFrameDecoderFeed()` into the decoder | Streams of good and damaged frames in random chunks | Any chunking gives the same messages; a good frame after a delimiter is always delivered |

### Server

| ID | Pri | Interface | Input | Must always hold |
| :-- | :-- | :-- | :-- | :-- |
| DF-04 | P1 | `ServerSession` with `bRequireAuth`, over `InMemoryTransport` | Messages in any order, never a valid token or code | No command reaches the mixer; nothing is sent but `ACK`, `NACK` and `AUTH_RESULT`; `Rejected` is reported by `maxAuthFailures` |
| DF-05 | P2 | `ServerSession` after pairing, with `VmxBridge` on `vmx::mock::FakeVolumeMixer` | Hello, commands with good and stale handles, snapshot requests, disconnects | A command changes only its own handle; the mixer only gets volumes from 0 to 1; one reply for each command |
| DF-06 | P2 | `VmxBridge`: mixer events against `buildSnapshot()`, `executeCommand()`, `drainPeakBatches()` | Devices and sessions added, removed and renamed; NaN and out-of-range levels | Applying the events to an old snapshot gives the new one; no two live items share a handle; none is `VMXDECK_INVALID_HANDLE` |
| DF-07 | P1 | `WebOriginPolicy::isAllowedHost()`, `isAllowedUpgrade()` | `Host` and `Origin` strings from a dictionary and mutations | Agrees with a separate, stricter check: a public domain name is never allowed, and a browser origin that isn't the same host never is |
| DF-08 | P1 | `WebSocketTransport`: `onBinary`, `onClosed`, `start`, `stop`, `send` | Calls in any order, from two threads | Bytes before `start()` are delivered once and in order; one disconnect report; no callback after `stop()` |
| DF-09 | P2 | `ClientHost`: clients joining, leaving, pairing, being approved and revoked | Lists of operations over in-memory transports | Never more clients than the limit; a revoked client is disconnected; `stop()` always returns |

### Deck and web client

| ID | Pri | Interface | Input | Must always hold |
| :-- | :-- | :-- | :-- | :-- |
| DF-10 | P2 | `vmxDeckClientProtoFeedBytes()`, `Tick`, `NotifyLinkDown`, and the send functions | A hostile server's bytes, with time passing (including `nowMs` wrap-around) | Item counts within `VMXDECK_CLIENT_MAX_DEVICES` and `VMXDECK_CLIENT_MAX_SESSIONS`; the selection is a real item or none; a silent link is dropped after `VMXDECK_CLIENT_LINK_TIMEOUT_MS` |
| DF-11 | P2 | `vmxDeckClientStateApplyMessage()`, `TickPeaks`, `MoveSelection` | Decoded messages and calls, long sequences | Agrees with a simple model of devices and sessions; updates for unknown handles change nothing |
| DF-12 | P2 | `vmxDeckUiRender()`, `vmxDeckUiPeakDirtyMask()`, `vmxDeckClientAppHandleInput()` | A state from DF-11, any valid `vmxDeckUiDisplaySpec_t`, knob events | No pixel written outside the strip buffer (guard bytes); drawing only the dirty strips gives the same picture as drawing all of them |
| DF-13 | P2 | The web client's C functions: `RxBuffer` and `Feed`, `NameBuffer` and `Pair`, `SecureStart`, `Tick`, `TxData` | Calls in any order with any lengths | Lengths past the buffer are refused; no token is issued without a valid `AUTH_RESULT`. Built natively, not as wasm |
| DF-14 | P2 | A real `ServerSession` against a real `vmxDeckClientProto_t` | Drops, delays, chunking, mixer changes and knob input | Once the link is quiet, the deck shows exactly what the mixer holds. It always recovers, without a restart |

### Local input

| ID | Pri | Interface | Input | Must always hold |
| :-- | :-- | :-- | :-- | :-- |
| DF-15 | P3 | `parseServerOptions()`, `parseTestClientOptions()` | Argument lists | Options or an exit code, never an exception; ports and periods in range |
| DF-16 | P3 | `PairingLink::webUrl()`, `qrCode()`, `terminalArt()`; `BoardCatalog`; `DeckFirmwareUpdate::isBootloaderPort()`, `deckUid()`, `findDeckPort()` | Strings, board IDs, port lists | URLs keep the host and key intact; a port that isn't a deck is never offered for an update |
| DF-17 | P3 | `AppCore::parseGitHubFirmwareReleases()` and the settings functions, with a mock mixer | JSON, settings structures | `noexcept` functions never terminate the process: errors come back as results |

## Harness notes

- **Raise the ceiling with structure.** Messages are framed with a CRC-16, so
  DF-03 to DF-05, DF-10 and DF-14 build frames from fuzzed fields
  (`vmxDeckEncodeMessage()`) and damage about one in eight.
- **Time is the hard part in the server.** `ServerSession` runs a housekeeping
  thread on `steady_clock`, so inputs that depend on timeouts wouldn't
  replay. Before DF-04, give `ServerSessionConfig` an optional clock (like
  `PairingStore::Clock`) and a way to run housekeeping by hand. `ClientHost`
  needs the same for DF-09. The default behaviour doesn't change.
- **Threads.** The mixer reports changes on VMX's dispatcher thread. DF-05,
  DF-06 and DF-14 wait for it to go quiet before checking anything. DF-08 also
  runs under TSan.
- **The oracle needs its own logic.** DF-07 compares against a small,
  separately written parser in the harness. Reusing the product's helpers
  would only prove the code agrees with itself.
- **No product code changes under a fuzzing macro.** What ships is what is
  tested.

Write DF-04's oracle from the code's own rule: until a client is authorized,
only `AUTH`, `PAIR` and `PAIR_REQUEST` are handled. A packet that doesn't decode
gets a `NACK` with the decode error, and every other message, `CLIENT_HELLO`
included, gets `VMXDECK_STATUS_ERR_UNAUTHORIZED`.

## Build

- Embr's `embr_add_fuzzer()` (its plan's phase 1), a `host-fuzz` preset and the
  option `VMXDECK_BUILD_FUZZERS`, off by default.
- Harnesses in `tests/fuzz/`, seeds in `tests/fuzz/corpus/<name>/`. The golden
  frames in `ServerWireGoldenTest.cpp` and the messages in `CodecTest.cpp`
  make good first seeds.
- The same harnesses replay their corpus as ctest tests (label `fuzz-corpus`)
  in every host preset, so Windows, macOS, ASan and TSan run them too.
- `python3 vmxdeck.py --run fuzz [--target NAME] [--seconds N]` locally. On
  macOS this needs Homebrew's LLVM, since Apple's Clang has no libFuzzer.
- Embr and VMX must also be built with coverage (`fuzzer-no-link`), or the
  fuzzer is blind inside them. Working on both at once: set `EMBR_SOURCE_DIR`.
- Add the new targets to `tools/docs/generate_build_graph.py` and
  `docs/topics/testing_strategy.md`.

## CI

Ubuntu only; macOS runners are scarce and would add nothing.

| When | What | Budget |
| :-- | :-- | :-- |
| Every pull request, all systems | Corpus replay, in the host test jobs | Seconds |
| Pull requests touching `src/`, or the Embr or VMX pin | Every target, in one job | 30 s a target |
| Weekly and by hand | Every target, sharded, with the corpus kept in the Actions cache | 1 h a target |

## When a target finds something

1. Minimize it and reproduce it locally. If it doesn't reproduce, the harness
   has hidden state; find that. Nothing gets called flaky.
2. Decide where it belongs: a generic fault is fixed in Embr or VMX first,
   released there, then pinned here.
3. Fix the cause, commit the input to the corpus, and add a unit test where
   that reads better.
4. For a P1 finding, check which released versions have it, and update
   `docs/topics/security.md` if it changes what users should do.

**Decided (2026-12-25):** findings may appear in the public CI logs and
artifacts, P1 targets included. A failing job uploads its minimized input.

## Order

| Phase | Work | Needs | Done when | Status |
| :-- | :-- | :-- | :-- | :-- |
| 1 | The preset, the recipe, corpus replay, DF-01, DF-02, DF-03 | Embr's phase 1 released and pinned | Each finds a planted bug, then runs 1 h with no findings | **Done** (`host-fuzz`, `vmxdeck.py --run fuzz`, `FuzzCorpus.*`, `df01_decode`..`df03_frames`) |
| 2 | DF-07, the session clock, DF-04, DF-05 | Phase 1 | Same, with DF-04 run for 8 h once | **Done** (`df07_origin`; only a port may follow a bracketed address, `Clock` & `bManualHousekeeping` in `ServerSessionConfig`/`ClientHostConfig`, `df04_session_locked`, `df05_session_open`) |
| 3 | DF-10, DF-11, DF-12 | Phase 1 | Same, on every supported panel size | **Done** (`df10_client_proto`, `df11_client_state`, `df12_client_ui`) |
| 4 | DF-06, DF-08, DF-13, DF-14 | Phases 2 and 3 | Same, with DF-08 clean under TSan | **Done** (`df06_bridge`, `df08_websocket`, `df13_web_client`, `df14_convergence`) |
| 5 | DF-09, DF-15, DF-16, DF-17 | Phase 2 | In CI | **Done** (`df09_client_host`, `df15_options`, `df16_links_boards`, `df17_app_core`, `fuzz-pr.yml` & `fuzz-soak.yml`) |

For every target, look at line coverage of the code it aims at and explain what
it can't reach. When every row is done, move this plan to
[`../agent_archive/`](../agent_archive/).

## Not covered

- **Crow and Asio.** Their own projects test the HTTP and WebSocket parsing.
  `WebListenerTest` covers how the deck uses them. A short list of malformed
  requests over loopback belongs there, not in a fuzzer.
- **The Swift and C# apps.** They pass text and bytes to the C++ core. Their
  release list and settings code gets ordinary tests with bad input.
- **The firmware's tasks and board code.** The logic they run is DF-10 to
  DF-12; Renode covers the rest.
- **The web page's JavaScript**, apart from what goes through DF-13.
