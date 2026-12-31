#!/usr/bin/env python3
"""
VMX Deck (vmxdeck.py) — All-in-One Bootstrap, Unified Build & Keyboard TUI Workbench.

Built on Embr's reusable workbench framework (`embr.workbench`: `WorkbenchApp`,
`WorkbenchConfig`, `PrereqRegistry`, and the `cmake` / `quality` recipe packs).
This file keeps only VMX Deck's product-specific prerequisites (Swift / .NET),
workspace artifacts, desktop/web/hardware/Renode recipes, and interactive forms.

Zero third-party Python dependencies (pure Python 3.10+ standard library).
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time
import webbrowser
from dataclasses import dataclass
from pathlib import Path
from typing import Callable, Optional

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent / "sim"))
sys.path.insert(0, str(Path(__file__).resolve().parent / "tools/firmware"))
from embr_paths import import_embr  # noqa: E402

import_embr()
import full_image  # noqa: E402  (tools/firmware: the boards' flash maps)
from full_image import boards as deck_boards  # noqa: E402  (tools/board/boards.py)
from embr.workbench import (  # noqa: E402
    BoardPresetSpec,
    PresetSpec,
    PrereqRegistry,
    PrereqSpec,
    RecipeBook,
    WorkbenchApp,
    WorkbenchConfig,
    WorkbenchItem,
    run_gate,
    status_pill,
)
from embr.workbench.packs.cmake import (  # noqa: E402
    build_and_test_ninja,
    build_preset,
    register_cmake_recipes,
    run_ctest,
)
from embr.workbench.packs.quality import (  # noqa: E402
    register_quality_recipes,
    run_docs,
    run_format,
    run_lint,
)
from embr.workbench.tools import (  # noqa: E402
    ARCH,
    IS_LINUX,
    IS_MACOS,
    IS_WINDOWS,
    PosixPtyBridge,
    PrereqStatus,
    build_child_env,
    cmd_version,
    configure_and_build_preset,
    detect_linux_pkg_manager,
    doxygen_problem,
    find_brew_prefix,
    find_built_binary,
    find_doxygen,
    find_emscripten,
    find_espidf,
    find_flash_tools,
    find_free_tcp_port,
    install_openocd_portable_windows,
    list_serial_ports,
    parallel_args,
    run_cmd_live,
    set_config,
    wait_tcp,
)
from embr.workbench.tui import (  # noqa: E402
    FormField,
    c_bold,
    c_cyan,
    c_dim,
    c_green,
    c_red,
    c_yellow,
    pause_after_command,
    tui_confirm,
    tui_form,
)

REPO_ROOT = Path(__file__).resolve().parent
HOST_PRESETS = ("host-debug", "host-release", "host-asan", "host-tsan")
FIRMWARE_PRESETS = (
    "firmware-debug",
    "firmware-release",
    "firmware-g474-debug",
    "firmware-g474-release",
    "firmware-pico2-arm-debug",
    "firmware-pico2-arm-release",
    "firmware-pico2-riscv-debug",
    "firmware-pico2-riscv-release",
    "firmware-esp32p4-debug",
    "firmware-esp32p4-release",
    "firmware-esp32s3-debug",
    "firmware-esp32s3-release",
)
#: The deck boards' presets, from their one table (tools/board/boards.py).
BOARDS: tuple[BoardPresetSpec, ...] = tuple(
    BoardPresetSpec(
        name=b.name,
        label=b.label,
        firmware_debug_preset=b.debug_preset,
        firmware_release_preset=b.release_preset,
        bootloader_board=b.name,
        required_prereqs=b.required_prereqs,
    )
    for b in deck_boards.BOARDS
)
APP_PRESET = "macos-app" if IS_MACOS else ("windows-app" if IS_WINDOWS else "")
WEB_WASM = REPO_ROOT / "build" / "web" / "src" / "web_client" / "vmxdeck_web_client.wasm"
MACOS_APP_BUNDLE = REPO_ROOT / "build" / "macos-app" / "VMX Deck.app"
WINDOWS_APP_DIR = REPO_ROOT / "build" / "windows-app" / "VmxDeckMixer"
WINDOWS_APP_EXE = WINDOWS_APP_DIR / "VmxDeckMixer.exe"

CONFIG = WorkbenchConfig(
    repo_root=REPO_ROOT,
    title="VMX Deck",
    prog="python3 vmxdeck.py",
    host_presets=HOST_PRESETS,
    firmware_presets=FIRMWARE_PRESETS,
    default_host_preset="host-debug",
    default_firmware_preset="firmware-debug",
    boards=BOARDS,
    default_board=deck_boards.DEFAULT_BOARD,
    renode_version="1.17.1",
    openocd_version="0.12.0-7",
    emsdk_version="7.0.5",  # keep in step with EMSDK_VERSION in .github/workflows/
    format_roots=("src", "tests"),
    lint_roots=("src", "tests"),
    lint_shard_env="VMXDECK_LINT_SHARD",
)
set_config(CONFIG)

DOCS_PRE_STEPS = ([sys.executable, "-B", str(REPO_ROOT / "tools/docs/embr_tag.py")],)
DOCS_POST_STEPS = ([sys.executable, "-B", str(REPO_ROOT / "tools/docs/check_site.py")],)
FORMATTER_SCRIPT = REPO_ROOT / "tools/format/format_code.py"


# ==============================================================================
# Product-Specific Prerequisites (macOS Swift & Windows .NET + C++/CLI)
# ==============================================================================

VS_BRIDGE_COMPONENTS = (
    "Microsoft.VisualStudio.Workload.VCTools",
    "Microsoft.VisualStudio.Component.VC.CLI.Support",
    "Microsoft.NetCore.Component.SDK",  # brings MSBuild's .NET SDK resolver
)
VS_BUILDTOOLS_WINGET_ID = "Microsoft.VisualStudio.BuildTools"
CMAKE_MIN_FOR_VS18 = (4, 2)


def find_vswhere() -> Optional[Path]:
    vswhere = (
        Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"))
        / "Microsoft Visual Studio"
        / "Installer"
        / "vswhere.exe"
    )
    return vswhere if vswhere.is_file() else None


def dotnet_min_msbuild_major(dotnet_p: str) -> int:
    sdk_root = Path(dotnet_p).resolve().parent / "sdk"
    files = sorted(sdk_root.glob("*/minimumMSBuildVersion")) if sdk_root.is_dir() else []
    if files:
        m = re.match(r"\s*(\d+)", files[-1].read_text(errors="replace"))
        if m:
            return int(m.group(1))
    return 17


def windows_app_toolchain_problem(dotnet_p: Optional[str]) -> str:
    """Empty when the Windows app's native+managed toolchain is ready, else a short reason."""
    if not IS_WINDOWS:
        return ""
    vswhere = find_vswhere()
    if not vswhere:
        return "Visual Studio (with C++/CLI) not found"
    env_path = build_child_env().get("PATH")
    min_ver = dotnet_min_msbuild_major(dotnet_p) if dotnet_p else 17
    base = [str(vswhere), "-products", "*", "-version", f"[{min_ver}.0,)"]
    try:
        has_vs = bool(subprocess.check_output([*base, "-property", "installationPath"], text=True, timeout=5).strip())
        if not has_vs:
            return f"Visual Studio {min_ver}+ needed by this .NET SDK"
        has_cli = bool(
            subprocess.check_output(
                [*base, "-requires", *VS_BRIDGE_COMPONENTS, "-property", "installationPath"],
                text=True,
                timeout=5,
            ).strip()
        )
        if not has_cli:
            return "VS C++/CLI component (VC.CLI.Support) missing"
        ver = subprocess.check_output(
            [*base, "-requires", *VS_BRIDGE_COMPONENTS, "-latest", "-property", "installationVersion"],
            text=True,
            timeout=5,
        ).strip()
    except Exception:
        return "could not query Visual Studio"
    m = re.match(r"(\d+)", ver)
    if m and int(m.group(1)) >= 18:
        cmake_p = shutil.which("cmake", path=env_path)
        cv = cmd_version([cmake_p, "--version"]) if cmake_p else ""
        cm = re.search(r"(\d+)\.(\d+)", cv)
        if cm and (int(cm.group(1)), int(cm.group(2))) < CMAKE_MIN_FOR_VS18:
            return f"CMake {CMAKE_MIN_FOR_VS18[0]}.{CMAKE_MIN_FOR_VS18[1]}+ needed for Visual Studio {m.group(1)}"
    return ""


def _check_swift(_config: WorkbenchConfig, search_path: str) -> PrereqStatus:
    swift_p = shutil.which("swift", path=search_path)
    return PrereqStatus(
        "swift",
        "Swift 6 (macOS menu bar app)",
        "optional",
        bool(swift_p),
        path=swift_p or "",
        version=cmd_version([swift_p, "--version"]) if swift_p else "",
        note="" if swift_p else "Optional (comes with the Xcode Command Line Tools; `--run macos-app`)",
    )


def _install_swift(_config: WorkbenchConfig) -> None:
    print(c_yellow("  Triggering Xcode Command Line Tools installer..."))
    run_cmd_live(["xcode-select", "--install"])


def _check_dotnet(_config: WorkbenchConfig, search_path: str) -> PrereqStatus:
    dotnet_p = shutil.which("dotnet", path=search_path)
    sdks = cmd_version([dotnet_p, "--list-sdks"]) if dotnet_p else ""
    has_net10 = bool(re.search(r"^1[0-9]\.", sdks, re.MULTILINE))
    problem = windows_app_toolchain_problem(dotnet_p) if has_net10 else ""
    return PrereqStatus(
        "dotnet",
        ".NET 10 SDK + VS C++/CLI (Windows tray app)",
        "optional",
        has_net10 and not problem,
        path=dotnet_p or "",
        version=cmd_version([dotnet_p, "--version"]) if dotnet_p else "",
        note=problem if has_net10 else "Optional (`--run windows-app`; the bridge also needs VS's C++/CLI component)",
    )


def _install_dotnet(_config: WorkbenchConfig) -> None:
    winget = shutil.which("winget")
    if not winget:
        print(c_yellow("  winget not found; install the .NET 10 SDK and Visual Studio C++/CLI manually."))
        return
    wg = [winget, "install", "-e", "--accept-source-agreements", "--accept-package-agreements"]
    env_path = build_child_env().get("PATH")
    dotnet_p = shutil.which("dotnet", path=env_path)
    sdks = cmd_version([dotnet_p, "--list-sdks"]) if dotnet_p else ""
    if not re.search(r"^1[0-9]\.", sdks, re.MULTILINE):
        run_cmd_live([*wg, "--id", "Microsoft.DotNet.SDK.10"])
        dotnet_p = shutil.which("dotnet", path=build_child_env().get("PATH"))
    problem = windows_app_toolchain_problem(dotnet_p)
    if "Visual Studio" in problem or "MSBuild" in problem:
        adds = " ".join(f"--add {c}" for c in VS_BRIDGE_COMPONENTS)
        print(c_yellow("  Installing Visual Studio Build Tools for the C++/CLI bridge (several GB; approve the prompt)..."))
        run_cmd_live(
            [
                *wg,
                "--id",
                VS_BUILDTOOLS_WINGET_ID,
                "--override",
                f"--wait --passive --norestart --includeRecommended {adds}",
            ]
        )
        problem = windows_app_toolchain_problem(dotnet_p)
    if "CMake" in problem:
        run_cmd_live([*wg, "--id", "Kitware.CMake"])
        problem = windows_app_toolchain_problem(dotnet_p)
    if problem:
        print(c_red(f"  Windows app toolchain still incomplete: {problem}"))
    else:
        print(c_green("  Windows app toolchain ready (.NET SDK, Visual Studio C++/CLI, CMake)."))


# What host builds need on Linux beside the compiler: (header, its package for apt-get, dnf and pacman)
LINUX_HEADERS = (
    ("pulse/pulseaudio.h", ("libpulse-dev", "pulseaudio-libs-devel", "libpulse")),  # VMX
    ("X11/Xlib.h", ("libx11-dev", "libX11-devel", "libx11")),  # The front panel's SDL2
    ("X11/extensions/Xext.h", ("libxext-dev", "libXext-devel", "libxext")),
)
# What Integration.LinuxMixer runs: (command, its package for each)
LINUX_SOUND_TOOLS = (
    ("pipewire", ("pipewire", "pipewire", "pipewire")),
    ("pipewire-pulse", ("pipewire-pulse", "pipewire-pulseaudio", "pipewire-pulse")),
    ("wireplumber", ("wireplumber", "wireplumber", "wireplumber")),
    ("pactl", ("pulseaudio-utils", "pulseaudio-utils", "libpulse")),
    ("dbus-run-session", ("dbus-daemon", "dbus-daemon", "dbus")),
)


def _missing_linux_headers() -> list[tuple[str, tuple[str, str, str]]]:
    return [entry for entry in LINUX_HEADERS if not (Path("/usr/include") / entry[0]).is_file()]


def _check_linux_headers(_config: WorkbenchConfig, _search_path: str) -> PrereqStatus:
    missing = _missing_linux_headers()
    return PrereqStatus(
        "linux_headers",
        "libpulse + X11 headers (host builds)",
        "core",
        not missing,
        path="/usr/include",
        version="" if missing else "libpulse, Xlib, Xext",
        note=f"missing {', '.join(header for header, _ in missing)}" if missing else "",
    )


def _check_linux_sound(_config: WorkbenchConfig, search_path: str) -> PrereqStatus:
    missing = [tool for tool, _ in LINUX_SOUND_TOOLS if not shutil.which(tool, path=search_path)]
    return PrereqStatus(
        "linux_sound",
        "PipeWire + pactl (Linux mixer test)",
        "optional",
        not missing,
        path=shutil.which("pipewire", path=search_path) or "",
        version="" if missing else "pipewire, wireplumber, pactl",
        note=f"Optional (Integration.LinuxMixer is skipped without: {', '.join(missing)})" if missing else "",
    )


def _install_linux_packages(packages: list[tuple[str, str, str]]) -> None:
    commands = {
        "apt-get": ["sudo", "apt-get", "install", "-y"],
        "dnf": ["sudo", "dnf", "install", "-y"],
        "pacman": ["sudo", "pacman", "-S", "--needed", "--noconfirm"],
    }
    manager = detect_linux_pkg_manager()
    if manager is None:
        print(c_yellow("  Unrecognized Linux package manager; docs/topics/development.md names the packages."))
        return
    if manager == "apt-get":
        run_cmd_live(["sudo", "apt-get", "update"])
    column = list(commands).index(manager)
    run_cmd_live([*commands[manager], *dict.fromkeys(names[column] for names in packages)])


def _install_linux_headers(_config: WorkbenchConfig) -> None:
    _install_linux_packages([names for _, names in _missing_linux_headers()])


def _install_linux_sound(_config: WorkbenchConfig) -> None:
    _install_linux_packages([names for tool, names in LINUX_SOUND_TOOLS if not shutil.which(tool)])


PREREQS = PrereqRegistry().add_standard(renode_category="emulation")
if IS_LINUX:
    PREREQS.add(PrereqSpec("linux_headers", _check_linux_headers, _install_linux_headers))
    PREREQS.add(PrereqSpec("linux_sound", _check_linux_sound, _install_linux_sound))
if IS_MACOS:
    PREREQS.add(PrereqSpec("swift", _check_swift, _install_swift))
if IS_WINDOWS:
    PREREQS.add(PrereqSpec("dotnet", _check_dotnet, _install_dotnet))


def check_all_prereqs() -> list[PrereqStatus]:
    return PREREQS.check_all(CONFIG)


# ==============================================================================
# Live Workspace State & Preset Metadata
# ==============================================================================


@dataclass
class WorkspaceState:
    host_preset: str
    fw_preset: str
    prereqs: dict[str, PrereqStatus]
    server_bin: Optional[Path]
    test_client_bin: Optional[Path]
    unit_tests_bin: Optional[Path]
    front_panel_bin: Optional[Path]
    client_elf: Optional[Path]
    ctest_ready: bool
    docs_html: Optional[Path]

    def _found(self, key: str) -> bool:
        status = self.prereqs.get(key)
        return bool(status and status.found)

    @property
    def has_cmake(self) -> bool:      return self._found("cmake")
    @property
    def has_cxx(self) -> bool:        return self._found("cxx")
    @property
    def has_ninja(self) -> bool:      return self._found("ninja")
    @property
    def has_arm(self) -> bool:        return self._found("arm_gcc")
    @property
    def has_riscv(self) -> bool:      return self._found("riscv_gcc")
    @property
    def has_picotool(self) -> bool:   return self._found("picotool")
    @property
    def has_esp_idf(self) -> bool:    return self._found("esp_idf")
    @property
    def has_renode(self) -> bool:     return self._found("renode")
    @property
    def has_docs_tools(self) -> bool: return self._found("docs")
    @property
    def has_flash_tool(self) -> bool: return self._found("flash")
    @property
    def has_llvm_tools(self) -> bool: return self._found("llvm")
    @property
    def has_web_tools(self) -> bool:  return self._found("web")
    @property
    def has_swift(self) -> bool:      return self._found("swift")
    @property
    def has_dotnet(self) -> bool:     return self._found("dotnet")
    @property
    def web_wasm_built(self) -> bool: return WEB_WASM.is_file()


def inspect_workspace(host_preset: str, fw_preset: str, statuses: list[PrereqStatus]) -> WorkspaceState:
    pmap = {s.key: s for s in statuses}
    docs_idx = CONFIG.docs_index_html
    unit_bin = find_built_binary(host_preset, "tests", "vmxdeck_unit_tests")
    ctest_file = REPO_ROOT / "build" / host_preset / "CTestTestfile.cmake"
    return WorkspaceState(
        host_preset=host_preset,
        fw_preset=fw_preset,
        prereqs=pmap,
        server_bin=find_built_binary(host_preset, "src/server", "server"),
        test_client_bin=find_built_binary(host_preset, "src/server_test_client", "server_test_client"),
        unit_tests_bin=unit_bin,
        front_panel_bin=find_built_binary(host_preset, "src/client_front_panel_sim", "client_front_panel_sim"),
        client_elf=find_built_binary(fw_dir_of(fw_preset), "src/client", "client.elf"),
        ctest_ready=bool(unit_bin and ctest_file.is_file()),
        docs_html=docs_idx if docs_idx.is_file() else None,
    )


def _preset_specs(host_preset: str, fw_preset: str, statuses: list[PrereqStatus]) -> list[PresetSpec]:
    ws = inspect_workspace(host_preset, fw_preset, statuses)
    specs = [
        PresetSpec(
            "host-debug",
            "Host Debug (server, server_test_client, vmxdeck_unit_tests, SDL2 GUI)",
            lambda: bool(find_built_binary("host-debug", "src/server", "server")),
            lambda: ws.has_cmake and ws.has_cxx,
        ),
        PresetSpec(
            "firmware-debug",
            "WeAct Black Pill STM32F411CE Debug ELF (FreeRTOS + vmxdeck_client_core -> client.elf)",
            lambda: bool(find_built_binary("firmware-debug", "src/client", "client.elf")),
            lambda: ws.has_cmake,
        ),
        PresetSpec(
            "host-release",
            "Host Release (-O3 optimized server, test client, unit tests)",
            lambda: bool(find_built_binary("host-release", "src/server", "server")),
            lambda: ws.has_cmake and ws.has_cxx,
        ),
        PresetSpec(
            "firmware-release",
            "WeAct Black Pill STM32F411CE Release ELF (-Os size-optimized client.elf)",
            lambda: bool(find_built_binary("firmware-release", "src/client", "client.elf")),
            lambda: ws.has_cmake,
        ),
        PresetSpec(
            "firmware-g474-debug",
            "WeAct STM32G474CE Debug ELF (FreeRTOS + vmxdeck_client_core -> client.elf)",
            lambda: bool(find_built_binary("firmware-g474-debug", "src/client", "client.elf")),
            lambda: ws.has_cmake,
        ),
        PresetSpec(
            "firmware-g474-release",
            "WeAct STM32G474CE Release ELF (-Os size-optimized client.elf)",
            lambda: bool(find_built_binary("firmware-g474-release", "src/client", "client.elf")),
            lambda: ws.has_cmake,
        ),
        PresetSpec(
            "firmware-pico2-arm-debug",
            "Pico 2 RP2350 ARM Debug ELF (FreeRTOS + vmxdeck_client_core -> client.elf)",
            lambda: bool(find_built_binary("firmware-pico2-arm-debug", "src/client", "client.elf")),
            lambda: ws.has_cmake,
        ),
        PresetSpec(
            "firmware-pico2-arm-release",
            "Pico 2 RP2350 ARM Release ELF (-Os size-optimized client.elf)",
            lambda: bool(find_built_binary("firmware-pico2-arm-release", "src/client", "client.elf")),
            lambda: ws.has_cmake,
        ),
        PresetSpec(
            "firmware-pico2-riscv-debug",
            "Pico 2 RP2350 RISC-V Debug ELF (FreeRTOS + vmxdeck_client_core -> client.elf)",
            lambda: bool(find_built_binary("firmware-pico2-riscv-debug", "src/client", "client.elf")),
            lambda: ws.has_cmake,
        ),
        PresetSpec(
            "firmware-pico2-riscv-release",
            "Pico 2 RP2350 RISC-V Release ELF (-Os size-optimized client.elf)",
            lambda: bool(find_built_binary("firmware-pico2-riscv-release", "src/client", "client.elf")),
            lambda: ws.has_cmake,
        ),
        PresetSpec(
            "firmware-esp32p4-debug",
            "ESP32-P4-Pico Debug app (ESP-IDF + vmxdeck_client_core -> client.elf / client.bin)",
            lambda: bool(find_built_binary("firmware-esp32p4-debug", "src/client", "client.elf")),
            lambda: ws.has_cmake and ws.has_esp_idf and ws.has_ninja,
        ),
        PresetSpec(
            "firmware-esp32p4-release",
            "ESP32-P4-Pico Release app (-Os client.elf / client.bin)",
            lambda: bool(find_built_binary("firmware-esp32p4-release", "src/client", "client.elf")),
            lambda: ws.has_cmake and ws.has_esp_idf and ws.has_ninja,
        ),
        PresetSpec(
            "firmware-esp32s3-debug",
            "ESP32-S3 Feather Debug app (ESP-IDF + vmxdeck_client_core -> client.elf / client.bin)",
            lambda: bool(find_built_binary("firmware-esp32s3-debug", "src/client", "client.elf")),
            lambda: ws.has_cmake and ws.has_esp_idf and ws.has_ninja,
        ),
        PresetSpec(
            "firmware-esp32s3-release",
            "ESP32-S3 Feather Release app (-Os client.elf / client.bin)",
            lambda: bool(find_built_binary("firmware-esp32s3-release", "src/client", "client.elf")),
            lambda: ws.has_cmake and ws.has_esp_idf and ws.has_ninja,
        ),
    ]
    if not IS_WINDOWS:
        specs += [
            PresetSpec(
                "host-asan",
                "Host ASan + UBSan (memory & undefined-behavior sanitizer build)",
                lambda: bool(find_built_binary("host-asan", "tests", "vmxdeck_unit_tests")),
                lambda: ws.has_cmake and ws.has_cxx,
            ),
            PresetSpec(
                "host-tsan",
                "Host TSan (thread/data-race sanitizer build)",
                lambda: bool(find_built_binary("host-tsan", "tests", "vmxdeck_unit_tests")),
                lambda: ws.has_cmake and ws.has_cxx,
            ),
        ]
    specs.append(
        PresetSpec(
            "web",
            "Web client .wasm + wasm unit tests (Emscripten; host presets also build the .wasm they embed)",
            lambda: ws.web_wasm_built,
            lambda: ws.has_cmake and ws.has_web_tools,
        )
    )
    if IS_MACOS:
        specs.append(
            PresetSpec(
                "macos-app",
                "macOS menu bar app (app SDK, SwiftPM, signed VMX Deck.app)",
                lambda: MACOS_APP_BUNDLE.is_dir(),
                lambda: ws.has_cmake and ws.has_cxx and ws.has_swift,
            )
        )
    if IS_WINDOWS:
        specs.append(
            PresetSpec(
                "windows-app",
                "Windows tray app (VmxDeckBridge.dll, dotnet publish of VMX Deck)",
                lambda: WINDOWS_APP_EXE.is_file(),
                lambda: ws.has_cmake and ws.has_cxx and ws.has_dotnet,
            )
        )
    return specs


# ==============================================================================
# VMX Deck Recipes
# ==============================================================================


def fw_dir_of(fw_preset: str) -> str:
    """Where under build/ a firmware preset's outputs are: on Windows its Visual Studio build
    copies out only client.elf and client.bin, and the rest stays in its inner Ninja build."""
    inner = f"{fw_preset}/ninja"
    return inner if (REPO_ROOT / "build" / inner / "CMakeCache.txt").is_file() else fw_preset


def deck_firmware_args(host_preset: str, fw_preset: str, board: str = "") -> Optional[list[str]]:
    client_bin = find_built_binary(fw_dir_of(fw_preset), "src/client", "client.bin")
    bootloader = find_built_binary(fw_dir_of(fw_preset), "src/bootloader/firmware/bootloader", "vmxdeck_bootloader.elf")
    fwtool = find_built_binary(host_preset, "_embr/src/boot/tool", "embr_boot_tool")
    if not client_bin or not bootloader or not fwtool:
        print(
            c_red(
                f"  The emulated deck needs client.bin and the bootloader from `{fw_preset}`, "
                f"and embr_boot_tool from `{host_preset}`."
            )
        )
        return None
    target_board = board or board_for_firmware_preset(fw_preset).name
    return [
        "--client-bin", str(client_bin),
        "--bootloader-elf", str(bootloader),
        "--fwtool", str(fwtool),
        "--board", target_board,
    ]


def recipe_renode_gui(
    host_preset: str,
    fw_preset: str,
    mode: str,
    server_port: str = "9000",
    board: str = "",
) -> int:
    target_board = board or board_for_firmware_preset(fw_preset).name
    deck = deck_firmware_args(host_preset, fw_preset, board=target_board)
    panel = find_built_binary(host_preset, "src/client_front_panel_sim", "client_front_panel_sim")
    if not deck or not panel:
        if not panel:
            print(c_red("  Missing client_front_panel_sim."))
        return 1

    cmd = [sys.executable, str(REPO_ROOT / "sim/run_emulator.py"), *deck, "--panel", str(panel)]
    if mode == "attach":
        cmd += ["--no-server", "--server-port", server_port]
    else:
        srv = find_built_binary(host_preset, "src/server", "server")
        if not srv:
            print(c_red("  Missing server binary."))
            return 1
        cmd += ["--server", str(srv)]
        if mode == "mock":
            cmd.append("--mock-mixer")

    print(c_cyan("\n  Controls inside Virtual Front-Panel Window:"))
    print("    K1 (Nav/Mute)  : W/S or Up/Down or Hover+Wheel/Drag  |  M / Space / Click = Mute")
    print("    K2 (Vol/Mode)  : A/D or Left/Right or Hover+Wheel    |  Tab / Enter / Click = Mode")
    print("    Sleep / Wake   : Hold K2 (>=700ms) or Right-Click K2 or press L")
    print("    Host sleep     : Click HOST between the knobs or press H (USB suspend / resume)")
    print("    Screenshot     : F12 (saves 320x240 RGB565 BMP)      |  Q / Esc = Quit\n")
    return run_cmd_live(cmd, env=build_child_env())


def board_for_firmware_preset(fw_preset: str) -> BoardPresetSpec:
    for board in BOARDS:
        if fw_preset in (board.firmware_debug_preset, board.firmware_release_preset):
            return board
    return BOARDS[0]


def recipe_renode_e2e(
    host_preset: str,
    fw_preset: str,
    capture_dir: str = "",
    board: str = "",
) -> int:
    target_board = board or board_for_firmware_preset(fw_preset).name
    deck = deck_firmware_args(host_preset, fw_preset, board=target_board)
    srv = find_built_binary(host_preset, "src/server", "server")
    if not deck or not srv:
        if not srv:
            print(c_red("  Missing the server binary."))
        return 1
    cmd = [
        sys.executable,
        str(REPO_ROOT / "sim/renode/run_e2e.py"),
        *deck,
        "--server",
        str(srv),
    ]
    if capture_dir:
        cmd += ["--capture-dir", capture_dir]
    return run_cmd_live(cmd, env=build_child_env())


def recipe_bootloader_e2e(host_preset: str, fw_preset: str, board: str = "", stack: bool = False) -> int:
    """The bootloader's scenarios, or with @p stack how much of its stack it uses."""
    target_board = board or board_for_firmware_preset(fw_preset).name
    client_bin = find_built_binary(fw_dir_of(fw_preset), "src/client", "client.bin")
    fwtool = find_built_binary(host_preset, "_embr/src/boot/tool", "embr_boot_tool")
    srv = find_built_binary(host_preset, "src/server", "server")
    fw_dir = REPO_ROOT / "build" / fw_dir_of(fw_preset) / "src" / "bootloader" / "firmware"
    if not client_bin or not fwtool or not srv or not fw_dir.is_dir():
        print(
            c_red(
                f"  The bootloader E2E needs `{fw_preset}` (bootloader + client.bin) "
                f"and `{host_preset}` (server + embr_boot_tool)."
            )
        )
        return 1
    cmd = [
        sys.executable,
        str(REPO_ROOT / "sim/renode/run_bootloader_e2e.py"),
        "--board",
        target_board,
        "--firmware-dir",
        str(fw_dir),
        "--client-bin",
        str(client_bin),
        "--fwtool",
        str(fwtool),
        "--server",
        str(srv),
        *(["--stack"] if stack else []),
    ]
    return run_cmd_live(cmd, env=build_child_env())


def recipe_bootloader_install(host_preset: str, fw_preset: str, board: str = "") -> int:
    """The one-time install, rehearsed in Renode (sim/renode/run_install_rehearsal.py)."""
    client_bin = find_built_binary(fw_dir_of(fw_preset), "src/client", "client.bin")
    fwtool = find_built_binary(host_preset, "_embr/src/boot/tool", "embr_boot_tool")
    if not client_bin or not fwtool:
        print(c_red(f"  The install rehearsal needs `{fw_preset}` (bootloader + client.bin) and `{host_preset}` (embr_boot_tool)."))
        return 1
    cmd = [
        sys.executable,
        str(REPO_ROOT / "sim/renode/run_install_rehearsal.py"),
        "--board",
        board or board_for_firmware_preset(fw_preset).name,
        "--firmware-dir",
        str(REPO_ROOT / "build" / fw_dir_of(fw_preset) / "src" / "bootloader" / "firmware"),
        "--client-bin",
        str(client_bin),
        "--fwtool",
        str(fwtool),
    ]
    return run_cmd_live(cmd, env=build_child_env())


def recipe_old_bootloader(host_preset: str, fw_preset: str) -> int:
    """Today's firmware on a deck with v0.5.0's bootloader, in Renode (sim/renode/run_old_bootloader.py)."""
    client_bin = find_built_binary(fw_dir_of(fw_preset), "src/client", "client.bin")
    fwtool = find_built_binary(host_preset, "_embr/src/boot/tool", "embr_boot_tool")
    if not client_bin or not fwtool:
        print(c_red(f"  The old-bootloader test needs `{fw_preset}` (client.bin) and `{host_preset}` (embr_boot_tool)."))
        return 1
    cmd = [
        sys.executable,
        str(REPO_ROOT / "sim/renode/run_old_bootloader.py"),
        "--firmware-dir",
        str(REPO_ROOT / "build" / fw_dir_of(fw_preset) / "src" / "bootloader" / "firmware"),
        "--client-bin",
        str(client_bin),
        "--fwtool",
        str(fwtool),
    ]
    return run_cmd_live(cmd, env=build_child_env())


def bootloader_checks(host_preset: str, fw_release: str, board: str) -> list[tuple[str, Callable[[], int]]]:
    """The gate's steps for @p board's bootloader."""
    steps: list[tuple[str, Callable[[], int]]] = [
        ("Renode bootloader e2e", lambda: recipe_bootloader_e2e(host_preset, fw_release, board=board)),
    ]
    if not board.startswith("esp32"):
        steps.append(("The bootloader's stack", lambda: recipe_bootloader_e2e(host_preset, fw_release, board=board, stack=True)))
    if board == "stm32f411ce_blackpill":
        steps.append(("Today's firmware with the first bootloader", lambda: recipe_old_bootloader(host_preset, fw_release)))
    if board.startswith("stm32"):
        if shutil.which("openocd", path=build_child_env().get("PATH")):
            steps.append(("The one-time install", lambda: recipe_bootloader_install(host_preset, fw_release, board=board)))
        else:
            print(c_yellow("  OpenOCD not found: skipping the install's rehearsal (CI runs it)."))
    return steps


def recipe_paired_tcp(host_preset: str, mock_mixer: bool, headless: bool = False) -> int:
    srv = find_built_binary(host_preset, "src/server", "server")
    cli = find_built_binary(host_preset, "src/server_test_client", "server_test_client")
    if not srv or not cli:
        print(c_red("  Missing server or server_test_client binary."))
        return 1

    port = find_free_tcp_port()
    srv_log_path = Path(tempfile.gettempdir()) / f"vmxdeck_server_{port}.log"
    srv_cmd = [str(srv), "--tcp", str(port), "--bind", "127.0.0.1"]
    if mock_mixer:
        srv_cmd.append("--mock-mixer")

    mixer_lbl = "Synthetic --mock-mixer" if mock_mixer else "Live OS Audio Mixer"
    print(f"\n  Starting paired {c_bold('server')} ({mixer_lbl}) on 127.0.0.1:{port}")
    print(f"  Server log file: {c_dim(str(srv_log_path))}")

    with open(srv_log_path, "w", encoding="utf-8") as log_f:
        srv_proc = subprocess.Popen(srv_cmd, cwd=REPO_ROOT, stdout=log_f, stderr=subprocess.STDOUT)
        try:
            if not wait_tcp("127.0.0.1", port, 8.0):
                print(c_red("  ERROR: server failed to listen! Log output:"))
                log_f.flush()
                print(srv_log_path.read_text(encoding="utf-8", errors="replace"))
                return 1

            cli_cmd = [str(cli), "--tcp", f"127.0.0.1:{port}"]
            if headless:
                cli_cmd.append("--headless")
                print(c_cyan("  Headless commands: list | stats | snapshot | ping | set-dev-vol <h> <0..1> | set-dev-mute <h> <0|1> | quit"))
            else:
                print(c_cyan("  Launching interactive FTXUI server_test_client (press 'q' or Esc to exit)..."))
            return subprocess.run(cli_cmd, cwd=REPO_ROOT).returncode
        finally:
            if srv_proc.poll() is None:
                srv_proc.terminate()
                try:
                    srv_proc.wait(timeout=3.0)
                except subprocess.TimeoutExpired:
                    srv_proc.kill()
            print(c_dim(f"  Paired server stopped. Full log saved at {srv_log_path}"))


def recipe_paired_serial_pty(host_preset: str, mock_mixer: bool, headless: bool = False, baud: int = 115200) -> int:
    if IS_WINDOWS:
        print(c_yellow("  POSIX PTY serial pairing is supported on macOS/Linux. On Windows, use com0com with Standalone mode."))
        return 1
    srv = find_built_binary(host_preset, "src/server", "server")
    cli = find_built_binary(host_preset, "src/server_test_client", "server_test_client")
    if not srv or not cli:
        print(c_red("  Missing server or server_test_client binary."))
        return 1

    bridge = PosixPtyBridge()
    bridge.start()
    srv_log_path = Path(tempfile.gettempdir()) / f"vmxdeck_server_pty_{os.getpid()}.log"
    srv_cmd = [str(srv), "--serial", bridge.path_a, "--baud", str(baud)]
    if mock_mixer:
        srv_cmd.append("--mock-mixer")

    print(f"\n  Created pure-Python POSIX PTY bridge: {c_bold(bridge.path_a)} <-> {c_bold(bridge.path_b)} @ {baud} baud")
    print(f"  Server log file: {c_dim(str(srv_log_path))}")

    with open(srv_log_path, "w", encoding="utf-8") as log_f:
        srv_proc = subprocess.Popen(srv_cmd, cwd=REPO_ROOT, stdout=log_f, stderr=subprocess.STDOUT)
        try:
            time.sleep(0.35)
            cli_cmd = [str(cli), "--serial", bridge.path_b, "--baud", str(baud)]
            if headless:
                cli_cmd.append("--headless")
                print(c_cyan("  Headless commands: list | stats | snapshot | ping | quit"))
            else:
                print(c_cyan("  Launching interactive FTXUI server_test_client over virtual serial link..."))
            return subprocess.run(cli_cmd, cwd=REPO_ROOT).returncode
        finally:
            if srv_proc.poll() is None:
                srv_proc.terminate()
                try:
                    srv_proc.wait(timeout=3.0)
                except subprocess.TimeoutExpired:
                    srv_proc.kill()
            bridge.close()
            print(c_dim(f"  PTY bridge & server closed. Full log saved at {srv_log_path}"))


def recipe_web_test() -> int:
    if not configure_and_build_preset("web"):
        return 1
    return run_ctest(CONFIG, "web")


def local_ipv4_addresses() -> list[str]:
    addrs: set[str] = set()
    try:
        for info in socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET):
            addrs.add(str(info[4][0]))
    except OSError:
        pass
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
            sock.connect(("192.0.2.1", 9))
            addrs.add(sock.getsockname()[0])
    except OSError:
        pass
    return sorted(a for a in addrs if not a.startswith("127."))


def recipe_web_mixer(host_preset: str, mock_mixer: bool = True, port: str = "8080", bind: str = "0.0.0.0") -> int:
    if not find_emscripten():
        print(c_yellow("  Emscripten not found: the page will say how to add the .wasm (Prerequisites [p])."))
    if not configure_and_build_preset(host_preset):
        return 1
    srv = find_built_binary(host_preset, "src/server", "server")
    if not srv:
        print(c_red(f"  server not found in build/{host_preset}."))
        return 1
    cmd = [str(srv), "--web", port, "--web-bind", bind]
    if mock_mixer:
        cmd.append("--mock-mixer")
    print(c_cyan(f"\n  Web mixer on port {port} ({'this host only' if bind.startswith('127.') else 'the local network'}):"))
    print(f"    http://127.0.0.1:{port}/")
    if not bind.startswith("127."):
        for addr in local_ipv4_addresses():
            print(f"    http://{addr}:{port}/")
    print(c_dim("  Ctrl-C to stop."))
    try:
        return run_cmd_live(cmd)
    except KeyboardInterrupt:
        return 0


def recipe_linux_server(uninstall: bool = False) -> int:
    """Installs this tree's server as the desktop's, or removes it (`server --install`)."""
    if not IS_LINUX:
        print(c_red("  `server --install` is for Linux; macOS and Windows have their apps."))
        return 1
    preset = "host-release"
    if not uninstall and not configure_and_build_preset(preset):
        return 1
    server = find_built_binary(preset, "src/server", "server") or Path.home() / ".local/bin/vmxdeck-server"
    if not server.exists():
        print(c_yellow("  No server is installed."))
        return 0
    return run_cmd_live([str(server), "--uninstall" if uninstall else "--install"])


def recipe_linux_mixer_test(host_preset: str) -> int:
    """The server against real, private sound servers with virtual devices."""
    if not IS_LINUX:
        print(c_red("  The Linux mixer test runs only on Linux."))
        return 1
    if not configure_and_build_preset(host_preset):
        return 1
    return run_cmd_live(["ctest", "--preset", host_preset, "-R", "Integration.LinuxMixer", "--output-on-failure"])


def recipe_macos_app(open_app: bool = False) -> int:
    if sys.platform != "darwin":
        print(c_red("  The macOS app builds only on macOS."))
        return 1
    staged_dir: Optional[tempfile.TemporaryDirectory[str]] = None
    prev_fw_dir = os.environ.get("VMXDECK_FIRMWARE_DIR")
    try:
        if not prev_fw_dir and not os.environ.get("VMXDECK_FIRMWARE_PACKAGE"):
            found_pkgs: list[tuple[str, Path]] = []
            for b in deck_boards.BOARDS:
                pkg = find_built_binary(fw_dir_of(b.release_preset), "src/client", "client.embr")
                if pkg:
                    found_pkgs.append((b.release_tag, pkg))
            if found_pkgs:
                staged_dir = tempfile.TemporaryDirectory(prefix="vmxdeck-fw-bundle-")
                # As a release's assets are called.
                version = re.search(r"project\([^)]*VERSION\s+([0-9.]+)", (REPO_ROOT / "CMakeLists.txt").read_text())
                stem = f"vmxdeck-firmware-{version.group(1) if version else '0.0.0'}"
                for tag, pkg in found_pkgs:
                    shutil.copy2(pkg, Path(staged_dir.name) / f"{stem}-{tag}.embr")
                os.environ["VMXDECK_FIRMWARE_DIR"] = staged_dir.name
                tags = ", ".join(tag for tag, _ in found_pkgs)
                print(c_cyan(f"  Bundling deck firmware packages ({len(found_pkgs)}): {tags}"))
        if not configure_and_build_preset("macos-app"):
            return 1
        if open_app:
            return run_cmd_live(["open", str(MACOS_APP_BUNDLE)])
        return 0
    finally:
        if staged_dir is not None:
            if prev_fw_dir is None:
                os.environ.pop("VMXDECK_FIRMWARE_DIR", None)
            else:
                os.environ["VMXDECK_FIRMWARE_DIR"] = prev_fw_dir
            staged_dir.cleanup()


def windows_app_check() -> bool:
    if not IS_WINDOWS:
        print(c_red("  The Windows app builds only on Windows (CI builds it: ci-windows-app.yml)."))
        return False
    dotnet_p = shutil.which("dotnet", path=build_child_env().get("PATH"))
    if not dotnet_p:
        print(c_red("  `dotnet` not found: install the .NET 10 SDK (Prerequisites [p])."))
        return False
    problem = windows_app_toolchain_problem(dotnet_p)
    if problem:
        print(c_red(f"  The Windows app cannot build here: {problem} (Prerequisites [p] installs it)."))
        return False
    return True


def recipe_windows_app(open_app: bool = False, mock_mixer: bool = False) -> int:
    if not windows_app_check():
        return 1
    if not open_app or not WINDOWS_APP_EXE.is_file():
        if not configure_and_build_preset("windows-app"):
            return 1
        print(c_green(f"  Built {WINDOWS_APP_EXE}"))
    if open_app:
        args = [str(WINDOWS_APP_EXE)] + (["--mock"] if mock_mixer else [])
        subprocess.Popen(args, cwd=WINDOWS_APP_DIR)
        print(c_green("  VMX Deck started: look for its icon in the notification area."))
    return 0


def recipe_windows_test() -> int:
    if not windows_app_check():
        return 1
    if not configure_and_build_preset("windows-app"):
        return 1
    return run_ctest(CONFIG, "windows-app")


def recipe_macos_test() -> int:
    if sys.platform != "darwin":
        print(c_red("  The macOS app builds only on macOS."))
        return 1
    if not configure_and_build_preset("macos-app"):
        return 1
    return run_ctest(CONFIG, "macos-app")


def _pack_client(host_preset: str, fw_preset: str, out: Path, board: str = "") -> Optional[Path]:
    slot_bin = find_built_binary(fw_dir_of(fw_preset), "src/client", "client.bin")
    fwtool = find_built_binary(host_preset, "_embr/src/boot/tool", "embr_boot_tool")
    if not slot_bin or not fwtool:
        print(c_red(f"  Needs client.bin from `{fw_preset}` and embr_boot_tool from `{host_preset}`: build both first."))
        return None
    target_board = board or board_for_firmware_preset(fw_preset).name
    fmap = full_image.flash_map(target_board)
    board_id = f"0x{fmap['VMXDECK_FLASH_BOARD_ID']:08X}"
    load_addr = f"0x{fmap['VMXDECK_FLASH_SLOT_ADDRESS'] + full_image.SLOT_BODY_OFFSET:08X}"
    version = re.search(r"project\([^)]*VERSION\s+([0-9.]+)", (REPO_ROOT / "CMakeLists.txt").read_text())
    rc = subprocess.run(
        [
            str(fwtool),
            "pack",
            "--in", str(slot_bin),
            "--out", str(out),
            "--version", version.group(1) if version else "0.0.0",
            "--key", str(REPO_ROOT / "tests/bootloader/keys/test_signing_seed.hex"),
            "--key-id", "0",
            "--board-id", board_id,
            "--load-address", load_addr,
        ],
        stdout=subprocess.DEVNULL,
    ).returncode
    return out if rc == 0 else None


def recipe_flash_bootloader(
    host_preset: str,
    fw_preset: str,
    probe: str = "cmsis-dap",
    speed_khz: str = "1000",
    dry_run: bool = False,
    board: str = "",
) -> int:
    env = build_child_env()
    target_board = board or board_for_firmware_preset(fw_preset).name
    spec = deck_boards.board(target_board)
    if spec.esp_chip:
        return _flash_esp(host_preset, fw_preset, target_board, dry_run=dry_run)
    is_rp2350 = spec.full_image_suffix == ".uf2"
    openocd = find_flash_tools(env.get("PATH")).get("openocd")
    if not is_rp2350:
        if not openocd and IS_WINDOWS and not dry_run:
            print(c_yellow("  `openocd` not found; installing portable xPack OpenOCD for Windows..."))
            if install_openocd_portable_windows():
                env = build_child_env()
                openocd = find_flash_tools(env.get("PATH")).get("openocd")
        if not openocd and not dry_run:
            print(
                c_red(
                    "  `openocd` not found. Install via Prerequisites [p] "
                    "(macOS: `brew install open-ocd`, Linux: `sudo apt install openocd`)."
                )
            )
            return 1
    bootloader = find_built_binary(fw_dir_of(fw_preset), "src/bootloader/firmware/bootloader", "vmxdeck_bootloader.bin")
    if not bootloader:
        print(c_red(f"  vmxdeck_bootloader.bin not found for preset `{fw_preset}`. Build `{fw_preset}` first."))
        return 1
    with tempfile.TemporaryDirectory(prefix="vmxdeck-full-") as work:
        package = _pack_client(host_preset, fw_preset, Path(work) / "client.embr", board=target_board)
        if not package:
            return 1
        full_img = Path(work) / f"vmx-deck-full{spec.full_image_suffix}"
        full_cmd = [
            sys.executable, "-B", str(REPO_ROOT / "tools/firmware/full_image.py"),
            "--bootloader", str(bootloader), "--package", str(package),
            "--out", str(full_img), "--board", target_board,
        ]
        if is_rp2350:
            full_cmd.append("--uf2")
        rc = run_cmd_live(full_cmd)
        if rc != 0:
            return rc
        mcu = spec.openocd_mcu
        if is_rp2350:
            print(c_cyan(f"\n  Bootloader + client for {target_board} (BOOTSEL UF2 / {probe} SWD):"))
        else:
            print(c_cyan(f"\n  Bootloader + client over SWD ({probe} probe):"))
            print("    SWDIO(PA13), SWCLK(PA14), GND; the deck powered over USB-C.")
        cmd = [
            sys.executable, "-B", str(REPO_ROOT / "tools/firmware/install_bootloader.py"),
            "--image", str(full_img), "--mcu", mcu, "--probe", probe, "--speed", str(speed_khz),
        ]
        if openocd:
            cmd += ["--openocd", str(openocd)]
        if dry_run:
            cmd.append("--dry-run")
        return run_cmd_live(cmd, env=env)


def _esptool_cmd() -> Optional[list[str]]:
    """esptool: on PATH, else ESP-IDF's copy run by ESP-IDF's Python."""
    on_path = shutil.which("esptool.py") or shutil.which("esptool")
    if on_path:
        return [on_path]
    idf_path, tools_path = find_espidf()
    if not idf_path:
        return None
    script = idf_path / "components/esptool_py/esptool/esptool.py"
    pythons = sorted((tools_path or Path()).glob("python_env/idf*_env/bin/python")) if tools_path else []
    if not script.is_file() or not pythons:
        return None
    return [str(pythons[-1]), str(script)]


def _flash_esp(host_preset: str, fw_preset: str, board: str, dry_run: bool = False) -> int:
    """The whole flash of an ESP32 deck over USB/UART download mode: ESP-IDF's
    2nd-stage bootloader (Embr Boot's decision), the partition table, the info
    block, update mode and the client installed in the slot."""
    merged = find_built_binary(fw_dir_of(fw_preset), "src/bootloader/firmware/bootloader", "vmxdeck_bootloader-full.bin")
    if not merged:
        print(c_red(f"  vmxdeck_bootloader-full.bin not found for preset `{fw_preset}`. Build `{fw_preset}` first."))
        return 1
    esptool = _esptool_cmd()
    if not esptool and not dry_run:
        print(c_red("  esptool not found: install ESP-IDF (Prerequisites [p]) or `pip install esptool`."))
        return 1
    with tempfile.TemporaryDirectory(prefix="vmxdeck-full-") as work:
        package = _pack_client(host_preset, fw_preset, Path(work) / "client.embr", board=board)
        if not package:
            return 1
        full_img = Path(work) / "vmx-deck-full.bin"
        rc = run_cmd_live([
            sys.executable, "-B", str(REPO_ROOT / "tools/firmware/full_image.py"),
            "--bootloader", str(merged), "--package", str(package),
            "--out", str(full_img), "--board", board,
        ])
        if rc != 0:
            return rc
        print(c_cyan(f"\n  Bootloader + client for {board} with esptool (hold BOOT, tap RESET for download mode):"))
        cmd = [*(esptool or ["esptool.py"]), "--chip", deck_boards.board(board).esp_chip,
               "write_flash", "0x0", str(full_img)]
        if dry_run:
            print("    " + " ".join(cmd))
            return 0
        return run_cmd_live(cmd, env=build_child_env())


def recipe_update_usb(host_preset: str, fw_preset: str, board: str = "") -> int:
    srv = find_built_binary(host_preset, "src/server", "server")
    if not srv:
        print(c_red(f"  server not found for preset `{host_preset}`. Build `{host_preset}` first."))
        return 1
    target_board = board or board_for_firmware_preset(fw_preset).name
    with tempfile.TemporaryDirectory(prefix="vmxdeck-usb-") as work:
        package = _pack_client(host_preset, fw_preset, Path(work) / "client.embr", board=target_board)
        if not package:
            return 1
        print(c_cyan("\n  Updating the deck over USB (quit the VMX Deck app first: it holds the port)."))
        return run_cmd_live([str(srv), "--update-firmware", str(package)], env=build_child_env())


def find_debug_uart_port(host_preset: str) -> Optional[str]:
    srv = find_built_binary(host_preset, "src/server", "server")
    if srv:
        try:
            out = subprocess.check_output([str(srv), "--list-ports"], text=True, timeout=5)
            for line in out.splitlines():
                low = line.lower()
                if any(tok in low for tok in ("stlink", "st-link", "cmsis-dap", "0483:37")):
                    return line.split()[0]
        except Exception:
            pass
    ports = list_serial_ports()
    return ports[0] if ports else None


def recipe_debug_uart(host_preset: str, port: str = "", baud: int = 115200) -> int:
    target = port or find_debug_uart_port(host_preset) or ""
    if not target:
        print(c_red("  No debug UART serial port detected."))
        print(
            c_dim(
                "  Connect a 3.3 V USB-TTL / SWD debug probe to the board's debug UART "
                "(STM32 USART1 PA9/PA10, Pico 2 UART0 GP0/GP1, ESP32-S3 TX/RX, or ESP32-P4 top USB-C)."
            )
        )
        return 1

    print(c_cyan(f"\n  Deck Firmware Debug Console (UART @ {baud} 8N1)"))
    print(f"    Port   : {c_bold(target)}")
    print("    Policy : Dedicated debug console (production VMX Deck protocol runs over the board's USB deck link)")
    print("    Exit   : Press Ctrl-C to disconnect\n")

    if IS_WINDOWS:
        ps = (
            f"$p = New-Object System.IO.Ports.SerialPort '{target}',{baud},'None',8,'One';"
            "$p.ReadTimeout = 200; $p.Open();"
            "try { while ($true) { try { [Console]::Write($p.ReadExisting()) } catch {} Start-Sleep -Milliseconds 20 } }"
            "finally { $p.Close() }"
        )
        try:
            return subprocess.run(["powershell", "-NoProfile", "-Command", ps]).returncode
        except KeyboardInterrupt:
            print()
            return 0

    import select
    import termios

    baud_const = getattr(termios, f"B{baud}", termios.B115200)
    try:
        fd = os.open(target, os.O_RDONLY | os.O_NOCTTY | os.O_NONBLOCK)
    except OSError as exc:
        print(c_red(f"  Failed to open {target}: {exc}"))
        return 1

    try:
        attrs = termios.tcgetattr(fd)
        attrs[0] = 0
        attrs[1] = 0
        attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
        attrs[3] = 0
        attrs[4] = baud_const
        attrs[5] = baud_const
        termios.tcsetattr(fd, termios.TCSANOW, attrs)
        while True:
            r, _, _ = select.select([fd], [], [], 0.2)
            if r:
                data = os.read(fd, 1024)
                if not data:
                    break
                sys.stdout.write(data.decode("utf-8", errors="replace"))
                sys.stdout.flush()
    except KeyboardInterrupt:
        print()
        return 0
    finally:
        os.close(fd)
    return 0


def recipe_doxygen(open_browser: bool = False) -> int:
    return run_docs(
        CONFIG,
        pre_steps=DOCS_PRE_STEPS,
        post_steps=DOCS_POST_STEPS,
        clean=True,
        require_dot=True,
        open_browser=open_browser,
    )


def recipe_gate(host_preset: str, fw_preset: str, sanitizers: bool = False, board: str = "") -> int:
    env = build_child_env()
    spec = CONFIG.find_board(board) if board else board_for_firmware_preset(fw_preset)
    assert spec is not None
    fw_debug = spec.firmware_debug_preset
    fw_release = spec.firmware_release_preset

    def check_elfs() -> int:
        presets = [fw_debug, fw_release]
        if shutil.which("ninja", path=env.get("PATH")):
            presets.append(f"{fw_debug}-ninja")
        for preset in presets:
            if not find_built_binary(preset, "src/client", "client.elf"):
                print(c_red(f"  client.elf missing from build/{preset}."))
                return 1
        return 0

    def web_test() -> int:
        if not find_emscripten():
            print(c_yellow("  Emscripten not found: skipping the wasm tests (CI's `web` job runs them)."))
            return 0
        return recipe_web_test()

    def docs() -> int:
        if IS_LINUX and ARCH not in ("x86_64", "amd64") and doxygen_problem(find_doxygen(env.get("PATH"))):
            print(c_yellow("  No recent Doxygen for this processor: skipping the docs (CI's `Docs` builds them)."))
            return 0
        return recipe_doxygen(open_browser=False)

    steps: list[tuple[str, Callable[[], int]]] = [
        ("format-check", lambda: run_format(CONFIG, check_only=True, formatter_script=FORMATTER_SCRIPT)),
        (fw_debug, lambda: build_preset(CONFIG, fw_debug)),
        (fw_release, lambda: build_preset(CONFIG, fw_release)),
        (f"{fw_debug} (Ninja)", lambda: build_and_test_ninja(CONFIG, fw_debug, run_tests=False)),
        ("client.elf in every variant", check_elfs),
        (host_preset, lambda: build_preset(CONFIG, host_preset)),
        (f"ctest {host_preset}", lambda: run_ctest(CONFIG, host_preset)),
        (f"{host_preset} (Ninja) and its tests", lambda: build_and_test_ninja(CONFIG, host_preset, run_tests=True)),
        ("Renode e2e", lambda: recipe_renode_e2e(host_preset, fw_debug, board=spec.name)),
        *bootloader_checks(host_preset, fw_release, spec.name),
        ("docs", docs),
        ("lint", lambda: run_lint(CONFIG, host_preset)),
        ("web-test", web_test),
    ]
    if sanitizers:
        for preset in ("host-asan", "host-tsan"):
            steps += [
                (preset, lambda p=preset: build_preset(CONFIG, p)),
                (f"ctest {preset}", lambda p=preset: run_ctest(CONFIG, p)),
            ]
    return run_gate(steps)


def recipe_gate_all_boards(host_preset: str) -> int:
    statuses = {s.key: s.found for s in check_all_prereqs()}
    steps: list[tuple[str, Callable[[], int]]] = [
        (host_preset, lambda: build_preset(CONFIG, host_preset)),
        (f"ctest {host_preset}", lambda: run_ctest(CONFIG, host_preset)),
    ]
    for spec in BOARDS:
        missing = [req for req in spec.required_prereqs if not statuses.get(req, False)]
        if missing:
            print(c_yellow(f"  Skipping board `{spec.name}` (missing prereqs: {', '.join(missing)})."))
            continue
        steps.append((f"{spec.name} ({spec.firmware_debug_preset})", lambda p=spec.firmware_debug_preset: build_preset(CONFIG, p)))
        if spec.firmware_release_preset and spec.firmware_release_preset != spec.firmware_debug_preset:
            steps.append((f"{spec.name} ({spec.firmware_release_preset})", lambda p=spec.firmware_release_preset: build_preset(CONFIG, p)))
        if statuses.get("renode", False):
            fw_rel = spec.firmware_release_preset or spec.firmware_debug_preset
            steps.append((f"{spec.name} Renode e2e", lambda s=spec: recipe_renode_e2e(host_preset, s.firmware_debug_preset, board=s.name)))
            steps += [(f"{spec.name}: {name}", step) for name, step in bootloader_checks(host_preset, fw_rel, spec.name)]
    return run_gate(steps)


def recipe_media_check() -> int:
    return run_cmd_live([sys.executable, str(REPO_ROOT / "tools/media/refresh_media.py"), "--check"])


def recipe_media_refresh() -> int:
    return run_cmd_live([sys.executable, str(REPO_ROOT / "tools/media/refresh_media.py"), "--all"], env=build_child_env())


def _fuzz_targets(target: Optional[str]) -> tuple[list[Path], dict[str, Path]]:
    fuzz_bin_dir = REPO_ROOT / "build" / "host-fuzz" / "fuzz"
    corpora: dict[str, Path] = {}
    corpus_root = REPO_ROOT / "tests" / "fuzz" / "corpus"
    if corpus_root.is_dir():
        for corpus_dir in sorted(corpus_root.iterdir()):
            if corpus_dir.is_dir():
                corpora[corpus_dir.name] = corpus_dir
    if target:
        exe = fuzz_bin_dir / (f"{target}.exe" if IS_WINDOWS else target)
        return ([exe] if exe.is_file() else []), corpora
    if not fuzz_bin_dir.is_dir():
        return [], corpora
    bins = [
        p
        for p in sorted(fuzz_bin_dir.iterdir())
        if p.is_file() and (p.stat().st_mode & 0o111) and not p.name.endswith(".dSYM")
    ]
    return bins, corpora


def _build_fuzz(target: Optional[str]) -> int:
    if not target:
        return build_preset(CONFIG, "host-fuzz")
    env = build_child_env()
    cfg_cmd = ["cmake", "--preset", "host-fuzz"]
    if IS_MACOS:
        prefix = find_brew_prefix()
        if prefix:
            cfg_cmd.append(f"-DCMAKE_PREFIX_PATH={prefix}")
    if run_cmd_live(cfg_cmd, cwd=REPO_ROOT, env=env) != 0:
        return 1
    return run_cmd_live(
        ["cmake", "--build", "--preset", "host-fuzz", "--target", target, *parallel_args()],
        cwd=REPO_ROOT,
        env=env,
    )


def recipe_fuzz(target: Optional[str] = None, seconds: int = 30) -> int:
    """Build host-fuzz and run one or all libFuzzer targets."""
    if seconds <= 0:
        print(c_red("--seconds must be positive."))
        return 2
    rc = _build_fuzz(target)
    if rc != 0:
        return rc
    bins, corpora = _fuzz_targets(target)
    if not bins:
        print(c_red(f"No fuzz binary found for {target or 'host-fuzz'} in build/host-fuzz/fuzz/."))
        return 1
    env = build_child_env()
    for exe in bins:
        name = exe.stem
        work_dir = REPO_ROOT / "build" / "host-fuzz" / "work" / name
        art_dir = REPO_ROOT / "build" / "host-fuzz" / "artifacts" / name
        work_dir.mkdir(parents=True, exist_ok=True)
        art_dir.mkdir(parents=True, exist_ok=True)
        cmd = [str(exe), f"-max_total_time={seconds}", f"-artifact_prefix={art_dir}/", str(work_dir)]
        if name in corpora:
            cmd.append(str(corpora[name]))
        print(c_cyan(f"\nFuzzing {name} for {seconds} s..."), flush=True)
        rc = run_cmd_live(cmd, cwd=REPO_ROOT, env=env)
        if rc != 0:
            return rc
    print(c_green(f"\nFuzzed {len(bins)} target(s) cleanly."))
    return 0


# ==============================================================================
# Unified Workbench Menu Items & Interactive Forms
# ==============================================================================


def _render_status_strip(host_preset: str, fw_preset: str, statuses: list[PrereqStatus]) -> list[str]:
    ws = inspect_workspace(host_preset, fw_preset, statuses)
    tools_line = "  Tools:     " + "  ".join(
        [
            status_pill("CMake", ws.has_cmake),
            status_pill("C++20", ws.has_cxx),
            status_pill("Ninja", ws.has_ninja, opt=True),
            status_pill("ArmGCC", ws.has_arm, opt=True),
            status_pill("RiscvGCC", ws.has_riscv, opt=True),
            status_pill("picotool", ws.has_picotool, opt=True),
            status_pill("ESP-IDF", ws.has_esp_idf, opt=True),
            status_pill("Renode", ws.has_renode),
            status_pill("SWD", ws.has_flash_tool, opt=True),
            status_pill("Doxygen", ws.has_docs_tools, opt=True),
        ]
    )
    art_line = "  Artifacts: " + "  ".join(
        [
            status_pill("server", bool(ws.server_bin)),
            status_pill("test_client", bool(ws.test_client_bin)),
            status_pill("unit_tests", bool(ws.unit_tests_bin)),
            status_pill("front_panel", bool(ws.front_panel_bin)),
            status_pill("client.elf", bool(ws.client_elf)),
            status_pill("docs", bool(ws.docs_html), opt=True),
        ]
    )
    return [tools_line, art_line]


def build_workbench_items(ws: WorkspaceState) -> list[WorkbenchItem]:
    hp = ws.host_preset
    fp = ws.fw_preset
    active_board = board_for_firmware_preset(fp)
    active_deck = deck_boards.board(active_board.name)

    def gate(
        need_server: bool = False,
        need_test_client: bool = False,
        need_panel: bool = False,
        need_ctest: bool = False,
        need_elf: bool = False,
        need_renode: bool = False,
        need_flash_tool: bool = False,
        need_docs_tools: bool = False,
        need_docs_html: bool = False,
        need_llvm_tools: bool = False,
        need_web_tools: bool = False,
        need_swift: bool = False,
        need_dotnet: bool = False,
    ) -> tuple[bool, list[str], list[str], str]:
        m_presets: list[str] = []
        m_tools: list[str] = []
        reasons: list[str] = []

        if need_renode and not ws.has_renode:
            m_tools.append("renode")
            reasons.append("Renode")
        if need_flash_tool and not ws.has_flash_tool:
            m_tools.append("flash")
            reasons.append("OpenOCD/SWD flasher")
        if need_docs_tools and not ws.has_docs_tools:
            m_tools.append("docs")
            reasons.append("Doxygen+Graphviz")
        if need_llvm_tools and not ws.has_llvm_tools:
            m_tools.append("llvm")
            reasons.append("LLVM (clang-format + clang-tidy)")
        if need_web_tools and not ws.has_web_tools:
            m_tools.append("web")
            reasons.append("Emscripten + Node")
        if need_swift and not ws.has_swift:
            m_tools.append("swift")
            reasons.append("Swift")
        if need_dotnet and not ws.has_dotnet:
            m_tools.append("dotnet")
            reasons.append(".NET 10 SDK")

        need_host_build = (
            (need_server and not ws.server_bin)
            or (need_test_client and not ws.test_client_bin)
            or (need_panel and not ws.front_panel_bin)
            or (need_ctest and not ws.ctest_ready)
        )
        if need_host_build:
            m_presets.append(hp)
            reasons.append(hp)
        if need_elf and not ws.client_elf:
            m_presets.append(fp)
            reasons.append(fp)
        if need_docs_html and not ws.docs_html:
            reasons.append("build docs first")

        if reasons:
            return False, m_presets, m_tools, f"needs: {', '.join(reasons)}"
        return True, [], [], "ready"

    def _run_docs_build_and_prompt() -> None:
        rc = recipe_doxygen(open_browser=False)
        if rc == 0 and CONFIG.docs_index_html.is_file():
            if tui_confirm(
                "Doxygen HTML Built (0 Warnings)",
                ["Open build/docs/html/index.html in your browser?"],
                yes_label="Open Browser",
                no_label="Done",
            ):
                webbrowser.open(CONFIG.docs_index_html.as_uri())
        else:
            pause_after_command()

    def _build_and_open_missing_docs() -> bool:
        if tui_confirm(
            "Doxygen HTML Not Generated Yet",
            ["build/docs/html/index.html does not exist yet.", "", "Generate Doxygen HTML now and open it?"],
            yes_label="Build & Open Docs",
            no_label="Back",
        ):
            recipe_doxygen(open_browser=True)
            pause_after_command()
        return True

    def _run_emu_attach() -> None:
        form = tui_form(
            "Renode Attach Configuration",
            "Connect the emulated deck's USB serial port to an already-running host server.",
            [FormField("port", "Server TCP Port (127.0.0.1)", "9000", help_text="TCP port where `server` is listening.")],
            submit_label="Launch Renode",
        )
        if form:
            recipe_renode_gui(hp, fp, "attach", server_port=form["port"])
            pause_after_command()

    def _run_renode_e2e_form() -> None:
        form = tui_form(
            "Headless Full-ELF Renode E2E",
            "Runs all 10 automated hardware-in-the-loop checks against the deck (bootloader + client).",
            [FormField("capture_dir", "Optional PPM Capture Dir", "", help_text="Leave empty to skip dumping 5-mode PPM frames.")],
            submit_label="Run E2E Suite",
        )
        if form:
            recipe_renode_e2e(hp, fp, capture_dir=form["capture_dir"])
            pause_after_command()

    def _run_flash_form() -> None:
        action_choices = [
            "One-time full install / recovery (SWD / BOOTSEL UF2 / esptool)",
            "Update the client over USB (no probe)",
        ]
        probe_choices = [
            "CMSIS-DAP / WeAct Mini Debugger (OpenOCD)",
            "ST-Link V2/V2-1/V3 (OpenOCD)",
        ]
        probe_map = {probe_choices[0]: "cmsis-dap", probe_choices[1]: "stlink"}
        form = tui_form(
            f"Put Firmware on {active_board.label}",
            "STM32: SWD probe + USB-C power. Pico 2: BOOTSEL UF2 / picotool. ESP32: esptool (BOOT+RESET). Later updates go over USB.",
            [
                FormField("preset", "Firmware Preset", fp, choices=list(FIRMWARE_PRESETS), help_text="Select any supported board's debug or release preset."),
                FormField("action", "Action", action_choices[0], choices=action_choices, help_text="Install the bootloader + client once with the board's native flasher; later updates go over USB."),
                FormField("probe", "Debug Probe (SWD boards)", probe_choices[0], choices=probe_choices, help_text="Used for STM32 / RP2350 SWD flashing (ignored for ESP32 esptool)."),
                FormField("speed", "SWD Clock (kHz)", "1000", choices=["1000", "2000", "4000", "480"], help_text="1000 kHz is safe for jumper wires; drop to 480 kHz if unreliable."),
            ],
            submit_label="Go",
        )
        if form:
            sel_fp = form["preset"]
            if not find_built_binary(sel_fp, "src/client", "client.bin"):
                if not configure_and_build_preset(sel_fp):
                    pause_after_command()
                    return
            if form["action"] == action_choices[0]:
                recipe_flash_bootloader(hp, sel_fp, probe=probe_map[form["probe"]], speed_khz=form["speed"])
            else:
                recipe_update_usb(hp, sel_fp)
            pause_after_command()

    def _run_debug_uart_form() -> None:
        detected = find_debug_uart_port(hp) or ""
        ports = ([detected] if detected else []) + [p for p in list_serial_ports() if p != detected]
        default_port = ports[0] if ports else ("COM4" if IS_WINDOWS else "/dev/cu.usbmodem1102")
        form = tui_form(
            "Firmware Debug Console (Board Debug UART)",
            "Dedicated 115200 8N1 debug console (STM32 USART1, Pico 2 / ESP32 UART0); production deck protocol runs over USB.",
            [
                FormField("port", "Debug UART Serial Port", default_port, choices=ports if len(ports) > 1 else [], help_text="Select the USB-TTL adapter, SWD debugger CDC UART, or ESP32-P4 onboard CH343P port."),
                FormField("baud", "Baud Rate", "115200", choices=["115200", "230400", "460800"]),
            ],
            submit_label="Open Debug Console",
        )
        if form:
            recipe_debug_uart(hp, port=form["port"], baud=int(form["baud"]))
            pause_after_command()

    def _run_web_mixer_form() -> None:
        form = tui_form(
            "Web Mixer (server --web)",
            "Serves the touch mixer page and its WebSocket clients. Anyone who can reach the port can change volumes.",
            [
                FormField("mixer", "Audio Backend", "Synthetic --mock-mixer", choices=["Synthetic --mock-mixer", "Live OS Audio"], help_text="Synthetic animated audio or real macOS CoreAudio / Windows WASAPI."),
                FormField("port", "HTTP Port", "8080", help_text="Port the page is served on (0 picks a free one)."),
                FormField("reach", "Reachable From", "Local network (0.0.0.0)", choices=["Local network (0.0.0.0)", "This host only (127.0.0.1)"], help_text="Local network lets a phone on the same Wi-Fi open it."),
            ],
            submit_label="Start Web Mixer",
        )
        if form:
            bind = "127.0.0.1" if form["reach"].startswith("This host") else "0.0.0.0"
            recipe_web_mixer(hp, mock_mixer=form["mixer"].startswith("Synthetic"), port=form["port"], bind=bind)
            pause_after_command()

    def _run_paired_form() -> None:
        transports = ["TCP (localhost)", "Bridged Serial PTY"] if not IS_WINDOWS else ["TCP (localhost)"]
        form = tui_form(
            "Paired Host Server + Test Client Configurator",
            "Automatically manages the background `server` lifecycle and pairs it with `server_test_client`.",
            [
                FormField("transport", "Transport", transports[0], choices=transports, help_text="TCP loopback or zero-dependency pure-Python POSIX PTY pair."),
                FormField("mixer", "Audio Backend", "Synthetic --mock-mixer", choices=["Synthetic --mock-mixer", "Live OS Audio"], help_text="Use synthetic animated audio or real macOS CoreAudio / Windows WASAPI."),
                FormField("ui", "Client Mode", "Interactive FTXUI TUI", choices=["Interactive FTXUI TUI", "Headless Scripted CLI"], help_text="Full terminal mixer TUI or line-oriented stdin/stdout scripting."),
                FormField("baud", "Serial Baud (PTY only)", "115200", choices=["115200", "230400", "460800", "921600"], help_text="Baud rate passed to SerialTransport when using Bridged Serial PTY."),
            ],
            submit_label="Launch Paired Session",
        )
        if form:
            mock_flag = form["mixer"].startswith("Synthetic")
            headless = form["ui"].startswith("Headless")
            if form["transport"].startswith("Bridged"):
                recipe_paired_serial_pty(hp, mock_mixer=mock_flag, headless=headless, baud=int(form["baud"]))
            else:
                recipe_paired_tcp(hp, mock_mixer=mock_flag, headless=headless)
            pause_after_command()

    def _run_standalone_server_form() -> None:
        ports = ["auto"] + list_serial_ports()
        form = tui_form(
            "Standalone Host Server",
            "Run `server` directly for physical VMX Deck USB / serial hardware or TCP clients (Ctrl-C to stop).",
            [
                FormField("transport", "Transport", "Auto-Detect USB / Serial", choices=["Auto-Detect USB / Serial", "Serial (Manual Port)", "TCP", "Auto-Detect Serial + TCP"], help_text="Auto-detect attached VMX Deck boards over USB CDC, open an explicit serial port, listen on TCP, or serve both."),
                FormField("tcp_port", "TCP Port (TCP mode)", "9000", help_text="TCP listen port on 127.0.0.1."),
                FormField("serial", "Serial Device (Manual Serial)", ports[0], choices=ports if len(ports) > 1 else [], help_text="Use 'auto' or pick a specific serial device path."),
                FormField("baud", "Baud Rate (Serial mode)", "115200", choices=["115200", "230400", "460800", "921600"]),
                FormField("max_clients", "Max TCP Clients", "8", choices=["8", "1", "2", "4", "16"], help_text="Most TCP clients served at once (--max-clients)."),
                FormField("web", "Web Mixer (--web)", "Off", choices=["Off", "Local network :8080", "This host only :8080"], help_text="Also serve the phone/tablet mixer page (needs the web preset built before the host)."),
                FormField("mixer", "Audio Backend", "Synthetic --mock-mixer" if IS_LINUX else "Live OS Audio", choices=["Live OS Audio", "Synthetic --mock-mixer"]),
                FormField("log", "Log Verbosity", "Normal", choices=["Normal", "Verbose (-v)", "Quiet (-q)"]),
            ],
            submit_label="Start Server",
        )
        if form:
            srv = find_built_binary(hp, "src/server", "server")
            if srv:
                cmd = [str(srv)]
                transport = form["transport"]
                if transport.startswith("Auto-Detect"):
                    cmd += ["--serial", "auto", "--baud", form["baud"]]
                elif transport.startswith("Serial"):
                    cmd += ["--serial", form["serial"], "--baud", form["baud"]]
                if transport == "TCP" or transport.endswith("+ TCP"):
                    cmd += ["--tcp", form["tcp_port"], "--bind", "127.0.0.1", "--max-clients", form["max_clients"]]
                if not form["web"].startswith("Off"):
                    cmd += ["--web", "8080", "--web-bind", "127.0.0.1" if form["web"].startswith("This host") else "0.0.0.0"]
                if form["mixer"].startswith("Synthetic"):
                    cmd.append("--mock-mixer")
                if form["log"].startswith("Verbose"):
                    cmd.append("-v")
                elif form["log"].startswith("Quiet"):
                    cmd.append("-q")
                try:
                    run_cmd_live(cmd)
                except KeyboardInterrupt:
                    pass
                pause_after_command()

    def _run_standalone_client_form() -> None:
        ports = list_serial_ports()
        default_port = ports[0] if ports else ("COM4" if IS_WINDOWS else "/dev/cu.usbserial-0002")
        form = tui_form(
            "Standalone Server Test Client",
            "Connect `server_test_client` directly to an existing server over TCP or Serial.",
            [
                FormField("transport", "Transport", "TCP", choices=["TCP", "Serial"]),
                FormField("endpoint", "TCP Endpoint (host:port)", "127.0.0.1:9000"),
                FormField("serial", "Serial Device (Serial mode)", default_port, choices=ports if len(ports) > 1 else []),
                FormField("baud", "Baud Rate (Serial mode)", "115200", choices=["115200", "230400", "460800", "921600"]),
                FormField("ui", "Client Mode", "Interactive FTXUI TUI", choices=["Interactive FTXUI TUI", "Headless Scripted CLI"]),
                FormField("peaks", "Log Peak Batches", "No", choices=["No", "Yes (--log-peaks)"]),
            ],
            submit_label="Launch Test Client",
        )
        if form:
            cli = find_built_binary(hp, "src/server_test_client", "server_test_client")
            if cli:
                cmd = [str(cli)]
                if form["transport"] == "Serial":
                    cmd += ["--serial", form["serial"], "--baud", form["baud"]]
                else:
                    cmd += ["--tcp", form["endpoint"]]
                if form["ui"].startswith("Headless"):
                    cmd.append("--headless")
                if form["peaks"].startswith("Yes"):
                    cmd.append("--log-peaks")
                run_cmd_live(cmd)
                pause_after_command()

    def _run_ctest_form() -> None:
        avail = [p for p in HOST_PRESETS if not (IS_WINDOWS and ("asan" in p or "tsan" in p))]
        form = tui_form(
            "CTest Suite Options",
            "Select which host preset and test label tier to run.",
            [
                FormField("preset", "Host CMake Preset", hp, choices=avail, help_text="Preset will be built automatically if not yet configured."),
                FormField("scope", "Test Label Filter", "All Tests", choices=["All Tests", "Unit Only (-L unit)", "Integration Only (-L integration)"]),
            ],
            submit_label="Run CTest",
        )
        if form:
            preset = form["preset"]
            if not (REPO_ROOT / "build" / preset / "CTestTestfile.cmake").is_file():
                if not configure_and_build_preset(preset):
                    pause_after_command()
                    return
            lbl = "unit" if form["scope"].startswith("Unit") else ("integration" if form["scope"].startswith("Integration") else "")
            run_ctest(CONFIG, preset, label=lbl)
            pause_after_command()

    both_built = bool(ws.server_bin and ws.test_client_bin and ws.unit_tests_bin and ws.client_elf)
    build_missing_tools: list[str] = []
    if not ws.has_cmake:
        build_missing_tools.append("cmake")
    if not ws.has_cxx:
        build_missing_tools.append("cxx")
    if active_deck.is_esp:
        if not ws.has_esp_idf:
            build_missing_tools.append("esp_idf")
        if not ws.has_ninja:
            build_missing_tools.append("ninja")
    items: list[WorkbenchItem] = [
        WorkbenchItem(
            key="build_standard",
            section="BUILD & SETUP",
            label=f"Build Active Full Stack ({hp} + {fp})",
            description=f"Configure & compile active host ({hp}) and {active_board.label} firmware ({fp}) presets.",
            enabled=not build_missing_tools,
            missing_tools=build_missing_tools,
            badge=("rebuild" if both_built else "recommended") if not build_missing_tools else f"needs: {', '.join(build_missing_tools)}",
            kind="build",
            on_run=lambda: [configure_and_build_preset(p) for p in (hp, fp)],
        ),
        WorkbenchItem(
            key="build_checklist",
            section="BUILD & SETUP",
            label="Build CMake Presets Checklist...  [b]",
            description="Interactive checkbox picker for host, sanitizer, firmware, web (.wasm) and desktop app SDK presets.",
            enabled=ws.has_cmake,
            missing_tools=[] if ws.has_cmake else ["cmake"],
            badge="multi-select",
            kind="build",
        ),
        WorkbenchItem(
            key="prereqs",
            section="BUILD & SETUP",
            label="Prerequisites & Platform Installer...  [p]",
            description="Inspect all toolchain prerequisites and pull down missing dependencies for macOS, Linux, or Windows.",
            enabled=True,
            badge="all ok" if all(s.found for s in ws.prereqs.values()) else "missing items",
            kind="build",
        ),
    ]

    ok, mp, mt, bdg = gate(need_docs_tools=True)
    items.append(
        WorkbenchItem(
            key="docs_build_open",
            section="DOCUMENTATION (INDEPENDENT OF APP BUILDS)",
            label="Build & View Doxygen HTML Docs",
            description="Generates strict Doxygen HTML (all 13 module topics + Graphviz diagrams) and opens it — no C++ build needed.",
            enabled=ok, missing_presets=mp, missing_tools=mt,
            badge="ready (built)" if (ok and ws.docs_html) else bdg,
            kind="docs",
            on_run=_run_docs_build_and_prompt,
            pause_after=False,
        )
    )
    ok, mp, mt, bdg = gate(need_docs_html=True)
    items.append(
        WorkbenchItem(
            key="docs_open_only",
            section="DOCUMENTATION (INDEPENDENT OF APP BUILDS)",
            label="Open Existing Doxygen HTML in Browser",
            description="Opens build/docs/html/index.html directly in your default web browser without regenerating.",
            enabled=ok, missing_presets=mp, missing_tools=mt, badge=bdg, kind="docs",
            on_run=lambda: webbrowser.open(CONFIG.docs_index_html.as_uri()),
            on_disabled=_build_and_open_missing_docs,
            pause_after=False,
        )
    )

    ok, mp, mt, bdg = gate(need_llvm_tools=True)
    items.append(
        WorkbenchItem(
            key="format_check",
            section="CODE QUALITY (CLANG-FORMAT & CLANG-TIDY)",
            label="Check C/C++ Formatting  (clang-format --dry-run)",
            description="Verifies all C11 and C++20 sources & headers conform to .clang-format without modifying files.",
            enabled=ok, missing_presets=mp, missing_tools=mt, badge=bdg, kind="docs",
            on_run=lambda: run_format(CONFIG, check_only=True, formatter_script=FORMATTER_SCRIPT),
        )
    )
    items.append(
        WorkbenchItem(
            key="format_apply",
            section="CODE QUALITY (CLANG-FORMAT & CLANG-TIDY)",
            label="Auto-Format C/C++ Sources In-Place  (clang-format -i)",
            description="Formats all project C11 and C++20 sources & headers according to .clang-format.",
            enabled=ok, missing_presets=mp, missing_tools=mt, badge=bdg, kind="docs",
            on_run=lambda: run_format(CONFIG, check_only=False, formatter_script=FORMATTER_SCRIPT),
        )
    )
    items.append(
        WorkbenchItem(
            key="lint_run",
            section="CODE QUALITY (CLANG-FORMAT & CLANG-TIDY)",
            label=f"Run clang-tidy Linter  ({hp})",
            description="Runs strict clang-tidy checks & C11/C++20 naming rules across host & portable C11 libraries.",
            enabled=ok and ws.has_cmake, missing_presets=mp, missing_tools=mt, badge=bdg, kind="docs",
            on_run=lambda: run_lint(CONFIG, hp),
        )
    )

    emu_section = "DECK EMULATION (RENODE) & HARDWARE FLASHING"
    ok, mp, mt, bdg = gate(need_server=True, need_panel=True, need_elf=True, need_renode=True)
    items.append(
        WorkbenchItem(
            key="emu_mock",
            section=emu_section,
            label="Renode Emulator + SDL2 Front Panel  (Mock Mixer)",
            description=f"Runs {active_board.label} firmware (bootloader + client) in Renode bridged to server --mock-mixer + virtual knobs.",
            enabled=ok, missing_presets=mp, missing_tools=mt, badge=bdg,
            on_run=lambda: recipe_renode_gui(hp, fp, "mock"),
        )
    )
    items.append(
        WorkbenchItem(
            key="emu_live",
            section=emu_section,
            label="Renode Emulator + SDL2 Front Panel  (Live OS Audio)",
            description="Control your real macOS CoreAudio or Windows WASAPI audio mixer live from the emulated deck!",
            enabled=ok, missing_presets=mp, missing_tools=mt, badge=bdg,
            on_run=lambda: recipe_renode_gui(hp, fp, "live"),
        )
    )
    ok, mp, mt, bdg = gate(need_panel=True, need_elf=True, need_renode=True)
    items.append(
        WorkbenchItem(
            key="emu_attach",
            section=emu_section,
            label="Renode Emulator + SDL2 Front Panel  (Attach to Server...)",
            description="Connect the emulated deck's USB serial port to an already-running host server on a custom localhost TCP port.",
            enabled=ok, missing_presets=mp, missing_tools=mt, badge=bdg,
            on_run=_run_emu_attach, pause_after=False,
        )
    )
    ok, mp, mt, bdg = gate(need_server=True, need_elf=True, need_renode=True)
    items.append(
        WorkbenchItem(
            key="renode_e2e",
            section=emu_section,
            label="Headless 10-Check Full-ELF Renode E2E Suite",
            description="Boots the active board (bootloader + client) against server --mock-mixer and verifies all 10 HIL checks (no SDL2 required).",
            enabled=ok, missing_presets=mp, missing_tools=mt, badge=bdg,
            on_run=_run_renode_e2e_form, pause_after=False,
        )
    )
    ok, mp, mt, bdg = gate(need_elf=True)
    items.append(
        WorkbenchItem(
            key="flash_hw",
            section=emu_section,
            label="Put Firmware on Hardware...  (Install / USB update)",
            description="One-time bootloader + client install (SWD / BOOTSEL UF2 / esptool) or probe-free USB firmware update.",
            enabled=ok, missing_presets=mp, missing_tools=mt, badge=bdg,
            on_run=_run_flash_form, pause_after=False,
        )
    )
    items.append(
        WorkbenchItem(
            key="debug_uart",
            section=emu_section,
            label="Firmware Debug Console...  (Board Debug UART @ 115200)",
            description="Attach to the board's debug UART (USART1 / UART0 / CH343P USB-C) for live firmware logs alongside USB.",
            enabled=True, badge="ready",
            on_run=_run_debug_uart_form, pause_after=False,
        )
    )

    app_section = "DESKTOP & WEB MIXER APPS"
    ok, mp, mt, bdg = gate(need_web_tools=True)
    items.append(
        WorkbenchItem(
            key="web_mixer_mock",
            section=app_section,
            label="Web Mixer for a Phone or Tablet  (Mock Mixer, port 8080)",
            description="Builds the .wasm and the host if needed, then serves the touch mixer page on the local network with server --web.",
            enabled=ok and ws.has_cmake and ws.has_cxx, missing_presets=mp, missing_tools=mt,
            badge=("ready (.wasm built)" if ws.web_wasm_built else "builds .wasm") if ok else bdg,
            on_run=lambda: recipe_web_mixer(hp, mock_mixer=True),
        )
    )
    items.append(
        WorkbenchItem(
            key="web_mixer_custom",
            section=app_section,
            label="Web Mixer...  (Mixer, Port & Reach)",
            description="Interactive form: mock or live OS audio, port, and local network vs this host only.",
            enabled=ok and ws.has_cmake and ws.has_cxx, missing_presets=mp, missing_tools=mt,
            badge="options" if ok else bdg,
            on_run=_run_web_mixer_form, pause_after=False,
        )
    )
    items.append(
        WorkbenchItem(
            key="web_test",
            section=app_section,
            label="WebAssembly Unit Tests  (web preset under Node)",
            description="Builds wire_protocol and client_core with Emscripten and runs their tests and the web client smoke test in Node.",
            enabled=ok and ws.has_cmake, missing_presets=mp, missing_tools=mt, badge=bdg,
            on_run=lambda: recipe_web_test(),
        )
    )
    if IS_MACOS:
        ok, mp, mt, bdg = gate(need_swift=True)
        items.append(
            WorkbenchItem(
                key="macos_app_open",
                section=app_section,
                label="Build & Open the macOS Menu Bar App  (VMX Deck.app)",
                description="Builds the app SDK and the Swift package, bundles and signs build/macos-app/VMX Deck.app, then opens it.",
                enabled=ok and ws.has_cmake, missing_presets=mp, missing_tools=mt,
                badge=("rebuild" if MACOS_APP_BUNDLE.is_dir() else "ready") if ok else bdg,
                on_run=lambda: recipe_macos_app(open_app=True),
            )
        )
        items.append(
            WorkbenchItem(
                key="macos_test",
                section=app_section,
                label="Run the macOS App's Swift Tests",
                description="Builds the macos-app preset, then runs the VmxDeckKit swift-testing suites on the mock mixer.",
                enabled=ok and ws.has_cmake, missing_presets=mp, missing_tools=mt, badge=bdg,
                on_run=lambda: recipe_macos_test(),
            )
        )
    if IS_LINUX:
        ok, mp, mt, bdg = gate()
        items.append(
            WorkbenchItem(
                key="linux_install",
                section=app_section,
                label="Install the Server on This Desktop  (server --install)",
                description="Builds host-release, then runs the server whenever you log in and offers to set up USB access.",
                enabled=ok and ws.has_cmake, missing_presets=mp, missing_tools=mt, badge=bdg,
                on_run=lambda: recipe_linux_server(),
            )
        )
        items.append(
            WorkbenchItem(
                key="linux_uninstall",
                section=app_section,
                label="Remove the Installed Server  (server --uninstall)",
                description="Stops and removes the service, the program and its paired devices.",
                enabled=True, missing_presets=[], missing_tools=[], badge="ready",
                on_run=lambda: recipe_linux_server(uninstall=True),
            )
        )
        items.append(
            WorkbenchItem(
                key="linux_mixer_test",
                section=app_section,
                label="Test on Real Sound Servers  (PipeWire & PulseAudio)",
                description="Runs the server against private sound servers with virtual devices; skips those not installed.",
                enabled=ok and ws.has_cmake, missing_presets=mp, missing_tools=mt, badge=bdg,
                on_run=lambda: recipe_linux_mixer_test(ws.host_preset),
            )
        )
    if IS_WINDOWS:
        ok, mp, mt, bdg = gate(need_dotnet=True)
        items.append(
            WorkbenchItem(
                key="windows_app_open",
                section=app_section,
                label="Build & Run the Windows Tray App  (VmxDeckMixer.exe)",
                description="Builds the C++/CLI bridge, publishes the WinUI 3 app into build/windows-app/VmxDeckMixer, then starts it in the tray.",
                enabled=ok and ws.has_cmake, missing_presets=mp, missing_tools=mt,
                badge=("rebuild" if WINDOWS_APP_EXE.is_file() else "ready") if ok else bdg,
                on_run=lambda: recipe_windows_app(open_app=True),
            )
        )
        items.append(
            WorkbenchItem(
                key="windows_test",
                section=app_section,
                label="Run the Windows App's C# Tests",
                description="Builds the bridge, then runs VmxDeckBridge.Tests and VmxDeckKit.Tests (xUnit) on the mock mixer.",
                enabled=ok and ws.has_cmake, missing_presets=mp, missing_tools=mt, badge=bdg,
                on_run=lambda: recipe_windows_test(),
            )
        )

    ok, mp, mt, bdg = gate(need_server=True, need_test_client=True)
    items.append(
        WorkbenchItem(
            key="paired_tcp_mock",
            section="PAIRED HOST SERVER + TEST CLIENT",
            label="Paired Server (Mock Mixer) + FTXUI TUI  [TCP]",
            description="Spawns server --mock-mixer in background, connects interactive FTXUI server_test_client, tears down cleanly.",
            enabled=ok, missing_presets=mp, missing_tools=mt, badge=bdg,
            on_run=lambda: recipe_paired_tcp(hp, mock_mixer=True, headless=False),
        )
    )
    items.append(
        WorkbenchItem(
            key="paired_tcp_live",
            section="PAIRED HOST SERVER + TEST CLIENT",
            label="Paired Server (Live OS Audio) + FTXUI TUI  [TCP]",
            description="Spawns server against live OS audio (CoreAudio/WASAPI) paired with interactive FTXUI server_test_client.",
            enabled=ok, missing_presets=mp, missing_tools=mt, badge=bdg,
            on_run=lambda: recipe_paired_tcp(hp, mock_mixer=False, headless=False),
        )
    )
    items.append(
        WorkbenchItem(
            key="paired_custom",
            section="PAIRED HOST SERVER + TEST CLIENT",
            label="Paired Server + Client Configurator...  (TCP / Serial PTY / Headless)",
            description="Interactive TUI form to pick TCP vs pure-Python Bridged Serial PTY, Mock vs Live mixer, and TUI vs Headless.",
            enabled=ok, missing_presets=mp, missing_tools=mt, badge=bdg,
            on_run=_run_paired_form, pause_after=False,
        )
    )

    ok, mp, mt, bdg = gate(need_server=True)
    items.append(
        WorkbenchItem(
            key="standalone_server",
            section="STANDALONE TOOLS & AUTOMATED TESTS",
            label="Standalone Host Server...  (TCP or Physical Serial)",
            description="Interactive form to launch server for physical VMX Deck hardware (auto-lists COM / /dev/cu.* ports).",
            enabled=ok, missing_presets=mp, missing_tools=mt, badge=bdg,
            on_run=_run_standalone_server_form, pause_after=False,
        )
    )
    ok, mp, mt, bdg = gate(need_test_client=True)
    items.append(
        WorkbenchItem(
            key="standalone_client",
            section="STANDALONE TOOLS & AUTOMATED TESTS",
            label="Standalone Server Test Client...  (TUI or Headless)",
            description="Interactive form to connect server_test_client to any TCP endpoint or serial port.",
            enabled=ok, missing_presets=mp, missing_tools=mt, badge=bdg,
            on_run=_run_standalone_client_form, pause_after=False,
        )
    )
    ok, mp, mt, bdg = gate(need_ctest=True)
    items.append(
        WorkbenchItem(
            key="ctest_quick",
            section="STANDALONE TOOLS & AUTOMATED TESTS",
            label=f"Run Host CTest Suite ({hp})",
            description="Runs all GoogleTest unit tests + two-process integration tests for the active host preset.",
            enabled=ok, missing_presets=mp, missing_tools=mt, badge=bdg,
            on_run=lambda: run_ctest(CONFIG, hp),
        )
    )
    items.append(
        WorkbenchItem(
            key="ctest_custom",
            section="STANDALONE TOOLS & AUTOMATED TESTS",
            label="Run CTest Suite with Options...  (Preset & Label Filter)",
            description="Interactive TUI form to select any host preset (Debug/Release/ASan/TSan) and All/Unit/Integration filter.",
            enabled=ws.has_cmake and ws.has_cxx,
            missing_tools=[] if (ws.has_cmake and ws.has_cxx) else ["cmake", "cxx"],
            badge="options",
            on_run=_run_ctest_form, pause_after=False,
        )
    )

    return items


# ==============================================================================
# Named CLI Recipes & Entry Point
# ==============================================================================


def deck_recipes() -> RecipeBook:
    book = RecipeBook(CONFIG.prog)
    book.add("emu-mock", "Full-ELF Renode Emulator + SDL2 Front Panel (Mock Mixer)",
             lambda a: recipe_renode_gui(a.host_preset, a.firmware_preset, "mock", board=getattr(a, "board", "")))
    book.add("emu-live", "Full-ELF Renode Emulator + SDL2 Front Panel (Live OS Audio)",
             lambda a: recipe_renode_gui(a.host_preset, a.firmware_preset, "live", board=getattr(a, "board", "")))
    book.add("e2e", "Headless 10-Check Renode E2E Suite (the deck: bootloader + client)",
             lambda a: recipe_renode_e2e(a.host_preset, a.firmware_preset, board=getattr(a, "board", "")))
    book.add("boot-e2e", "Headless Renode Bootloader E2E Suite (E1-E14)",
             lambda a: recipe_bootloader_e2e(a.host_preset, a.firmware_preset, board=getattr(a, "board", "")))
    book.add("boot-stack", "Whether half of the bootloader's stack is left at the worst, in Renode (not on the ESP32s)",
             lambda a: recipe_bootloader_e2e(a.host_preset, a.firmware_preset, board=getattr(a, "board", ""), stack=True))
    book.add("boot-install", "The one-time install with a debug probe, rehearsed in Renode from v0.4.0 (STM32; needs OpenOCD)",
             lambda a: recipe_bootloader_install(a.host_preset, a.firmware_preset, board=getattr(a, "board", "")))
    book.add("flash", "One-time full install: bootloader + client (SWD / BOOTSEL UF2 / esptool)",
             lambda a: recipe_flash_bootloader(a.host_preset, a.firmware_preset, board=getattr(a, "board", "")))
    book.add("flash-usb", "Update the deck's client over USB through its bootloader (no probe)",
             lambda a: recipe_update_usb(a.host_preset, a.firmware_preset, board=getattr(a, "board", "")))
    book.add("debug-uart", "Stream deck firmware debug logs from the board's debug UART (115200 8N1)",
             lambda a: recipe_debug_uart(a.host_preset))
    book.add("paired-tcp-mock", "Paired Server (Mock Mixer) + Interactive TUI over TCP",
             lambda a: recipe_paired_tcp(a.host_preset, mock_mixer=True, headless=False))
    book.add("paired-tcp-live", "Paired Server (Live OS Audio) + Interactive TUI over TCP",
             lambda a: recipe_paired_tcp(a.host_preset, mock_mixer=False, headless=False))
    book.add("paired-serial-mock", "Paired Server (Mock Mixer) + Interactive TUI over Serial PTY",
             lambda a: recipe_paired_serial_pty(a.host_preset, mock_mixer=True, headless=False))
    book.add("paired-serial-live", "Paired Server (Live OS Audio) + Interactive TUI over Serial PTY",
             lambda a: recipe_paired_serial_pty(a.host_preset, mock_mixer=False, headless=False))
    register_cmake_recipes(book, CONFIG, include_build=False, include_test=True, test_name="ctest")
    register_quality_recipes(
        book,
        CONFIG,
        formatter_script=FORMATTER_SCRIPT,
        docs_pre_steps=DOCS_PRE_STEPS,
        docs_post_steps=DOCS_POST_STEPS,
        docs_clean=True,
        docs_require_dot=True,
    )
    book.add("gate", "The local gate: what CI checks that this machine can (AGENTS.md)",
             lambda a: recipe_gate(a.host_preset, a.firmware_preset, board=getattr(a, "board", "")))
    book.add("gate-full", "The local gate plus the host-asan and host-tsan tests",
             lambda a: recipe_gate(a.host_preset, a.firmware_preset, sanitizers=True, board=getattr(a, "board", "")))
    book.add("gate-all-boards", "Build + Tier 5 E2E across all boards with installed toolchains",
             lambda a: recipe_gate_all_boards(a.host_preset))
    book.add("web-test", "Build the C libraries to WebAssembly and run their tests in Node",
             lambda _a: recipe_web_test())
    book.add("web-mixer", "Serve the web mixer page on the local network, port 8080 (Mock Mixer)",
             lambda a: recipe_web_mixer(a.host_preset, mock_mixer=True))
    book.add("web-mixer-live", "Serve the web mixer page on the local network, port 8080 (Live OS Audio)",
             lambda a: recipe_web_mixer(a.host_preset, mock_mixer=False))
    book.add("linux-install", "Build the server and set it up on this Linux desktop (server --install)",
             lambda _a: recipe_linux_server())
    book.add("linux-uninstall", "Remove the installed Linux server, its service and its pairings",
             lambda _a: recipe_linux_server(uninstall=True))
    book.add("linux-mixer-test", "Test the server against private PipeWire and PulseAudio servers (Linux)",
             lambda a: recipe_linux_mixer_test(a.host_preset))
    book.add("macos-app", "Build, bundle and sign the macOS menu bar app (VMX Deck.app)",
             lambda _a: recipe_macos_app())
    book.add("macos-app-open", "Build, bundle and sign VMX Deck.app, then open it",
             lambda _a: recipe_macos_app(open_app=True))
    book.add("macos-test", "Build the app SDK and run the macOS app's Swift tests",
             lambda _a: recipe_macos_test())
    book.add("windows-app", "Build the C++/CLI bridge and publish the Windows tray app (VmxDeckMixer.exe)",
             lambda _a: recipe_windows_app())
    book.add("windows-app-open", "Build the Windows tray app if needed, then start it",
             lambda _a: recipe_windows_app(open_app=True))
    book.add("windows-app-mock", "Build the Windows tray app if needed, then start it on the mock mixer",
             lambda _a: recipe_windows_app(open_app=True, mock_mixer=True))
    book.add("windows-test", "Build the bridge and run the Windows app's C# tests (xUnit)",
             lambda _a: recipe_windows_test())
    book.add("check-media", "Check README demo GIF freshness against docs/.media-manifest.json",
             lambda _a: recipe_media_check())
    book.add("refresh-media", "Re-capture all README demo GIFs from live top-of-tree binaries",
             lambda _a: recipe_media_refresh())
    book.add("fuzz", "Build host-fuzz and run libFuzzer targets (--target NAME, --seconds N)",
             lambda a: recipe_fuzz(a.target, a.seconds))
    return book


def workbench_app() -> WorkbenchApp:
    def configure_parser(parser: argparse.ArgumentParser) -> None:
        parser.add_argument("--target", default=None, help="Fuzz target name for --run fuzz")
        parser.add_argument("--seconds", type=int, default=30, help="Seconds per target for --run fuzz (default: 30)")

    return WorkbenchApp(
        config=CONFIG,
        prereqs=PREREQS,
        recipes=deck_recipes(),
        build_items=lambda hp, fp, st: build_workbench_items(inspect_workspace(hp, fp, st)),
        render_status=_render_status_strip,
        preset_specs=_preset_specs,
        extra_bundles={"apps": ["web"] + ([APP_PRESET] if APP_PRESET else [])},
        has_firmware_presets=True,
        startup_prereq_check=True,
        bare_mode="tui",
        configure_parser=configure_parser,
        description="VMX Deck — All-in-one prerequisite bootstrapper, unified CMake builder, and keyboard TUI workbench.",
        epilog=(
            "Examples:\n"
            "  python3 vmxdeck.py                         # Open unified TUI workbench (checks missing prereqs first)\n"
            "  python3 vmxdeck.py --check                 # Print prerequisite table and exit\n"
            "  python3 vmxdeck.py --build standard        # Build host-debug + firmware-debug and exit\n"
            "  python3 vmxdeck.py --run docs              # Build Doxygen HTML directly (independent of C++ builds)\n"
            "  python3 vmxdeck.py --run e2e               # Run headless 10-check full-ELF Renode E2E suite\n"
            "  python3 vmxdeck.py --run emu-mock          # Launch Renode + SDL2 front panel directly\n"
            "  python3 vmxdeck.py --build apps            # Build the web .wasm and this platform's app SDK preset\n"
            "  python3 vmxdeck.py --run web-mixer         # Serve the phone/tablet web mixer on port 8080 (mock mixer)\n"
            "  python3 vmxdeck.py --run macos-app-open    # Build, sign and open the macOS menu bar app\n"
            "  python3 vmxdeck.py --run windows-app-open  # Build and start the Windows tray app\n"
            "  python3 vmxdeck.py --plain                 # Force plain numbered-menu mode (no alternate-screen TUI)\n"
        ),
    )


def main() -> int:
    return workbench_app().main()


if __name__ == "__main__":
    raise SystemExit(workbench_app().run_cli())
