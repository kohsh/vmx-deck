# Guidance for AI Coding Agents

This file is the entry point for AI agents working in this repository. It
summarises the rules and links to the documents that hold the details. When
this file and a linked document disagree, the linked document wins; update
this file to match.

> **In-flight work:** if `HANDOFF.md` exists at the repository root, read it
> before anything else. It is the live status left by the previous agent
> (local only, never committed); keep it current as you work.

## Read First

| Document | What it covers |
| :-- | :-- |
| [`README.md`](README.md) | What the project is, for users: the apps, the deck, the web mixer, the quick start |
| [`docs/index.md`](docs/index.md) | The documentation site: **topics** in `docs/topics/`, and a `README.md` beside each target's code (apps, executables, libraries), arranged in `docs/navigation.dox` |
| [`docs/topics/architecture.md`](docs/topics/architecture.md) | The system context and containers (C4), and which libraries each container is built from |
| [`docs/topics/development.md`](docs/topics/development.md) | Prerequisites, presets, `vmxdeck.py` and its recipes |
| [`docs/topics/coding_style.md`](docs/topics/coding_style.md) | Formatting, naming, file section order, **host C++ file organization & platform selection** |
| [`docs/topics/build_architecture.md`](docs/topics/build_architecture.md) | CMake pipeline, target inventory, header visibility walls, **CMake file layout and warning helpers** |
| [`docs/topics/testing_strategy.md`](docs/topics/testing_strategy.md) | Test tiers, what each test covers, CI workflows |
| [`docs/topics/security.md`](docs/topics/security.md) | Who may connect: pairing, tokens, the web mixer's checks; keep it current when changing any of them |
| [`docs/topics/releasing.md`](docs/topics/releasing.md) | The version and **the bootloader's own version**, the manual Release workflow, packaging and installers, the app icon, signing |
| [`docs/future_work/`](docs/future_work/) | Plans to do or in progress |
| [`docs/agent_archive/`](docs/agent_archive/) | Finished plans (history only; may be stale) |

## Architecture Rules

- **Strict layering.** Firmware: HAL ⟂ OS ⟂ drivers ⟂ app. No vendor SDK
  (STM32CubeF4/G4, Pico SDK, ESP-IDF) or FreeRTOS types or headers above Embr's
  `embr::hal` / `embr::os` interfaces, and no headers leaking across layers.
  Drivers hold no global state; board-specific values live in the board
  package's config. Embr is pinned in `cmake/VmxDeckEmbr.cmake`
  (`VMXDECK_EMBR_TAG`) and auto-synced into `.embr/src` by `sim/embr_paths.py`
  (or overridden via `EMBR_SOURCE_DIR`).
- **Shared contracts have one source of truth.** Wire format and USB identity
  live in `src/wire_protocol/include/vmxdeck/wire_protocol/` and are shared by
  firmware, server and test client.
- **`src/` vs `apps/`.** `src/` (and `tests/`) hold the C and C++ code,
  command-line programs included. `apps/` holds the native desktop front ends
  built by their own toolchains (SwiftPM, `dotnet`), which reach the C++ code
  only through `vmxdeck::app_core`; nothing in `src/` depends on `apps/`. A C++
  shim used by a single app (the Windows C++/CLI bridge) lives with that app.
  CMake is still the one entry point: the `macos-app` / `windows-app` presets
  drive those toolchains and CTest runs the apps' tests.
  See [`docs/topics/build_architecture.md`](docs/topics/build_architecture.md#repository-layout-src-and-apps).
- **Public vs private headers.** Public headers live in
  `include/vmxdeck/<lib>/`; private ones sit next to their `.cpp` and are
  included with quotes.
- **The bootloader has its own version.** A change to the bootloader's image
  bumps `VMXDECK_BL_VERSION_*` once per release (patch: fixes; minor:
  compatible additions; major: a broken contract); CI fails a changed image
  with the last release's version. See
  [`docs/topics/releasing.md`](docs/topics/releasing.md#the-bootloaders-version).

## Host C++ File Organization

The full rules are in
[`docs/topics/coding_style.md` section 4](docs/topics/coding_style.md#4-host-c-file-organization--platform-selection).
In short:

- One primary class per `.h` / `.cpp` pair. Don't hide non-trivial classes
  inside a `.cpp`. Exceptions: pImpl `Impl` structs and trivial aggregates.
- `main.cpp` stays thin. Option parsing, signal handling, logging setup and
  factories each get their own unit, so they can be unit-tested.
- Minimise includes. Keep heavy third-party headers (asio, FTXUI, CLI11,
  platform SDKs) in as few `.cpp` files as possible.
- **No platform `#if`s in shared sources.** Put platform code behind a small
  header with `_windows.cpp`, `_macos.cpp`, `_linux.cpp` or `_posix.cpp`
  implementations, and let CMake pick the file. This applies to `tests/` too:
  see Embr's `embr::sim_test_support`.

## CMake

Every target-defining `CMakeLists.txt` follows the section layout in
[`docs/topics/build_architecture.md`](docs/topics/build_architecture.md#cmake-file-layout).
Use the helpers in `cmake/VmxDeckWarnings.cmake` for warning flags instead of
writing flag lists. Every warning is an error (compilers, linkers, CMake,
clang-tidy, Doxygen, Swift, C#); fix the cause, or add a narrow, explained
exception. See `docs/topics/build_architecture.md` ("Warnings Are Errors").

## Before Committing: Local Gate

Format, then run the gate and fix anything it reports:

```console
python3 vmxdeck.py --run format
python3 vmxdeck.py --run gate        # or gate-full: adds host-asan and host-tsan
```

The gate runs, stopping at the first failure: `format-check`; the selected
board's debug and release firmware builds (`--board <board>`; default
`stm32f411ce_blackpill`); the `host-debug` build and `ctest`; the board's debug
firmware and `host-debug` again with Ninja when it's installed (as CI does),
verifying `client.elf` in every firmware variant; the full-ELF Renode e2e and
the bootloader e2e; docs (0 Doxygen warnings, then `tools/docs/check_site.py`);
`lint` (any clang-tidy finding fails); and `web-test` when Emscripten is
installed. Run `python3 vmxdeck.py --run gate-all-boards` to build and
Renode-test every board whose toolchain is installed. It configures a preset
whose build directory doesn't exist yet. For threading or memory-sensitive
changes run `gate-full`.

CI also builds with GCC and libstdc++ (Ubuntu) and MSVC (Windows), with Ninja,
and the Windows and macOS apps; a Mac can't run those, so watch for missing
standard includes (libc++ pulls in more headers than libstdc++) and narrowing
conversions (MSVC's C4244 is an error under `/WX`).

## Commits and Pushing

- One logical, separately testable change per commit. Use conventional-commit
  subjects with the library as scope, e.g. `refactor(host_service): ...`
  or `fix(server): ...`.
- Do **not** add AI co-author lines (`Co-Authored-By: ...`) or "Generated
  with ..." footers to commits or pull requests.
- Commit and push only when the maintainer asks. After pushing, watch the
  GitHub Actions runs (Docs, Ubuntu CI, Windows CI, macOS CI) with `gh` and
  fix any breakage.
- Keep docs in step with code: Doxygen comments that cross-link the symbols
  they mention, and updates to the topic pages (`docs/topics/`) and the
  target's own `README.md` when targets, tests or behaviour change. A new
  target gets a `README.md` and an entry in `docs/navigation.dox`. README demo GIFs are regenerated with `python3 vmxdeck.py --run
  refresh-media`.
- Every new component goes into the dependency graph by default: a library,
  executable, app or test suite, with each of its CMake links and the external
  dependencies it brings. Add it in `tools/docs/generate_build_graph.py`, run
  `python3 tools/docs/generate_build_graph.py` (it refuses overlaps, wires
  through boxes and text that doesn't fit), look at the rendered
  `docs/build_dependency_graph.svg`, and commit both. Changed links get the
  same treatment.

## Plans

- Plans still to do, or in progress, are in [`docs/future_work/`](docs/future_work/).
  Finished ones are in [`docs/agent_archive/`](docs/agent_archive/): history only, and
  maybe stale. Don't carry out a plan from there.
- **A plan's name starts with the day it was written:** `YYYY-MM-DD_<topic>_plan.md`, so
  that a folder sorts from the oldest to the newest. The date never changes afterwards.
- **Finishing a plan includes moving it.** When its last item is done, in the same change:
  1. set its status to done, with the date and the release;
  2. `git mv` it from `docs/future_work/` to `docs/agent_archive/`;
  3. add a row to `docs/agent_archive/README.md`;
  4. fix the links to it: `git grep <file name>`, in the other two repositories, too.
- A plan with anything open stays in `docs/future_work/`, its status saying what is left.
  Move open items that outlive it to a plan of their own.
