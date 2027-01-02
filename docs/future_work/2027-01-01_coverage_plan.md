# Host-Test Coverage Plan: VMX Deck

**Status:** in progress (started 2027-01-02). Done and merged: D1 (PR 94), D3 (99), D4 (96),
D5 (92), D6 (98, on Embr 5.4.0: 95), D7 for `wire_protocol` (102) and `app_core` (103, with a
fix for an empty handle's `hostKeyFingerprint()`), D8 (97), D9's Windows half (101) and D10 (93).
On 2027-01-02 (run 53301382458) the report read **86.6 % of lines** (10,566 of 12,201), 92.7 %
of functions and **75.7 % of branches** (5,888 of 7,777), past D7's 72 %. Left: D2 (the
front-panel simulator, 14 % of its branches) and D9's macOS half (the Swift app), both on a Mac.
Its siblings, both done:
[Embr's](https://github.com/kohsh/embr/blob/main/docs/agent_archive/2027-01-01_coverage_plan.md) (its E1, which D3 and D6 need, ships in Embr 5.4.0) and [VMX's](https://github.com/kohsh/vmx/blob/main/docs/agent_archive/2027-01-01_coverage_plan.md).

The weekly coverage report (<https://kohsh.github.io/vmx-deck/coverage/>, from
`.github/workflows/coverage.yml`) measures what the host tests run on Linux,
macOS and Windows, merged. On 2027-01-01, with each line counted once, it
read **79.4 % of lines** (8573 of 10800), 88.0 % of functions and 45.7 % of
branches. The apps (`apps/`: Swift and C#) aren't measured yet.

The files under 50 %:

| File | Lines | Covered | Why |
| :-- | --: | --: | :-- |
| `src/server_test_client/InteractiveView.cpp` | 246 | 0 % | The FTXUI terminal client; no test drives it |
| `src/server_test_client/InteractiveInput.cpp` | 167 | 0 % | Same |
| `src/server_test_client/InteractiveRunner.cpp` | 86 | 0 % | Same |
| `src/server_test_client/MixerRows.cpp` / `.h` | 105 | 0 % | Same |
| `src/client_front_panel_sim/DeckPanelRenderer.cpp` | 208 | 2 % | SDL drawing; no window in the tests |
| `src/client_front_panel_sim/DeckPanelApp.cpp` | 215 | 11 % | The simulator's loop |
| `src/client_front_panel_sim/SdlDraw.cpp` | 86 | 0 % | SDL drawing |
| `src/client_front_panel_sim/main.cpp` | 11 | 27 % | |
| `src/server/FirmwareUpdateCommand.cpp` | 88 | 0 % | `server --update-firmware`: finds a real deck's port |
| `src/server/PortListing.cpp` | 16 | 0 % | `server --list-ports`: real ports |
| `src/server/InstallCommand_other.cpp` | 10 | 0 % | The "not supported here" stand-in |
| `src/server/ShutdownSignal_windows.cpp` | 22 | 41 % | Console control events |

And some tests skip in the coverage job: `Integration.WebMixer` (it needs the
`web` preset built first, with Emscripten), `PortAccessTest` on Windows and as
root, and the pseudo-terminal cases of `ClientHostTest` on Windows.

Branches are counted as decisions in the source since 2027-01-01: GCC on Linux, without the exception paths it adds to calls or the branches it proves unreachable (macOS and Windows add lines only). The figures before that date counted about half exception paths; the targets below are on the new measure. On it, branches were at 62.7 % (4,790 of 7,639) when this measure started.

**Target:** lines above 88 %, branches above 72 %, and the apps measured.

## Contents

- [How to split the work](#how-to-split-the-work)
- [Workstreams](#workstreams)
- [Order and dependencies](#order-and-dependencies)
- [Left out on purpose](#left-out-on-purpose)
- [Risks](#risks)

## How to split the work

The plan is cut into workstreams that touch **disjoint files**, so several
agents can work at once without conflicts. The rules for every workstream:

- **One branch and one PR per workstream**, named `coverage/<id>-<topic>`
  (`coverage/d1-tui-snapshots`). Rebase on `main` before the PR; never merge
  another workstream's branch into yours.
- **Only the files the workstream lists.** A workstream that needs a change
  elsewhere stops and says so in its PR, rather than editing shared files.
  `tests/CMakeLists.txt` is shared: add lines in your own block and expect a
  trivial rebase.
- **Measure before and after.** On the platform you can build:
  `cmake --preset host-coverage && cmake --build --preset host-coverage && ctest --preset host-coverage`,
  then the `gcovr` command in [`docs/topics/coverage.md`](../topics/coverage.md).
  Put both numbers for the files you touched in the PR. The merged figure
  comes from running the Coverage workflow on the branch
  (`gh workflow run coverage.yml --ref <branch>`).
- **The usual gate.** `python3 vmxdeck.py --run gate`; warnings are errors;
  docs stay in step (the target's `README.md`, `docs/topics/testing_strategy.md`
  for each new test, `docs/topics/coverage.md`); a new test suite goes into
  the build graph (`tools/docs/generate_build_graph.py`); conventional commits
  with the library as scope; no AI co-author lines.
- **No platform `#if` in shared sources**, in tests too: platform pieces get
  `_windows.cpp` / `_posix.cpp` files picked by CMake.

**Who takes what.** Each workstream suggests an agent. *Claude* suits
refactors that thread a new seam through existing code, and cross-repository
changes. *Antigravity* suits well-specified test writing once the seam exists,
image and snapshot work it can check by looking at the output, and CI YAML.
These are suggestions: any agent can take any stream.

## Workstreams

### D1. Terminal client snapshots

*Suggested: Antigravity. Independent.*

Files: `src/server_test_client/Interactive*.cpp`, `MixerRows.*` (only to
split out what a test must reach), a new `tests/unit/InteractiveViewTest.cpp`
and `tests/unit/snapshots/`.

FTXUI renders a component into a `Screen` of fixed size without a terminal,
and `Screen::ToString()` gives its text.

1. Give `InteractiveView` a way to render one frame from a given state into a
   `Screen` (it may already; otherwise split the frame building from the
   loop). Same for `MixerRows`.
2. Snapshot tests: a fixed mixer state (devices, apps, volumes, mute, a
   selection) rendered at 80×24 and 120×40, compared with text files under
   `tests/unit/snapshots/`. An environment variable
   (`VMXDECK_UPDATE_SNAPSHOTS=1`) rewrites them; the PR shows the diff.
3. Input tests: feed `InteractiveInput` FTXUI events (arrows, `+`/`-`, `m`,
   `q`, resize) and check the commands it sends to a fake host.
4. `InteractiveRunner`: run it against the in-process mock server the other
   client tests use, for a few frames, then quit.

Done when: the five `server_test_client` files are above 80 %.

### D2. Front-panel simulator off screen

*Suggested: Antigravity for the tests, Claude for the renderer split.
Independent.*

Files: `src/client_front_panel_sim/DeckPanelRenderer.*`, `SdlDraw.*`,
`DeckPanelApp.*`; a new `tests/unit/DeckPanelRendererTest.cpp` and
`tests/unit/golden/`.

1. **Split:** `DeckPanelRenderer` draws to an `SDL_Surface` (or `SDL_Renderer`)
   it is given, instead of owning the window. `DeckPanelApp` owns the window
   and passes its surface. No visible change.
2. **Headless:** the tests set `SDL_VIDEODRIVER=offscreen` (or `dummy`, and a
   software renderer), so they run on CI without a display.
3. **Golden images:** draw known deck states (each screen the firmware shows,
   a knob turned, a button pressed, the update screens) and compare with PNGs
   in `tests/unit/golden/`, allowing a small per-pixel tolerance so font
   rasterisation differences between platforms don't fail it. As in D1, an
   environment variable rewrites them.
4. **The app loop:** run `DeckPanelApp` for a few frames with scripted input
   events and the offscreen driver, then quit.

Done when: the three renderer files are above 80 %, and `DeckPanelApp.cpp`
above 60 %.

### D3. `--update-firmware` and `--list-ports` against a simulated deck

*Suggested: Claude. Needs Embr's E1 for step 3; steps 1 and 2 can start now.*

Files: `src/server/FirmwareUpdateCommand.*`, `src/server/PortListing.*`,
a new `tests/unit/FirmwareUpdateCommandTest.cpp`.

1. Pass the port discovery (`findDeckPort()`, today `embr::link::serial`'s
   discovery) and the transport factory into the command, the real ones by
   default.
2. Tests with a fake discovery: no deck, one deck, two decks, the chosen
   port; `--list-ports` output for each.
3. Tests with a transport to a simulated deck (`tests/bootloader/sim/`
   today, `embr::boot_sim` after E1): a whole update, a refused package, the
   progress text, a dropped link.

Done when: both files are above 85 %.

### D4. Tests that skip in the coverage job

*Suggested: Antigravity. Independent.*

Files: `.github/workflows/coverage.yml` (the Linux `gcov` job), and the
tests named below.

1. **`Integration.WebMixer`:** in the Linux coverage job, install Emscripten
   and Node (as the web CI job does), and build the `web` preset before
   `host-coverage`, so the test runs. If that adds more than about 10
   minutes, run it only in the weekly schedule, not on dispatch.
   *(Done: the Linux `gcov` job installs Node 24 and cached Emscripten
   `7.0.5`, configures `host-coverage` with `-DVMXDECK_BUILD_WEB_CLIENT=ON`
   so the inner build embeds `vmxdeck_web_client.wasm` directly—adding well
   under 10 minutes—and fails if `Integration.WebMixer` or
   `WebAssetsTest.TheModuleIsEmbeddedWhenBuilt` skips.)*
2. **Pseudo-terminal cases of `ClientHostTest` on Windows:** they skip for
   lack of a pseudo-terminal. Look at a named-pipe or ConPTY stand-in in
   `tests/support/` (a `_windows.cpp` beside the POSIX one), so the same cases
   run. If the transport under test can't use it, record why here.
   *(Decision: keep skipping on Windows. `ClientHost` opens serial ports
   through `embr::link::SerialTransport`, which wraps `asio::serial_port`
   with no transport-factory seam in `SerialSourceConfig`. On Windows,
   `asio::detail::win_iocp_serial_port_service::open()` unconditionally calls
   `GetCommState()`, `SetCommState()`, and `SetCommTimeouts()` on the opened
   handle and closes it on failure, and `SerialPortControl_windows.cpp`
   rejects all `set_option()` errors (`isIgnorableSerialOptionError` returns
   `!ec`). Neither a named pipe (`\\.\pipe\...`, which does not implement
   `IOCTL_SERIAL_*` and fails `GetCommState`) nor ConPTY
   (`CreatePseudoConsole`, which has no filesystem path for `CreateFileA` and
   uses anonymous pipes) satisfies Win32 Communications APIs; only a kernel or
   UMDF virtual COM port driver such as `com0com` does, which is unavailable
   in user-mode test support and on `windows-latest`. Because
   `src/host_service/ClientHost.cpp` is shared across platforms, Linux and
   macOS already cover both PTY cases' lines in the merged coverage report.)*
3. **`PortAccessTest`:** it needs a user the port refuses. On Linux CI, run it
   as a second, unprivileged user (`sudo -u`), in the coverage job only.
   *(Done: the Linux `gcov` job runs `PortAccessTest.*` under `sudo -u nobody`
   in a scratch directory with its own `TEST_TMPDIR`/`TMPDIR` and
   `GCOV_PREFIX`, fails if any case skips, and merges its coverage JSON into
   `coverage-linux.json`. Added `PortAccessTest.ReportsNothingWhenNoDeckRefuses`
   so `PortAccess_windows.cpp` is also exercised on Windows without skipping.)*

Done when: none of these skips in the weekly Linux job, and the Windows
decision is written down.

### D5. Small platform files

*Suggested: Antigravity. Independent.*

Files: `src/server/ShutdownSignal_windows.cpp`,
`src/server/InstallCommand_other.cpp`, their tests.

- `ShutdownSignal_windows.cpp`: call its console control handler directly
  with each event (`CTRL_C_EVENT`, `CTRL_CLOSE_EVENT`, `CTRL_SHUTDOWN_EVENT`)
  and check the signal.
- `InstallCommand_other.cpp` is the stand-in for platforms without an
  installer; it is compiled only where no other installer is. If no CI
  platform builds it, exclude it from the report with a comment in
  `coverage.yml`; if one does, test its message.

Done when: neither is under 80 %, or the exclusion is explained.

### D6. One simulated bootloader, from Embr

*Suggested: Claude. Needs Embr's E1 (`embr::boot_sim`) released.*

Files: `tests/bootloader/` (its `sim/` removed), `tests/bootloader/CMakeLists.txt`,
`cmake/VmxDeckEmbr.cmake` (the pinned tag).

VMX Deck keeps its own copy of Embr's `FakeFlash`/`SimDevice` files. Once
Embr publishes `embr::boot_sim`, link that and delete the copy. Not a
coverage gain by itself, but D3 then tests against the same board Embr does.

Done when: `vmxdeck_bootloader_tests` passes on the library.

### D7. Errors and branches

*Suggested: Claude. After D1 and D3, alongside the rest.*

Branches are 46 %. Most missed ones are error paths in `host_service`,
`server` and the transports. Use Embr's `FaultPlan` when Embr's E6 lands, or
the fakes already in `tests/support/` until then.

Go through the report's branch view library by library and add a test per
missed error path that has documented behaviour. One PR per library, so
several agents can take one each. Don't test `assert`s or unreachable
`default:`s; mark them `// GCOVR_EXCL_LINE` with a reason only when they
really can't run.

Done when: branches above 72 % merged.

### D8. The host side of the Renode suites

*Suggested: Antigravity. Independent.*

Files: `.github/workflows/coverage.yml` (the Linux `gcov` job only).

The full-ELF Renode e2e and the bootloader e2e drive the server and the
update path against the real firmware, emulated. In the weekly Linux job,
install Renode and the Arm toolchain (as Ubuntu CI does), build the host side
with the coverage preset, and run those two suites. The firmware isn't
measured; the server's lines join the report. Keep it under about 20 extra
minutes.

Done when: the weekly report includes the e2e run's host lines.

### D9. The apps' coverage

*Suggested: Antigravity. Independent; two PRs (Windows, macOS).*

Files: `.github/workflows/coverage.yml` (new steps in the `windows` and
`gcov` macOS jobs), `tools/coverage/coverage_report.py` if it needs to
convert a format.

1. **Windows app (C#):** run its tests with coverlet
   (`dotnet test --collect:"XPlat Code Coverage"`), which writes Cobertura;
   rewrite the paths with `coverage_report.py relative`, and add it to the
   merge with `--cobertura-add-tracefile`.
2. **macOS app (Swift):** `swift test --enable-code-coverage`, then
   `xcrun llvm-cov export -format=lcov`; gcovr reads LCOV with
   `--lcov-add-tracefile` (gcovr 8). Check it does; otherwise convert.
3. The C++/CLI bridge is C++ and already under OpenCppCoverage if its tests
   run under it; check the report lists `apps/windows/` files.

The report's title says which parts it holds; `docs/topics/coverage.md` says
the apps are in it.

Done when: `apps/` files appear in the weekly report.

### D10. A weekly trend and a watch list

*Suggested: Antigravity. Independent. Same change in VMX and Embr: one agent
can do all three.*

Files: `tools/coverage/coverage_report.py`, `tests/tools/test_coverage_report.py`;
the `report` job of `.github/workflows/coverage.yml`.

1. A `compare` command in the helper: given this run's `summary.json` and the
   last main run's (downloaded like the docs step does), print the totals'
   change and the files whose line coverage fell by more than 2 points.
2. Add to the step summary: the totals' change since last week, and the ten
   files with the most missed lines.
3. A drop of more than 1 point in total lines is a workflow **warning**, not
   a failure: the job stays weekly and never blocks a PR.

Done when: a weekly run shows the change and the list, and
`Tools.CoverageReport` covers `compare`.

## Order and dependencies

```text
D1 terminal client ───────────┐
D2 panel simulator            │
D3 update command (steps 1-2) ┼─► D7 errors and branches
   └ step 3 ◄── Embr E1       │
D6 Embr's boot_sim ◄── Embr E1┘
D4 skipped tests
D5 small platform files
D8 Renode host lines
D9 the apps
D10 trend and watch list
```

Everything but D6, D7 and D3's step 3 can start at once. D4, D8 and D9 all
edit `coverage.yml`, in different jobs: take them one after another, or
expect to rebase.

## Left out on purpose

- **Firmware coverage.** The code that only runs on a deck, or in Renode, is
  not measured; this plan is about the host tests.
- **Coverage per PR.** It stays weekly and on demand, as decided.

## Risks

- **Golden images break on a toolchain update.** Keep the tolerance, keep the
  images few, and make rewriting them one command.
- **The weekly job grows long.** D4, D8 and D9 each add time. If the workflow
  passes an hour, split the extra suites into their own job in the same
  workflow.
