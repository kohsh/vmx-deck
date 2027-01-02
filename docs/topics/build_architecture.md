# Build Architecture

Unified CMake build architecture spanning **C11 FreeRTOS firmware & USB bootloader for six deck boards** (`VMXDECK_TARGET=firmware`: STM32F411CE, STM32G474CE, RP2350 ARM and RISC-V, ESP32-P4, ESP32-S3), **C++20 host executables, libraries, apps, and test suites** (`VMXDECK_TARGET=host`), and **WebAssembly browser client & tests** (`VMXDECK_TARGET=web`), built on **[Embr](https://kohsh.github.io/embr/)** (`embr::*` C11/C++20 modules and toolchain recipes) and **[VMX](https://kohsh.github.io/vmx/)** (`vmx::core`, `vmx::mock`) with strict `PUBLIC`/`PRIVATE`/`INTERFACE` include boundaries.

---

## Repository Layout: `src/` and `apps/`

The top level separates code by **which toolchain builds it**:

| Directory | What lives there | Built by | Rules it follows |
| :--- | :--- | :--- | :--- |
| `src/` | Every C11 and C++20 library and executable, including the command-line programs (`server`, `server_test_client`, `client_front_panel_sim`) and the firmware (`client`) | CMake, through the presets | One directory per target; public headers in `include/vmxdeck/<lib>/`; the CMake file layout below; `vmxdeck.py --run format` and `--run lint`; Doxygen modules |
| `tests/` | The C++ unit and integration tests of `src/`, and their CTest drivers | CMake | As `src/` |
| `apps/` | The native desktop front ends: `apps/macos/` (Swift package) and `apps/windows/` (.NET projects) | Their platform's own toolchain (SwiftPM; `dotnet` / MSBuild), driven by CMake through the `macos-app` and `windows-app` presets | Their language's conventions and tests (swift-testing, xUnit), run by CTest |

Rules for `apps/`:

1. **An app sits on top of the stack.** It reaches the C++ code only through `vmxdeck::app_core` (`AppCore.h`), and only through a language binding: Swift's C++ interop for the macOS app, the C++/CLI bridge for the Windows app. Nothing in `src/` or `tests/` may depend on anything in `apps/`.
2. **CMake is the entry point; the native toolchain does the work.** Each app directory has a `CMakeLists.txt` that only drives that toolchain: it builds what the app links first (`libvmxdeck_app_core.dylib` or `VmxDeckBridge.dll`, under `<build>/app_sdk/`), then runs SwiftPM or `dotnet` on the app's own build files (`Package.swift`, the `.csproj` files), and registers the app's test suites with CTest. So `cmake --build --preset macos-app` (or `windows-app`) builds the whole app and `ctest --preset macos-app` (or `windows-app`) tests it; `vmxdeck.py`, `tools/macos/build_app.sh` and CI only call these presets. The app's build files still work on their own (Xcode or Visual Studio can open them) once the preset has built the library they link.

   | Preset | Builds (default target) | Run target | CTest tests |
   | :--- | :--- | :--- | :--- |
   | `macos-app` | `vmxdeck_macos_app`: `vmxdeck_app_core_sdk`, then `tools/macos/swift.sh build` (state in `<build>/swift`), then `tools/macos/bundle_app.sh`, which assembles and signs `<build>/VMX Deck.app` (identity: `VMXDECK_MACOS_SIGN_IDENTITY`, else `$VMXDECK_SIGN_IDENTITY`, else "VMX Deck Local Signing" if it exists, else ad hoc) | `run_macos_app` (opens the app) | `macOS.VmxDeckKitTests` (`swift test`) |
   | `windows-app` | `vmxdeck_windows_app`: `vmxdeck_bridge`, then `dotnet publish` of `VmxDeckMixer` into `<build>/VmxDeckMixer` | `run_windows_app` (starts the app) | `Windows.VmxDeckBridgeTests`, `Windows.VmxDeckKitTests` (`dotnet test`); five snapshot tests (`Windows.Snapshot.Flyout`, `Settings`, `SettingsDevices`, `SettingsNetwork`, `SettingsPairing`, rendering each window to `<build>/snapshots/`) |
3. **A C++ shim used by only one app lives with that app.** `apps/windows/VmxDeckBridge/` is a real C++ target (`vmxdeck_bridge`, C++/CLI) because MSVC builds it, but it exists only for the Windows app and is wired to the C# projects (`apps/windows/VmxDeckBridge.props`), so it stays next to them. `apps/windows/CMakeLists.txt` adds it; the top-level `CMakeLists.txt` adds the app directories only when `VMXDECK_BUILD_APP_SDK` is on (on Windows, with a Visual Studio generator). A C++ library that more than one front end could use belongs in `src/` instead (as `vmxdeck::app_core` does).
4. **The `src/` tooling does not reach into `apps/`.** clang-format, clang-tidy and Doxygen cover `src/` and `tests/` only: clang-format cannot parse C++/CLI (`^` handles), so `apps/windows/VmxDeckBridge/` is formatted by hand in the same style, and the C# projects build with `TreatWarningsAsErrors` and `EnforceCodeStyleInBuild` (`apps/windows/Directory.Build.props`).

A command-line program therefore goes in `src/`, even though it is an application: "app" here means a front end built by its own toolchain.

**One CMake entry point per platform.** With the presets, CMake builds every target of the development platform: the host presets build the libraries, programs and tests, including the web mixer's `.wasm` (see `VMXDECK_BUILD_WEB_CLIENT`); the firmware presets build `client.elf`; `web` builds and tests the C libraries in WebAssembly; and `macos-app` or `windows-app` builds and tests the desktop app.

## Dual-Toolchain Dispatch & CMake Pipeline

A single top-level [`CMakeLists.txt`](https://github.com/kohsh/vmx-deck/blob/main/CMakeLists.txt) and [`CMakePresets.json`](https://github.com/kohsh/vmx-deck/blob/main/CMakePresets.json) drive every host, embedded, and WebAssembly build artifact. Before calling `project()`, the root configuration inspects `VMXDECK_TARGET` (`host`, `firmware`, or `web`) together with backend and feature selectors:

| CMake Variable / Option | Default | Scope | Purpose |
| :--- | :--- | :---: | :--- |
| `VMXDECK_TARGET` | `host` | Root | Selects native host toolchain (`host`), cross-compiled bare-metal firmware (`firmware`), or WebAssembly (`web`: Emscripten, found by `cmake/VmxDeckWebTarget.cmake`; builds only `vmxdeck::wire_protocol`, `vmxdeck::client_core`, `vmxdeck::secure_identity`, `vmxdeck::web_client`, and the browser `.wasm` + Node tests). |
| `EMBR_HAL_BACKEND` / `EMBR_OS_BACKEND` | `stm32f4` / `freertos` (the board's) | `firmware` | Embr's backends, chosen by the board's `board.cmake` (`stm32f4`, `stm32g4`, `rp2350`, `espidf`; `freertos` or ESP-IDF's FreeRTOS): the concrete `embr::hal_backend` and `embr::os_freertos`. Embr's other options (`EMBR_TARGET`, `EMBR_WITH_BOOT`, `EMBR_WITH_LINK`, the config directories) follow the deck's. |
| `VMXDECK_BOARD` | `stm32f411ce_blackpill` | `host` / `firmware` | Selects the board: `src/client/boards/<VMXDECK_BOARD>/board.cmake` (loaded by `cmake/VmxDeckBoard.cmake`) names its family's board package (`stm32_common`, `rp2350_pico2_common` or `esp32_common`), whose code is built with the board's own values (`board_params.h`; the bootloader's likewise under `src/bootloader/boards/`): `stm32f411ce_blackpill`, `stm32g474ce_weact`, `rp2350_pico2_arm`, `rp2350_pico2_riscv`, `esp32p4_pico` or `esp32s3_feather`, each with its own `firmware-*` presets ([Hardware](hardware.md#boards)). Host builds use only its bootloader flash map, for the bootloader simulator (`vmxdeck::bootloader_board`). |
| `VMXDECK_BUILD_BOOTLOADER` | `ON` | `host` / `firmware` | Enables `src/bootloader/` (`vmxdeck::bootloader_board`, `vmxdeck::bootloader_bsp`, `vmxdeck_bootloader`, `vmxdeck_test_app_*`, and `tests/bootloader/`) plus Embr's `EMBR_WITH_BOOT`. |
| `VMXDECK_BUILD_SERVER_TEST_CLIENT` | `ON` | `host` | Enables `vmxdeck::server_test_client`, `server_test_client`, `ClientModelTest`, and Tier 4 Python integration tests. |
| `VMXDECK_BUILD_CLIENT_FRONT_PANEL_SIM` | `ON` | `host` | Enables `vmxdeck::client_front_panel_sim`, `client_front_panel_sim` (SDL2), `ClientFrontPanelSimTest`, and `vmxdeck_front_panel_tests`. |
| `VMXDECK_BUILD_TESTS` | `ON` | `host` | Enables `tests/CMakeLists.txt` (`vmxdeck_unit_tests` + two-process CTest drivers). |
| `VMXDECK_BUILD_WEB_CLIENT` | `AUTO` | `host` | `AUTO` or `ON`: build the web client's `.wasm` in an inner Emscripten build of this tree (`vmxdeck_web_client_inner`, an `ExternalProject` in `<build>/web_client`, using Ninja or Makefiles) before `vmxdeck_web_assets` embeds it. `AUTO` does so when Emscripten is found (`EMSCRIPTEN_ROOT`, `$EMSDK`, `emcc` on PATH, or the repo-local `.emsdk/` that `vmxdeck.py` installs), `ON` fails without it, `OFF` uses `VMXDECK_WEB_DIST_DIR`. |
| `VMXDECK_WEB_DIST_DIR` | `<source>/build/web` | `host` | Build directory of the `web` preset, used for the `.wasm` when it is not built inside the host build (`VMXDECK_BUILD_WEB_CLIENT` off, or no Emscripten). Without a `.wasm` there either, the page explains how to add it. |
| `VMXDECK_BUILD_APP_SDK` | `OFF` | `host` (macOS, Windows) | Adds this platform's desktop app (see Repository Layout above). macOS: `vmxdeck_app_core_sdk` (`libvmxdeck_app_core.dylib` and the headers `AppCore.h` reaches, merged into `<build>/app_sdk/`) and `apps/macos/` (`vmxdeck_macos_app`, `run_macos_app`, the Swift tests). Windows (Visual Studio generator): `apps/windows/` (`vmxdeck_bridge`, `vmxdeck_windows_app`, `run_windows_app`, the C# and snapshot tests; without `dotnet`, `vmxdeck_windows_app` only says to install the .NET 10 SDK). The `macos-app` and `windows-app` presets turn it on (Release; macOS 26 deployment target; no C++ tests or tools). |

*(Click any box in the diagrams below to jump directly to its module or topic documentation.)*

@dot "Dual-Toolchain & Backend Dispatch Pipeline"
digraph dual_toolchain_dispatch {
    rankdir=TB;
    fontname="Helvetica";
    node [fontname="Helvetica", fontsize=11, shape=box, style="rounded,filled", margin="0.18,0.10"];
    edge [fontname="Helvetica", fontsize=10, color="#475569"];

    presets [label="CMakePresets.json\nhost-debug | host-release | host-asan | host-tsan\nmacos-app | windows-app | web\nfirmware-* (6 boards x debug/release)", fillcolor="#f1f5f9", color="#64748b"];
    root [label="CMakeLists.txt\nVMXDECK_TARGET = host | firmware | web", fillcolor="#e0f2fe", color="#0284c7"];

    presets -> root;

    subgraph cluster_host_pipe {
        label="VMXDECK_TARGET = host (Linux / macOS / Windows)";
        style="rounded,dashed";
        color="#3b82f6";
        fontcolor="#1d4ed8";

        host_lang [label="Native Toolchain\nLANGUAGES C CXX (+ OBJC OBJCXX on APPLE)\nOptional flags: ASan+UBSan or TSan", fillcolor="#dbeafe", color="#2563eb"];
        host_dirs [label="src/CMakeLists.txt (Host Branch)\nShared C11 + C++20 host libraries & apps\n+ tests/CMakeLists.txt (if VMXDECK_BUILD_TESTS)", fillcolor="#dbeafe", color="#2563eb"];
        host_lang -> host_dirs;
    }

    subgraph cluster_fw_pipe {
        label="VMXDECK_TARGET = firmware (per VMXDECK_BOARD across 6 targets)";
        style="rounded,dashed";
        color="#db2777";
        fontcolor="#9d174d";

        vs_bridge [label="Embr: cmake/EmbrFirmwareVsBridge.cmake\n(Windows Visual Studio generator, STM32 & RP2350)\nDelegates firmware targets -> inner Ninja build", fillcolor="#fef3c7", color="#d97706"];
        arm_tc [label="Embr Toolchains & SDKs\nEmbrArmToolchain / EmbrRiscvToolchain / EmbrEspIdf\n(arm-none-eabi-gcc | riscv-none-elf-gcc | ESP-IDF)", fillcolor="#fce7f3", color="#db2777"];
        fw_tgt [label="Embr: cmake/EmbrFirmwareTarget.cmake\nembr_configure_firmware_toolchain() -> stm32-cmake | Pico SDK | ESP-IDF\nembr_configure_firmware_target_abi() -> CM4F | CM33 | Hazard3 | ESP-IDF", fillcolor="#fce7f3", color="#db2777"];
        fw_dirs [label="src/CMakeLists.txt (Firmware Branch)\nShared C11 + Embr (OS, HAL, drivers) + client (VMXDECK_BOARD)\n-> build/<preset>/src/client/client.elf", fillcolor="#fce7f3", color="#db2777", URL="\ref vmxdeck_client_firmware"];

        vs_bridge -> arm_tc [label="spawns inner Ninja", style=dashed];
        arm_tc -> fw_tgt;
        fw_tgt -> fw_dirs;
    }

    subgraph cluster_web_pipe {
        label="VMXDECK_TARGET = web (Emscripten -> WebAssembly)";
        style="rounded,dashed";
        color="#059669";
        fontcolor="#047857";

        web_tc   [label="cmake/VmxDeckWebTarget.cmake\nLocates Emscripten (EMSCRIPTEN_ROOT / EMSDK / .emsdk/)", fillcolor="#d1fae5", color="#059669"];
        web_dirs [label="src/CMakeLists.txt (Web Branch)\nShared C11 + Embr (codec, link_channel) + web_client\n-> vmxdeck_web_client.wasm + Node tests", fillcolor="#d1fae5", color="#059669"];
        web_tc -> web_dirs;
    }

    root -> host_lang [label="VMXDECK_TARGET=host"];
    root -> vs_bridge [label="firmware + VS generator"];
    root -> arm_tc [label="firmware + Ninja / Makefiles"];
    root -> web_tc [label="VMXDECK_TARGET=web"];
}
@enddot

Key mechanics in the `cmake/` bootstrap scripts:
- **`cmake/VmxDeckEmbr.cmake`:** Fetches [Embr](https://kohsh.github.io/embr/) at the pinned tag (`VMXDECK_EMBR_TAG`) into `.embr/src` before `project()`, so its CMake modules are on the path; `sim/embr_paths.py` also clones and auto-syncs `.embr/src` whenever `VMXDECK_EMBR_TAG` advances so Python tools stay on the same tag. `src/CMakeLists.txt` adds Embr's own tree (as `_embr` in the build directory) after the deck's shared host dependencies. `EMBR_SOURCE_DIR` (or `-DFETCHCONTENT_SOURCE_DIR_EMBR=`) points the builds and the Python tools at a local Embr checkout instead. The root `CMakeLists.txt` sets Embr's options from the deck's: `EMBR_TARGET`, the backends, `EMBR_WITH_BOOT` (the deck's bootloader), `EMBR_WITH_LINK` (Embr Link transports, secure channel, and pairing), and the board family's FreeRTOS and vendor HAL configs (`src/client/boards/<family>/config/`, `VMXDECK_BOARD_CONFIG_DIR`).
- **Embr's firmware recipes:** `EmbrFirmwareTarget.cmake` keeps every portable C11 `CMakeLists.txt` free of MCU flags by dispatching to the selected board family before `project(...)` (`stm32-cmake` + `EmbrStm32.cmake` for STM32F4/G4, `EmbrPicoSdk.cmake` for RP2350 ARM & RISC-V, or `EmbrEspIdf.cmake` for ESP32-P4 & ESP32-S3), then propagating each target's ABI flags and OS port across all firmware targets; `EmbrBootApp.cmake` provides `embr_boot_app_link()` (linking `client` and test apps into the bootloader's app slot) and `embr_boot_app_package()` (signing `.embr` update packages with `embr_boot_tool`); `EmbrArmToolchain.cmake` and `EmbrRiscvToolchain.cmake` resolve `arm-none-eabi-gcc` and `riscv-none-elf-gcc` (auto-fetching if absent); and, because MSBuild cannot invoke cross-compilers directly, `EmbrFirmwareVsBridge.cmake` makes the Visual Studio generator drive an inner Ninja build in `${CMAKE_BINARY_DIR}/ninja` for STM32 and RP2350 presets (ESP-IDF presets use Ninja directly).
- **`cmake/VmxDeckWarnings.cmake`:** Single source of the project warning policy, loaded right after `project()`. First-party targets call `vmxdeck_enable_strict_c_warnings(<target>)` or `vmxdeck_enable_strict_cxx_warnings(<target> [BASIC])`; targets that also compile vendor or runtime-stub files (`vmxdeck_board`, `client`) use `vmxdeck_enable_strict_c_warnings_on_sources(<sources>)` so vendor SDKs (STM32CubeF4/G4, Pico SDK, ESP-IDF) and runtime stubs stay unflagged. `BASIC` drops `-Wmissing-declarations` / `-Wdeprecated` for GoogleTest `TEST()` bodies and SDL's `main()`. Both C++ sets add `-Wmissing-designated-field-initializers` where the compiler has it (Clang 19 and later), so a Clang build rejects a designated initializer that leaves out a member with no default, as GCC's `-Wextra` does; spell such members out as `.member = {}`. MSVC always gets `/W4 /WX`. The same helpers make the target's linker warnings errors (`vmxdeck_enable_fatal_link_warnings(<target>)`, called directly for `client`), and `vmxdeck_silence_third_party_warnings(<target>...)` turns compiler warnings off for fetched code we build but don't own (SDL2).

### Warnings Are Errors

No build or check passes with a warning in it. Each tool enforces this itself, so a local build fails exactly where CI would:

| Tool | Where it is set | Notes |
| :--- | :--- | :--- |
| C / C++ compilers | `cmake/VmxDeckWarnings.cmake` (`-Werror`, `/WX`) | First-party targets only; vendor and fetched code is never passed to the helpers, and SDL2 is built with warnings off. Clang builds add checks that stand in for GCC's and MSVC's (`-Wmissing-designated-field-initializers`, and `-Wimplicit-int-conversion` for MSVC's C4244), so a Mac build fails where CI would |
| Linkers | `cmake/VmxDeckWarnings.cmake` (`-fatal_warnings`, `--fatal-warnings`, `/WX`) | Executables and shared libraries of first-party targets, firmware included |
| CMake itself | the hidden `vmxdeck-base` configure preset (`errors`: `dev`, `deprecated`), inherited by every preset; the inner web client build passes `-Werror=dev -Werror=deprecated` | Covers fetched dependencies' CMake files too, except CMake 4.5's "strict" checks (which author warnings as errors turn on): dependencies are added with `vmxdeck_make_third_party_available()`, which turns those off for their CMake files only |
| clang-tidy | `WarningsAsErrors: '*'` in every `.clang-tidy` | `vmxdeck.py --run lint` and the code-quality CI job fail on any finding |
| Doxygen | `WARN_AS_ERROR = FAIL_ON_WARNINGS` | |
| Swift | `-Xswiftc -warnings-as-errors` in `apps/macos/CMakeLists.txt` | Compiler only: SwiftPM adds Xcode search paths that don't exist with just the Command Line Tools, and the linker warns about them |
| C# | `TreatWarningsAsErrors` in `apps/windows/Directory.Build.props` | |

A warning that can't be fixed in this repository gets a narrow, explained exception (a `NOLINT` naming the check and the reason, a disabled check with a comment in `.clang-tidy`) rather than a looser setting. GitHub's own actions still print Node deprecation notices (`download-artifact`, `deploy-pages`); those come from the actions, and go away when GitHub updates them.

### CMake File Layout

Every target-defining `CMakeLists.txt` uses the same labelled sections, in this order, omitting any it does not need:

1. `# ==== Options & Cache Variables ====`
2. `# ==== Dependencies (FetchContent / find_package) ====`
3. `# ==== Sources ====`: named source lists, with platform-selected files appended here via `if(WIN32)` / `elseif(APPLE)` / `else()` (never `#ifdef`s in shared sources; see [Host C++ File Organization & Platform Selection](coding_style.md#4-host-c-file-organization--platform-selection))
4. `# ==== Target Definition ====`
5. `# ==== Include Directories ====`
6. `# ==== Link Libraries ====`
7. `# ==== Compile Features & Options ====`: `target_compile_features()` plus one `vmxdeck_enable_strict_*_warnings()` call per target
8. `# ==== Tests / Install / Custom Commands ====`

Files that choose between host and firmware builds keep this order and branch inside each section, as Embr's backend modules do. The root `CMakeLists.txt` adds `Toolchain (must precede project())`, `Project`, and `Subdirectories` sections, and the `cmake/*.cmake` modules hold only functions and macros, so the layout does not apply to them.

---

## Component Dependency Graph (Bottom-Up & Testing Offshoots)

Reading strictly from **bottom (`Tier 0`) to top (`Tier 6`)**, external `FetchContent`/system dependencies feed into thin **C11 interfaces** and leaf **protocol/crypto/transport** libraries, which compose into testable **UI-free core libraries**, branch into **final host/firmware executables and the desktop apps**, and feed directly into the **testing & emulation offshoots** (GoogleTest unit cases, two-process CTests, the Renode HIL suites, and the desktop apps' own suites):

![VMX Deck Bottom-Up Component Dependency Graph](../build_dependency_graph.svg)

*(Regenerate via `python3 tools/docs/generate_build_graph.py` — enforces orthogonal routing, semicircle line jumps, strictly 4 legend-matched link styles, and zero overlaps.)*

How to read the bottom-up tiers and the **four** connecting line types (with explicit direct CMake links shown directly into each consumer):
- **Solid blue lines (`PUBLIC`):** Public headers and link interfaces propagate upward to dependent targets (for example, `vmxdeck::wire_protocol` into `vmxdeck::client_core` / `vmxdeck::server_core` / `vmxdeck::server_test_client`, `embr::hal` & `embr::os` into `embr::drv` / `embr::hal_backend` / `embr::os_freertos`, and `vmx::core` into `vmxdeck::mixer_model` / `vmxdeck::server_core`, `vmxdeck::mixer_model` into `vmxdeck::app_core`, `vmxdeck::host_service` into `vmxdeck::app_core`, Embr Link (`embr::link_*`) into `vmxdeck::web_service` / `vmxdeck::host_service` / `server`, `vmxdeck::web_service` into `vmxdeck::web_assets` / `vmxdeck::host_service`, `vmxdeck::web_assets` into `server`, `vmxdeck::client_core` into `vmxdeck::web_client`, and `vmxdeck::board_spec` into `vmxdeck::client_front_panel_sim`).
- **Dotted amber lines (`INTERFACE`):** Header-only / linker-flag contracts (vendor SDKs -> `embr::board_<selected>`) and black-box runtime/emulation interfaces (`client.elf`, `client_front_panel_sim`, `server`, `server_test_client` exercised by **Tier 4 Two-Process Integration** and **Tier 5 Renode Full-ELF HIL**, and `vmxdeck_web_client_wasm` loaded by the **WebAssembly tests** under Node).
- **Dashed pink lines (`PRIVATE`):** Implementation-only libraries, third-party SDKs (`STM32CubeF4/G4`, `Pico SDK`, `ESP-IDF`, `FreeRTOS-Kernel`, `Standalone Asio`, `SDL2`, `FTXUI`, `CLI11 & fmt`), `embr::hal_backend` inside `embr::drv` / `vmxdeck::board`, direct executable composition (`client.elf` linking `vmxdeck::board`, `embr::os_backend`, `embr::drv`, `vmxdeck::client_core`, `embr::board_<selected>`), `vmxdeck::web_assets` inside `vmxdeck::app_core`, `vmxdeck::secure_identity` inside `vmxdeck::host_service` / `server` / `vmxdeck::web_client` / `vmxdeck_web_client_wasm`, `vmxdeck::client_core` inside `vmxdeck_web_client_wasm`, `vmxdeck::board_spec` inside `client.elf`, `Crow` inside `vmxdeck::web_service`, `vmxdeck::app_core` inside the two desktop apps (the macOS menu bar app through its `vmxdeck_app_core_sdk` dylib, the Windows tray app through `VmxDeckBridge`), the apps inside their own test suites, and external runtime test runners (`Renode v1.17.1`, `Python 3 & CTest`). They terminate strictly inside their consuming target and never leak upward.
- **Muted dashed violet lines (`PRIVATE (unit test)`):** Explicit `PRIVATE` test links from `vmxdeck_unit_tests` (plus `GoogleTest v1.17.0`) into the twelve testable Tiers 1–3 UI-free core targets (`vmxdeck::wire_protocol`, `vmxdeck::secure_identity`, `vmxdeck::web_service`, `vmxdeck::web_assets`, `vmxdeck::web_client`, `vmxdeck::client_core`, `vmxdeck::mixer_model`, `vmxdeck::client_front_panel_sim`, `vmxdeck::server_core`, `vmxdeck::host_service`, `vmxdeck::app_core`, `vmxdeck::server_test_client`), dimmed and routed outside production corridors so production dependencies remain prominent.

Notice four deliberate boundary separations enforced in CMake:
1. **`vmxdeck::client_core` feeds `client.elf` directly (`PRIVATE`), not through `vmxdeck::board`:** `vmxdeck::board` binds interrupt targets at boot via `vmxDeckBoardBindIrqTargets()` (`board.h`) without touching `system_context.h` or `vmxdeck::client_core`, and `embr::os_freertos` receives pre-scheduler tick/delay hooks via `embrOsCreate()` with zero HAL dependency.
2. **`embr::drv` umbrella (Embr):** Exposes `PUBLIC` header interfaces (`embr::hal` and, for `st7789`/`serial_uart`/`serial_usb`, `embr::os`) while keeping the concrete backend (`embr::hal_backend`: `stm32f4/`, `stm32g4/`, `rp2350/`, or `espidf/` on firmware, `host_hal_stub.c` on host) `PRIVATE`.
3. **`vmxdeck::client_front_panel_sim` (`vmxdeck_client_front_panel_sim_core`):** Builds as a standalone host utility library with no firmware, `vmxdeck::client_core` or `vmxdeck::wire_protocol` dependency. It builds on Embr's `embr::sim_panel` and `embr::boot_bench`. Its panel size (`kLcdWidth` / `kLcdHeight` in `DeckPanelSpec.h`) comes from the active board's `vmxdeck::board_spec`, the same header the firmware sizes its strip buffers from.
4. **`vmxdeck::board_spec`:** Header-only `INTERFACE` library registered for both toolchains. It exposes only `src/board_spec/include/vmxdeck/board/spec.h` (the deck's panel, the same on every board): plain display-geometry constants (`VMXDECK_BOARD_DISPLAY_WIDTH`, `_HEIGHT`, `_STRIP_H`, ...) with no HAL, OS or driver types. `vmxdeck::client_core` stays board-agnostic and never includes it: `client` copies the constants into a `vmxDeckUiDisplaySpec_t` that it passes to `vmxDeckUiRender()`, so the UI layout is computed at run time from whatever panel the board declares.

---

## Project-Tree Visibility & Header Encapsulation Walls

Every CMake library separates its exported public header directory (`target_include_directories(... PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)`) from internal `.c`/`.cpp`/config headers (`PRIVATE`). Heavyweight third-party SDKs and platform headers are linked **`PRIVATE`** inside wrapper targets so they never appear on the compiler include path of downstream libraries, applications, or unit tests.

Inside the C++20 host libraries the same idea goes one level further: one class per `.h`/`.cpp` pair, thin `main.cpp` files, heavy includes confined to the fewest translation units, and platform code split into CMake-selected `_windows` / `_macos` / `_linux` / `_posix` source files instead of `#ifdef`s. See [Host C++ File Organization & Platform Selection](coding_style.md#4-host-c-file-organization--platform-selection) in the coding style guide.

@dot "Header Visibility & Third-Party Isolation Walls"
digraph visibility_walls {
    rankdir=LR;
    fontname="Helvetica";
    node [fontname="Helvetica", fontsize=10, shape=box, style="rounded,filled", margin="0.14,0.08"];
    edge [fontname="Helvetica", fontsize=9];

    subgraph cluster_fw_walls {
        label="Firmware Encapsulation Walls (Zero Vendor SDK / RTOS / Pinout Leakage)";
        style="rounded";
        color="#db2777";
        fontcolor="#9d174d";

        sdk [label="Vendor SDKs (STM32CubeF4/G4, Pico SDK, ESP-IDF)\n+ boards/<family>/config/ vendor configs", fillcolor="#fee2e2", color="#dc2626"];
        rtos [label="FreeRTOS-Kernel V11.3.3 / ESP-IDF SMP FreeRTOS\n+ boards/<family>/config/FreeRTOSConfig.h", fillcolor="#fee2e2", color="#dc2626"];
        pinout [label="boards/<family>/board_config.c + <board>/board_params.h\n(Per-board GPIO/AF/peripheral pin map)", fillcolor="#fee2e2", color="#dc2626"];

        hal_pub [label="embr::hal (PUBLIC, Embr)\ninclude/embr/hal/*.h", fillcolor="#fef9c3", color="#ca8a04", URL="\ref embr_hal"];
        os_pub [label="embr::os (PUBLIC, Embr)\ninclude/embr/os/os.h", fillcolor="#ecfccb", color="#65a30d", URL="\ref embr_os"];
        board_pub [label="board.h (vmxdeck::board contract)\nvmxDeckBoardGetConfig()", fillcolor="#fbcfe8", color="#be185d", URL="\ref vmxdeck_client_firmware"];

        app_code [label="Portable C11 Drivers + Client App\nembr drivers | client_core/*.c\nclient/main.c | system_context.c | tasks/*.c", fillcolor="#dcfce7", color="#16a34a", URL="\ref vmxdeck_client_firmware"];

        sdk -> hal_pub [label="PRIVATE inside embr::hal_backend\n(WALLED OFF)", color="#dc2626", style=dashed];
        rtos -> os_pub [label="PRIVATE inside embr::os_backend\n(WALLED OFF)", color="#dc2626", style=dashed];
        pinout -> board_pub [label="PRIVATE inside vmxdeck_board\n(WALLED OFF)", color="#dc2626", style=dashed];

        hal_pub -> app_code [label="visible", color="#16a34a"];
        os_pub -> app_code [label="visible", color="#16a34a"];
        board_pub -> app_code [label="visible to client", color="#16a34a"];
    }

    subgraph cluster_host_walls {
        label="Host Encapsulation Walls (Asio / UI / CLI Isolation)";
        style="rounded";
        color="#2563eb";
        fontcolor="#1d4ed8";

        asio [label="Standalone Asio 1.36.0\n+ Threads / ws2_32 / IOKit", fillcolor="#fee2e2", color="#dc2626"];
        ftxui [label="FTXUI v6.1.9\n(Interactive TUI)", fillcolor="#fee2e2", color="#dc2626"];
        sdl2 [label="SDL2 2.32.10\n(Desktop Window/Renderer)", fillcolor="#fee2e2", color="#dc2626"];
        cli_fmt [label="CLI11 v2.7.2 + fmt 12.2.1", fillcolor="#fee2e2", color="#dc2626"];

        tr_pub [label="embr::link_transport | embr::link_serial (PUBLIC)\nEmbr's include/embr/link/*", fillcolor="#dbeafe", color="#2563eb", URL="https://kohsh.github.io/embr/group__embr__link__transport.html"];
        core_libs [label="vmxdeck::server_core | vmxdeck::host_service\nvmxdeck::server_test_client | vmxdeck::client_front_panel_sim\nvmxdeck_unit_tests", fillcolor="#dcfce7", color="#16a34a", URL="\ref vmxdeck_server"];
        exes [label="server | server_test_client\nclient_front_panel_sim", fillcolor="#e0e7ff", color="#4f46e5", URL="\ref vmxdeck_server_test_client"];

        asio -> tr_pub [label="PRIVATE inside Embr Link\n(WALLED OFF)", color="#dc2626", style=dashed];
        tr_pub -> core_libs [label="visible", color="#16a34a"];
        ftxui -> exes [label="PRIVATE inside server_test_client", color="#dc2626", style=dashed];
        sdl2 -> exes [label="PRIVATE inside client_front_panel_sim", color="#dc2626", style=dashed];
        cli_fmt -> exes [label="PRIVATE inside server & test_client", color="#dc2626", style=dashed];
        core_libs -> exes [label="visible", color="#16a34a"];
    }
}
@enddot

### Project-Tree Visibility Matrix

Every component below can only `#include` headers from its own private paths plus the transitive `PUBLIC` / `INTERFACE` trees of its linked dependencies:

| Component / Target | Own Public Tree (`PUBLIC` / `INTERFACE`) | Own Private Tree (`PRIVATE`) | Transitive Visible Trees (`PUBLIC` Links) | Explicitly Invisible / Walled-Off Trees |
| :--- | :--- | :--- | :--- | :--- |
| **`vmxdeck::wire_protocol`** | `src/wire_protocol/include` | `src/wire_protocol/` | `embr::codec` (COBS, CRC-16, framing), C11 standard library | Everything else in `src/` and all other external deps |
| **`vmxdeck::client_core`** | `src/client_core/include` | `src/client_core/` | `src/wire_protocol/include`, `embr::codec` | Embr's HAL, OS and drivers, vendor SDKs (STM32CubeF4/G4, Pico SDK, ESP-IDF), FreeRTOS, host code |
| **Embr's `embr::hal`, `embr::os`, `embr::drv`** | `include/embr/{hal,os,drv/*}` in Embr | the backends (`embr::hal_backend`: `stm32f4`, `stm32g4`, `rp2350`, `espidf`, or `host`; `embr::os_backend`: `os_freertos` or `os_espidf`, with the family's `config/`) | C11 standard library (`embr::os` for the drivers that wait) | Vendor SDKs (STM32CubeF4/G4, Pico SDK, ESP-IDF) and FreeRTOS never leak upward; see [Embr](https://kohsh.github.io/embr/) |
| **`vmxdeck::board`** (per `VMXDECK_BOARD`) | — *(strictly `PRIVATE` links; `board.h` resolved by `client`)* | the family's `src/client/boards/<family>/` (`board_boot.c`, `board_config.c`, `board_irqs.c`) with the board's `src/client/boards/<VMXDECK_BOARD>/board_params.h`, `src/client/` (`board.h`), `PRIVATE embr::hal_backend`, `PRIVATE embr::drv`, `PRIVATE embr::boot_app_*`, `embr::board_*` headers | — | `vmxdeck::client_core`, `embr::os`, vendor HAL/SDK headers, FreeRTOS kernel headers (`FreeRTOS.h` / `task.h` are **not** visible) |
| **`client`** (`client.elf`) | — | `src/client/` (`board.h`, `system_context.h`, `tasks/*.h`), `PRIVATE` links below | Direct access to `embr/hal`, `embr/os`, `embr/drv`, `embr/boot/app`, `board_spec`, `client_core/include`, `wire_protocol/include`, selected board start-up (`embr::board_*` or ESP-IDF) | `board_config.c` pin values (private to `vmxdeck::board`), backend internals (`stm32f4/`, `stm32g4/`, `rp2350/`, `espidf/`, `freertos/`), vendor SDK and FreeRTOS kernel headers |
| **`vmxdeck::secure_identity`** | `src/secure_identity/include` | `src/secure_identity/` | `embr/link/channel` (`embrLinkChannelIdentity_t`), C11 standard library | Everything else in `src/` |
| **`vmxdeck::mixer_model`** | `src/mixer_model/include` | `src/mixer_model/` (`MixerModel.cpp`, private `MixerModelState.*`, `MixerAdapter.*`, `DeviceAdapter.*`, `SessionAdapter.*`, `MixerModelConversions.h`) | `vmx::core` | `asio_standalone`, `CLI11`, `fmt`, `wire_protocol`, `vmx::mock`, `server_*`, `client_*` |
| **`vmxdeck::host_service`** | `src/host_service/include` | `src/host_service/` (`ClientHost.cpp`, `PairingLink.cpp`, `DeckFirmwareUpdate.cpp`, `BoardCatalog.cpp`, private `HostStatusModel.*`, `HostWorker.*`), `qrcodegen_cpp`, `asio_standalone` (only in `PairingLink.cpp`) | `server/include`, `web_service/include`, `embr/boot/update`, `embr/link/serial`, `embr/link/secure`, `embr/link/pairing`, `secure_identity/include` (private), `wire_protocol/include` (private, for `usb_identity.h`) | `CLI11`, `fmt`, `vmx::mock`, `mixer_model`, `client_*` |
| **`vmxdeck::app_core`** | `src/app_core/include` | `src/app_core/` (`AppCore.cpp`), `PRIVATE vmxdeck::secure_identity`, `PRIVATE vmxdeck::web_assets`, `PRIVATE vmx::mock` | `host_service/include`, `mixer_model/include` (and what they expose) | `asio_standalone`, `CLI11`, `fmt`, `client_*`; `vmx::mock` stays private |
| **`vmxdeck::server_core`** | `src/server/include` | `src/server/` (`VmxBridge.cpp`, private `VmxBridge{Mixer,Device,Session}Observer.*`, `ServerSession.cpp`) | `vmx::core`, `wire_protocol/include`, `embr/link/transport`, `embr/link/pairing` | `asio_standalone`, `CLI11`, `fmt`, `server_test_client`, `client_*` |
| **`vmxdeck_server_app`** *(internal)* | — *(private headers next to sources)* | `src/server/` (`ServerOptions`, `HostConfig`, `PortListing`, `Logging`, `ShutdownSignal_*`, `LocalTime_*`), `CLI11::CLI11` (only in `ServerOptions.cpp`), `fmt::fmt`, `PRIVATE vmxdeck::secure_identity` | `src/server/include`, `host_service/include`, `web_assets/include`, `vmx::core`, `vmx::mock`, `wire_protocol/include`, `embr/link/*`, `embr/boot/update` | `asio_standalone`, `FTXUI`, `SDL2`, `client_*` |
| **`server`** *(exe)* | — | `src/server/main.cpp`, `fmt::fmt` | `vmxdeck_server_app` (private headers by relative include), `src/server/include`, `vmx::core`, `wire_protocol/include`, `embr/link/*` | `CLI11`, `asio_standalone`, `FTXUI`, `SDL2`, `client_*` |
| **`vmxdeck::server_test_client`** (`*_core`) | `src/server_test_client/include` | `src/server_test_client/ClientModel.cpp`, private `LocalTime_*` | `wire_protocol/include`, `embr/link/transport` | `FTXUI`, `CLI11`, `fmt`, `asio_standalone`, VMX, `vmxdeck::server_core` |
| **`vmxdeck_server_test_client_app`** *(internal)* | — *(private headers next to sources)* | `src/server_test_client/` (`TestClientOptions`, `HeadlessRunner`, `InteractiveRunner`, `InteractiveView`, `InteractiveInput`, `InteractiveState.h`, `MixerRows`), `FTXUI`, `CLI11` (only in `TestClientOptions.cpp`), `fmt` | `src/server_test_client/include`, `wire_protocol/include`, `embr/link/secure` | `asio_standalone`, VMX, `vmxdeck::server_core`, `SDL2` |
| **`server_test_client`** *(exe)* | — | `src/server_test_client/main.cpp`, `fmt` | `vmxdeck_server_test_client_app` (private headers by relative include), `src/server_test_client/include`, `wire_protocol/include`, `embr/link/secure` | `asio_standalone`, VMX, `vmxdeck::server_core`, `SDL2` |
| **`vmxdeck::client_front_panel_sim`** (`*_core`) | `src/client_front_panel_sim/include` | `src/client_front_panel_sim/` (`DeckPanelSpec.cpp`) | C++20 stdlib, `<vmxdeck/board/spec.h>` (`vmxdeck::board_spec`), `embr::sim_panel`, `embr::boot_bench` | `client_core`, `wire_protocol`, `SDL2`, `asio_standalone`, VMX, `server*` |
| **`client_front_panel_sim`** *(exe)*, `vmxdeck_client_front_panel_sim_app` | — | `src/client_front_panel_sim/` (`main.cpp`; `DeckPanelApp`, `DeckPanelRenderer`, `SdlDraw` in the library), `SDL2` | `src/client_front_panel_sim/include`, `embr::sim_panel`, `embr::boot_bench` | `client_core`, `wire_protocol`, `asio_standalone`, `FTXUI`, `server*` |
| **`vmxdeck_unit_tests`** *(exe)* | — | `tests/`, `GTest::gtest_main`, `GTest::gmock`, `asio_standalone`, `embr::sim_test_support` | `src/server/` and `src/server_test_client/` private headers of `vmxdeck_server_app` / `vmxdeck_server_test_client_app` (explicit `PRIVATE` include paths), public include trees of `server_core`, `host_service`, `app_core`, `mixer_model`, `web_service`, `web_assets`, `web_client`, `secure_identity`, `wire_protocol`, `client_core`, `server_test_client`, `client_front_panel_sim`, Embr Link, `embr::sim_panel`, `embr::boot_bench`, `embr::boot_update`, `embr::boot_protocol` | `FTXUI`, `SDL2`, `CLI11`, `fmt`, private `.cpp`/internal `src/client/` firmware files |

---

## Complete Target & FetchContent Inventory

### CMake Targets Across Host & Firmware

| CMake Target | Alias | Kind | Language | `VMXDECK_TARGET` | Direct `target_link_libraries` | Source Directory |
| :--- | :--- | :---: | :---: | :---: | :--- | :--- |
| `vmxdeck_wire_protocol` | `vmxdeck::wire_protocol` | `STATIC` | C11 | `host`, `firmware` & `web` | `PUBLIC embr::codec` | `src/wire_protocol/` |
| `vmxdeck_client_core` | `vmxdeck::client_core` | `STATIC` | C11 | `host`, `firmware` & `web` | `PUBLIC vmxdeck::wire_protocol` | `src/client_core/` |
| Embr's modules | C11: `embr::codec`, `embr::hal` / `embr::hal_backend`, `embr::os` / `embr::os_backend` (`os_freertos` or `os_espidf`), `embr::drv`, `embr::board_<selected>`, `embr::boot_{image,protocol,contract,core,port_*,port_*_display,app,app_*}`, `embr::link_channel`; C++20: `embr::link_{transport,serial,pairing,secure}`, `embr::boot_update`, `embr::boot_bench`, `embr::sim_panel`, `embr::sim_test_support`, `embr_boot_tool` | `STATIC` / `INTERFACE` / `OBJECT` / `EXECUTABLE` | C11 & C++20 | `host`, `firmware` & `web` | See [Embr's documentation](https://kohsh.github.io/embr/) | Embr (`cmake/VmxDeckEmbr.cmake`) |
| `vmxdeck_board_spec` | `vmxdeck::board_spec` | `INTERFACE` | C11 header | `host` / `firmware` | — | `src/board_spec/` (`include/`) |
| `vmxdeck_board` | `vmxdeck::board` | `OBJECT` | C11 | `firmware` | `PRIVATE embr::hal_backend`, `embr::drv`, `embr::boot_app_<family>` | `src/client/boards/<package>/` (the board's family, `VMXDECK_BOARD_PACKAGE`) with `src/client/boards/<VMXDECK_BOARD>/board_params.h` |
| `client` (`client.elf`) | — | `EXECUTABLE` | C11 + ASM | `firmware` | `PRIVATE vmxdeck::board`, `vmxdeck::board_spec`, `vmxdeck::wire_protocol`, `vmxdeck::client_core`, `embr::drv`, `embr::hal_backend`, `embr::os_backend`, `embr::boot_app`, `embr::board_<selected>` (or ESP-IDF) | `src/client/` |
| `vmxdeck_bootloader_board` | `vmxdeck::bootloader_board` | `STATIC` | C11 | `host` & `firmware` | `PUBLIC embr::boot_contract`, `embr::boot_core` | `src/bootloader/boards/<package>/bl_board.c` with `src/bootloader/boards/<VMXDECK_BOARD>/include/` |
| `vmxdeck_bootloader_bsp` | `vmxdeck::bootloader_bsp` | `STATIC` | C11 | `firmware` | `PUBLIC embr::boot_port_<family>`, `vmxdeck::bootloader_board` | `src/bootloader/boards/<package>/bl_bsp.c` |
| `vmxdeck_bootloader` | — | `EXECUTABLE` | C11 + ASM | `firmware` | `PRIVATE embr::boot_core`, `embr::boot_port_<family>`, `embr::boot_port_<family>_display` (when `VMXDECK_BL_DISPLAY`), `vmxdeck::bootloader_bsp` (on ESP32: ESP-IDF 2nd-stage + `factory` update app) | `src/bootloader/firmware/bootloader/` |
| `vmxdeck_test_app_<kind>` | — | `EXECUTABLE` | C11 + ASM | `firmware` | `PRIVATE vmxdeck::bootloader_bsp`, `embr::boot_app` | `src/bootloader/firmware/test_app/` |
| `asio_standalone` | — | `INTERFACE` | C++ | `host` | `INTERFACE ws2_32`, `mswsock` (on `WIN32`) | Embr's `cmake/EmbrHostDeps.cmake` (`embr_fetch_asio()`) |
| `monocypher` | — | `STATIC` | C99 | `host` / `web` | — (Monocypher 4.0.2's `monocypher.c`, fetched) | Embr's `cmake/EmbrMonocypher.cmake` |
| `vmxdeck_secure_identity` | `vmxdeck::secure_identity` | `STATIC` | C11 | `host` / `web` | `PUBLIC embr::link_channel` | `src/secure_identity/` |
| `vmxdeck_mixer_model` | `vmxdeck::mixer_model` | `STATIC` | C++20 | `host` | `PUBLIC vmx::core` | `src/mixer_model/` |
| `vmxdeck_host_service` | `vmxdeck::host_service` | `STATIC` | C++20 | `host` | `PUBLIC vmxdeck::server_core`, `embr::link_pairing`, `embr::link_secure`, `embr::link_serial`, `vmxdeck::web_service`, `embr::boot_update`; `PRIVATE vmxdeck::secure_identity`, `vmxdeck::wire_protocol`, `qrcodegen_cpp`, `asio_standalone`, `Threads::Threads` | `src/host_service/` |
| `vmxdeck_web_client` | `vmxdeck::web_client` | `STATIC` | C11 | `host` / `web` | `PUBLIC vmxdeck::client_core`; `PRIVATE vmxdeck::secure_identity` | `src/web_client/` |
| `vmxdeck_web_client_wasm` | — | `vmxdeck_web_client.wasm` (standalone, no imports) | C11 | `web` | `PRIVATE vmxdeck::client_core`, `vmxdeck::secure_identity`; exports the `web_client.h` API and its memory | `src/web_client/` |
| `vmxdeck_web_service` | `vmxdeck::web_service` | `STATIC` | C++20 | `host` | `PUBLIC embr::link_transport`; `PRIVATE crow_headers` (Crow on `asio_standalone`), `Threads::Threads` | `src/web_service/` |
| `vmxdeck_web_assets` | `vmxdeck::web_assets` | `STATIC` | C++20 | `host` | `PUBLIC vmxdeck::web_service`; generated `web_assets_data.inc` (target `vmxdeck_web_assets_data`, `tools/cmake/embed_files.cmake`, run on every build) | `src/web_assets/` |
| `vmxdeck_app_core` | `vmxdeck::app_core` | `STATIC` | C++20 | `host` | `PUBLIC vmxdeck::mixer_model`, `vmxdeck::host_service`; `PRIVATE vmx::mock`, `vmxdeck::web_assets`, `vmxdeck::secure_identity` | `src/app_core/` |
| `vmxdeck_app_core_sdk` | — | `SHARED` (`libvmxdeck_app_core.dylib`) | C++20 | `host` (macOS, `VMXDECK_BUILD_APP_SDK`) | Same sources and links as `vmxdeck_app_core`; a post-build step (`tools/cmake/copy_headers.cmake`) merges its public include directories into `<build>/app_sdk/include` | `src/app_core/` |
| `vmxdeck_macos_app` | — | custom (`VMX Deck.app`) | Swift 6 (SwiftPM) | `host` (macOS, `VMXDECK_BUILD_APP_SDK`) | depends on `vmxdeck_app_core_sdk`; runs `tools/macos/swift.sh build` and `tools/macos/bundle_app.sh`; `run_macos_app` opens the result | `apps/macos/` |
| `vmxdeck_windows_app` | — | custom (`VmxDeckMixer/` folder) | C# (.NET 10, WinUI 3) | `host` (Windows, `VMXDECK_BUILD_APP_SDK`) | depends on `vmxdeck_bridge`; runs `dotnet publish` of `apps/windows/VmxDeckMixer`; `run_windows_app` starts the result | `apps/windows/` |
| `vmxdeck_web_client_inner` | — | `ExternalProject` (inner `VMXDECK_TARGET=web` build) | C11 | `host` (`VMXDECK_BUILD_WEB_CLIENT`, Emscripten found) | builds `vmxdeck_web_client_wasm` in `<build>/web_client`; `vmxdeck_web_assets_data` depends on it | `src/web_assets/` |
| `vmxdeck_bridge` | — | `SHARED` (`VmxDeckBridge.dll`, a .NET 10 assembly) | C++20, C++/CLI (`/clr:netcore`) | `host` (Windows, `VMXDECK_BUILD_APP_SDK`, Visual Studio generator) | `PRIVATE vmxdeck::app_core`; output in `<build>/app_sdk/bin` with `Ijwhost.dll`, referenced by the C# projects through `apps/windows/VmxDeckBridge.props` | `apps/windows/VmxDeckBridge/` |
| `vmxdeck_server_core` | `vmxdeck::server_core` | `STATIC` | C++20 | `host` | `PUBLIC vmx::core`, `embr::link_pairing`, `vmxdeck::wire_protocol`, `embr::link_transport` | `src/server/` |
| `vmxdeck_server_app` | — | `STATIC` | C++20 | `host` | `PUBLIC vmxdeck::server_core`, `embr::link_serial`, `vmxdeck::host_service`, `vmxdeck::web_assets`, `vmx::mock`; `PRIVATE vmxdeck::secure_identity`, `CLI11::CLI11`, `fmt::fmt` | `src/server/` |
| `server` | — | `EXECUTABLE` | C++20 | `host` | `PRIVATE vmxdeck_server_app`, `fmt::fmt` | `src/server/` |
| `vmxdeck_server_test_client_core` | `vmxdeck::server_test_client` | `STATIC` | C++20 | `host` | `PUBLIC vmxdeck::wire_protocol`, `embr::link_transport` | `src/server_test_client/` |
| `vmxdeck_server_test_client_app` | — | `STATIC` | C++20 | `host` | `PUBLIC vmxdeck::server_test_client`, `embr::link_secure`, `embr::link_serial`; `PRIVATE CLI11::CLI11`, `fmt::fmt`, `ftxui::component` | `src/server_test_client/` |
| `server_test_client` | — | `EXECUTABLE` | C++20 | `host` | `PRIVATE vmxdeck_server_test_client_app`, `fmt::fmt` | `src/server_test_client/` |
| `vmxdeck_client_front_panel_sim_core` | `vmxdeck::client_front_panel_sim` | `STATIC` | C++20 | `host` | `PUBLIC vmxdeck::board_spec`, `embr::sim_panel`, `embr::boot_bench` | `src/client_front_panel_sim/` |
| `vmxdeck_client_front_panel_sim_app` | — | `STATIC` | C++20 | `host` | `PUBLIC vmxdeck::client_front_panel_sim`, `SDL2::SDL2` / `SDL2::SDL2-static` | `src/client_front_panel_sim/` |
| `client_front_panel_sim` | — | `EXECUTABLE` | C++20 | `host` | `PRIVATE vmxdeck_client_front_panel_sim_app`, `SDL2::SDL2main` | `src/client_front_panel_sim/` |
| `vmxdeck_front_panel_tests` | — | `EXECUTABLE` | C++20 | `host` | `PRIVATE vmxdeck_client_front_panel_sim_app`, `embr::sim_test_support`, `GTest::gtest_main`, `GTest::gmock` | `tests/` |
| `vmxdeck_unit_tests` | — | `EXECUTABLE` | C++20 | `host` | `PRIVATE vmxdeck::server_core`, `vmxdeck::app_core`, `vmxdeck::host_service`, `vmxdeck::mixer_model`, `vmxdeck::web_service`, `vmxdeck::web_assets`, `vmxdeck::web_client`, `vmx::mock`, `vmxdeck_server_app`, `embr::link_secure`, `embr::link_serial`, `embr::boot_update`, `embr::boot_protocol`, `embr::sim_test_support`, `vmxdeck::secure_identity`, `vmxdeck::wire_protocol`, `vmxdeck::client_core`, `asio_standalone`, `GTest::gtest_main`, `GTest::gmock`, optional `vmxdeck::server_test_client` + `vmxdeck_server_test_client_app` / `vmxdeck::client_front_panel_sim` | `tests/` |
| `vmxdeck_bootloader_tests` | — | `EXECUTABLE` | C++20 | `host` (`VMXDECK_BUILD_BOOTLOADER`) | `PRIVATE vmxdeck_server_app`, `vmxdeck::bootloader_board`, `vmxdeck::host_service`, `vmxdeck::wire_protocol`, `embr::boot_sim` (and through it `embr::boot_update`), `embr::sim_test_support`, `vmx::mock`, `GTest::gtest_main` | `tests/bootloader/` |

### External `FetchContent` & System Dependencies

| Dependency | Pinned Version / Tag | Resolved By | Encapsulating Target(s) | Notes |
| :--- | :--- | :--- | :--- | :--- |
| **Embr** | `v2.5.4` (`VMXDECK_EMBR_TAG`) | `cmake/VmxDeckEmbr.cmake` | Its modules, linked by name (`embr::*`) | The deck's framework: firmware toolchain recipes, codec, OS, HAL, drivers, bare boards, Embr Boot, Embr Link, digital-twin simulator libraries (`sim_panel`, `boot_bench`, `sim_test_support`), multi-board Renode models, and Python tooling (`embr.workbench` powering `vmxdeck.py`, `embr.e2e`, `embr.emulator`, `embr.renode.boot_e2e`, `embr.boot.*`, `embr.docs.*`, `embr.format_code`, `embr.release`). |
| **Asio (Standalone)** | `asio-1-36-0` | Embr's `cmake/EmbrHostDeps.cmake` (`embr_fetch_asio()`, called by Embr Link, which the deck turns on with `EMBR_WITH_LINK`) | `asio_standalone` (`PRIVATE` in `embr_link_transport`, `embr_link_serial`, `vmxdeck_host_service`, and Crow) | Asynchronous TCP, serial, and timer I/O (`ASIO_STANDALONE`, `ASIO_NO_DEPRECATED`). |
| **Crow** | `v1.3.5` | `src/web_service/CMakeLists.txt` | `crow_headers` (`PRIVATE` in `vmxdeck_web_service`; header-only, its own CMake project not built) | HTTP server for the web mixer page and the `/ws` WebSocket endpoint, on the same standalone Asio (`CROW_DISABLE_STATIC_DIR`). |
| **QR Code generator (Nayuki)** | `v1.8.0` | `src/host_service/CMakeLists.txt` | `qrcodegen_cpp` (`PRIVATE` in `vmxdeck_host_service`; its C++ source compiled directly, the repository's own build not used) | QR codes for pairing links: the apps' **Add Device** sheet and `server --pair`. |
| **CLI11** | `v2.7.2` | `cmake/VmxDeckHostDeps.cmake` (called by `src/CMakeLists.txt`) | `PRIVATE` in `server` and `server_test_client` | Command-line option parsing. |
| **fmt** | `12.2.1` | `cmake/VmxDeckHostDeps.cmake` (called by `src/CMakeLists.txt`) | `PRIVATE` in `server` and `server_test_client` | Formatted console logging and TUI output (`FMT_SYSTEM_HEADERS=ON`). |
| **VMX** | `v0.6.2` | `cmake/VmxDeckHostDeps.cmake` | `PUBLIC` in `vmxdeck_mixer_model` and `vmxdeck_server_core` (`vmx::core`); `vmx::mock` in `server`, `vmxdeck_app_core` and the tests | Cross-platform CoreAudio (macOS `OBJC`/`OBJCXX`) / WASAPI (Windows) audio session control, peak rates per mixer observer, volume memory, transient system process filtering & WebKit host attribution on macOS, and the mock and fake mixers (`vmx::mock`). |
| **FTXUI** | `v6.1.9` | `src/server_test_client/CMakeLists.txt` | `PRIVATE` in `server_test_client` (`ftxui::component`) | Interactive terminal UI; cleanly excluded from `vmxdeck_server_test_client_core`. |
| **SDL2** | `2.32.10` *(fallback)* | `src/client_front_panel_sim/CMakeLists.txt` | `vmxdeck_client_front_panel_sim_app`, for `client_front_panel_sim` and `vmxdeck_front_panel_tests` | Reuses system `find_package(SDL2 QUIET)` when installed, or fetches prebuilt VC (Win) / builds static SDL2 (Unix). |
| **GoogleTest / GoogleMock** | `v1.17.0` | `tests/CMakeLists.txt` | `PRIVATE` in `vmxdeck_unit_tests`, `vmxdeck_bootloader_tests`, and `vmxdeck_wasm_tests` | Unit test runner and mock assertions. |
| **stm32-cmake** | `8cafff4e6fc97bbdee786129fcd79180d757014e` | Embr's `cmake/EmbrFirmwareTarget.cmake` | Firmware toolchain (`stm32_gcc.cmake`) | Provides `stm32/f4` & `stm32/g4`, `stm32_fetch_cmsis`, `stm32_fetch_hal`, linker script & size reporting. |
| **CMSIS & STM32CubeF4 / STM32CubeG4** | Managed via `stm32-cmake` | Embr's `cmake/EmbrStm32.cmake` | `PRIVATE` in `embr_hal_stm32f4` / `embr_hal_stm32g4`; start-up through `embr::board_stm32*` | Vendor register headers and HAL drivers remain invisible above `embr::hal`; the deck's `stm32{f4,g4}xx_hal_conf.h` live in `src/client/boards/stm32_common/config/`. |
| **Raspberry Pi Pico SDK** | `2.2.0` | Embr's `cmake/EmbrPicoSdk.cmake` | `PRIVATE` in `embr_hal_rp2350`, `embr_board_rp2350_pico2`, `embr_boot_port_rp2350` | Builds both RP2350 ARM Cortex-M33 and Hazard3 RISC-V targets (`picotool` validates and generates UF2 images). |
| **ESP-IDF** | `v5.4.5` | Embr's `cmake/EmbrEspIdf.cmake` | `PRIVATE` in `embr_hal_espidf`, `embr_os_espidf`, `embr_boot_port_espidf` | External SDK (installed into `.espidf/` by the workbench) supplying ESP32-P4 RISC-V and ESP32-S3 Xtensa toolchains, SMP FreeRTOS, and `esptool`. |
| **FreeRTOS-Kernel** | `V11.3.3` | Embr's `src/os/freertos/CMakeLists.txt` | `PRIVATE` in `embr_os_freertos` (`freertos_kernel`) | `GCC_ARM_CM4F` (STM32F4/G4), `GCC_ARM_CM33_NTZ_NONSECURE` (Pico 2 ARM), and `RP2350_RISC-V` (Pico 2 RISC-V) ports with heap 4 (ESP32 boards use ESP-IDF's bundled SMP FreeRTOS). |
| **Arm GNU Toolchain & RISC-V GCC** | Arm `13.2.rel1` / RISC-V `14.2.0-3` *(fallbacks)* | Embr's `EmbrArmToolchain.cmake`, `EmbrRiscvToolchain.cmake` | Compiler toolchains (`arm-none-eabi-gcc`, `riscv-none-elf-gcc`) | Auto-discovered first; downloaded only when absent locally. |
| **Ninja** | `v1.12.1` *(Win VS fallback)* | Embr's `cmake/EmbrFirmwareVsBridge.cmake` | Inner firmware build generator on VS | Reuses PATH / Visual Studio bundled Ninja before fetching `ninja-win.zip`. |
