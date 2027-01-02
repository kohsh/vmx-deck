# Code Coverage

**[Open the coverage report](https://kohsh.github.io/vmx-deck/coverage/)**

The report shows which lines of `src/` the host tests run, and which of the
macOS and Windows apps' code their own suites run, merged from Linux, macOS and
Windows: a line counts as covered if a test ran it on any of them, so
the platform files (`_windows.cpp`, `_macos.cpp`, `_linux.cpp`) are measured by
the runners that build them. It browses by folder, down to each file's source
with syntax highlighting, covered lines in green and missed ones in red.

Branch coverage counts decisions in the source: it comes from GCC on Linux, without the exception paths GCC adds to calls (gcovr `--exclude-throw-branches`) or the branches it proves unreachable. Apple's gcov doesn't mark exception paths, so macOS, like Windows, adds lines only.

## When It Runs

The [Coverage workflow](https://github.com/kohsh/vmx-deck/actions/workflows/coverage.yml)
(`.github/workflows/coverage.yml`) runs every Monday, and by hand; never on
every commit or pull request. A pull request runs it only when it changes the
coverage tooling itself, and then publishes nothing. To run it now, use **Run
workflow** on that page, or:

```console
gh workflow run coverage.yml -R kohsh/vmx-deck
```

When it finishes on `main` it deploys the docs, which take the newest report
(the [Docs workflow](https://github.com/kohsh/vmx-deck/actions/workflows/docs.yml)
does so on every deploy). The report's title names the platforms it has and the
commit it measured. A platform whose tests fail still adds its coverage, and
the run fails so that the failure is seen.

## How It Is Measured

| Platform | Build | Tool |
| :-- | :-- | :-- |
| Linux (`ubuntu-latest`) | `host-coverage`: GCC with `--coverage`, plus Node and Emscripten (`-DVMXDECK_BUILD_WEB_CLIENT=ON`) so `Integration.WebMixer` and `WebAssetsTest.TheModuleIsEmbeddedWhenBuilt` run; `PortAccessTest` also runs as an unprivileged user (`nobody`); and the host `server` driven by the Renode full-ELF e2e (`sim/renode/run_e2e.py`) and bootloader e2e (`sim/renode/run_bootloader_e2e.py`) on the emulated Black Pill | gcovr, to JSON |
| macOS (`macos-26`) | `host-coverage`: Apple Clang with `--coverage` | gcovr with `xcrun llvm-cov gcov`, to JSON |
| Windows (`windows-latest`) | `host-debug`: the MSVC build CI ships | OpenCppCoverage, to Cobertura; `tools/coverage/coverage_report.py` makes its paths relative to the repository |
| Windows app (`windows-latest`) | `windows-app`: `vmxdeck_bridge` (Debug) and the xUnit suites (`VmxDeckBridge.Tests`, `VmxDeckKit.Tests`) | `dotnet test --collect:"Code Coverage;Format=cobertura"` (`Microsoft.CodeCoverage`, covering `apps/windows/VmxDeckKit/` and `apps/windows/VmxDeckBridge/`); `tools/coverage/coverage_report.py` makes its paths relative to the repository and combines both suites |
| macOS app (`macos-26`) | `macos-app`: the app SDK (`vmxdeck_app_core_sdk`) and the Swift package's `VmxDeckKitTests` | `swift test --enable-code-coverage` and `xcrun llvm-cov export -format=lcov`, covering `apps/macos/Sources/VmxDeckKit/`; `tools/coverage/coverage_report.py lcov` turns that into Cobertura, since gcovr doesn't read LCOV |

A last job merges them with gcovr into the HTML report, a Cobertura file
(`coverage.xml`) and a summary (`summary.json`), kept as the run's
`coverage-html` artifact for 90 days. It also compares `summary.json` with the
last completed `main` run, appending the totals' change, any files whose line
coverage fell by more than 2 points, and the ten files with the most missed
lines to the job summary; a drop of more than 1 point in total lines emits a
workflow warning rather than failing the job.

Only files a host build compiles appear: code built only for the deck (the
board packages, the firmware's tasks — including the emulated firmware the
Renode suites run) isn't in the report, and neither are the
tests, fetched dependencies such as Embr and VMX (each has its own report), or
the apps' windows (`apps/windows/VmxDeckMixer/` in WinUI,
`apps/macos/Sources/VmxDeckMenuBar/` in SwiftUI). What lies below them is
measured by the apps' own suites, lines only: `VmxDeckKit` (C#) and
`VmxDeckBridge` (C++/CLI) of the Windows app, `VmxDeckKit` (Swift) of the macOS
app.

## Measuring Locally

On Linux or macOS, with gcovr installed (`python3 -m pip install gcovr`):

```console
cmake --preset host-coverage
cmake --build --preset host-coverage
ctest --preset host-coverage
gcovr --root . --filter src/ --merge-lines --html-nested build/coverage/index.html build/host-coverage
```

On macOS add `--gcov-executable "xcrun llvm-cov gcov"`.
