#!/usr/bin/env python3
"""Packages built VMX Deck binaries into release assets and checks their
third-party license compliance. The Release workflow
(.github/workflows/release.yml) runs this once per platform after building,
and once per deck board for the firmware; it works locally too, on the same
platform as the build.

  python3 tools/release/package.py <platform> [--board <board>] [--out dist]
  python3 tools/release/package.py license-check [--kind <kind>] [--board <board>] ARTIFACT...

Platforms and what each needs built first (CMake presets):

  macos           macos-app, host-release  VMX-Deck-<v>-macos.dmg, vmxdeck-server-<v>-macos-arm64.zip
  windows         windows-app, host-release  VMX-Deck-<v>-windows-x64-setup.exe (Inno Setup),
                                           VMX-Deck-<v>-windows-x64.zip (portable),
                                           vmxdeck-server-<v>-windows-x64.zip
  linux           host-release             vmxdeck-server-<v>-linux-x64.tar.gz
  firmware        the board's release preset (with EMBR_BOOT_TOOL), one board per run
                  (--board, default stm32f411ce_blackpill); <tag> is the board's
                  release tag (RELEASE_TAGS, as src/host_service/BoardCatalog.cpp has it):
                    vmxdeck-firmware-<v>-<tag>.embr (signed, for updates through the
                      bootloader),
                    vmxdeck-firmware-<v>-<tag>-full.hex / .uf2 / .bin (the bootloader and
                      that package installed: Intel HEX for the one-time SWD install on
                      STM32, UF2 for BOOTSEL on RP2350, a whole-flash image for esptool
                      on ESP32),
                    vmxdeck-firmware-<v>-<tag>.elf (the app, linked in the slot, for its
                      symbols),
                    vmxdeck-firmware-<v>-<tag>-licenses.zip
  firmware-check  every board's firmware assets in --out (the Release workflow
                  gathers them there): refuses a missing one, or an .embr made for
                  another board
  macos-licenses  macos-app + $VMXDECK_FIRMWARE_DIR -> VMX Deck.app/Contents/Resources/Licenses
  web-licenses    Emscripten -> staged licenses/emscripten/ for host jobs without Emscripten
  sbom            every download in --out -> vmxdeck-<v>.spdx.json (components.py)
  license-check   inspects finished release artifacts (or an unpacked directory with --kind)
                  for missing libraries, empty files, bare link stubs, and THIRD_PARTY_NOTICES.md

Host builds must embed the web client's .wasm (the web mixer); packaging
refuses one that doesn't. The apps carry the deck firmware and offer it to
older decks: with $VMXDECK_FIRMWARE_DIR (the gathered firmware assets), every
board's .embr goes in the app's firmware/ folder (AppCore::setFirmwareDirectory
picks a deck's package by the board ID in its header), and packaging first
checks every board's package is there and made for its board. With
$VMXDECK_FIRMWARE_PACKAGE (one .embr; the release uses the Black Pill's), the
apps also carry it as client.embr, the fallback older app builds and
single-board local builds use. macOS bundles both (and Resources/Licenses/) at
build time (tools/macos/bundle_app.sh), and packaging checks they are there.
The version comes from project() in CMakeLists.txt. Signing is not done here:
the macOS app is signed when it is bundled (tools/macos/bundle_app.sh, with
$VMXDECK_SIGN_IDENTITY), and the workflow signs Windows files when its signing
secrets are set (see docs/topics/releasing.md).
"""

from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import zipfile
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/firmware"))
import full_image  # noqa: E402

sys.path.insert(0, str(Path(__file__).resolve().parent))
import components  # noqa: E402

REPO = Path(__file__).resolve().parents[2]
BUILD = REPO / "build"
NOTICES_DIR = Path(__file__).resolve().parent / "notices"
LICENSE_FILES = ("LICENSE", "THIRD_PARTY_NOTICES.md")

#: Every deck board a release ships firmware for, in release order: the CMake
#: board name -> its release tag (BoardCatalog.cpp's releaseTag; the apps'
#: Other Versions list picks a deck's assets by it), from tools/board/boards.py.
RELEASE_TAGS: dict[str, str] = {b.name: b.release_tag for b in full_image.boards.BOARDS}
TAG_TO_BOARD: dict[str, str] = {tag: board for board, tag in RELEASE_TAGS.items()}
DEFAULT_BOARD = full_image.boards.DEFAULT_BOARD
#: Where a package's header keeps its board ID ("EMFW", then u16 version, u16 size).
PACKAGE_MAGIC = b"EMFW"
PACKAGE_BOARD_ID_OFFSET = 8

# Fetched sources that are build tools or test-only (or collected via a narrower
# runtime-notice extractor such as xpack_riscv_gcc), not copied wholesale.
NOT_SHIPPED = {
    "googletest",
    "stm32-cmake",
    "ninja",
    "ftxui",
    "sdl2",
    "sdl2_prebuilt",
    "picotool",
    "xpack_riscv_gcc",
}
LICENSE_NAME = re.compile(r"^(licen[cs]e|copying|notice)([._-].*)?$", re.I)

# Single source of truth for required license directories per artifact kind and board.
HOST_LIBRARIES: tuple[str, ...] = (
    "asio",
    "cli11",
    "crow",
    "embr",
    "emscripten",
    "fmt",
    "monocypher",
    "vmx",
)

#: What the desktop apps link. The other two are the server's.
APP_LIBRARIES: tuple[str, ...] = tuple(lib for lib in HOST_LIBRARIES if lib not in ("cli11", "fmt"))

BOARD_LIBRARIES: dict[str, tuple[str, ...]] = {
    "stm32f411ce_blackpill": (
        "arm_gnu_toolchain",
        "embr",
        "freertos_kernel",
        "monocypher",
        "stm32-cmsis",
        "stm32-cmsis-f4",
        "stm32-hal-f4",
    ),
    "stm32g474ce_weact": (
        "arm_gnu_toolchain",
        "embr",
        "freertos_kernel",
        "monocypher",
        "stm32-cmsis",
        "stm32-cmsis-g4",
        "stm32-hal-g4",
    ),
    "rp2350_pico2_arm": (
        "arm_gnu_toolchain",
        "embr",
        "freertos_kernel",
        "monocypher",
        "pico_sdk",
    ),
    "rp2350_pico2_riscv": (
        "embr",
        "freertos_kernel",
        "monocypher",
        "newlib",
        "pico_sdk",
    ),
    "esp32p4_pico": (
        "embr",
        "esp-idf",
        "freertos_kernel",
        "monocypher",
        "newlib",
    ),
    "esp32s3_feather": (
        "embr",
        "esp-idf",
        "freertos_kernel",
        "monocypher",
        "newlib",
    ),
}

ALL_FIRMWARE_LIBRARIES: tuple[str, ...] = tuple(
    sorted({lib for libs in BOARD_LIBRARIES.values() for lib in libs})
)

WINDOWS_APP_LIBRARIES: tuple[str, ...] = (
    "dotnet",
    "h_notifyicon",
    "system_drawing_common",
    "windows_app_sdk",
)

ARTIFACT_LIBRARIES: dict[str, tuple[str, ...]] = {
    "server": HOST_LIBRARIES,
    "macos": tuple(sorted(set(HOST_LIBRARIES) | set(ALL_FIRMWARE_LIBRARIES))),
    "windows": tuple(sorted(set(HOST_LIBRARIES) | set(ALL_FIRMWARE_LIBRARIES) | set(WINDOWS_APP_LIBRARIES))),
    **{f"firmware:{board}": libs for board, libs in BOARD_LIBRARIES.items()},
}

# Expected case-insensitive tokens in THIRD_PARTY_NOTICES.md for each shipped library.
LIBRARY_NOTICE_PATTERNS: dict[str, tuple[str, ...]] = {
    "arm_gnu_toolchain": ("arm gnu toolchain",),
    "asio": ("asio",),
    "cli11": ("cli11",),
    "crow": ("crow", "tinysha1", "http-parser"),
    "dotnet": (".net runtime",),
    "embr": ("embr",),
    "emscripten": ("emscripten", "musl", "compiler-rt"),
    "esp-idf": ("esp-idf",),
    "fmt": ("{fmt}",),
    "freertos_kernel": ("freertos kernel",),
    "h_notifyicon": ("h.notifyicon",),
    "monocypher": ("monocypher",),
    "newlib": ("newlib",),
    "pico_sdk": ("pico sdk",),
    "stm32-cmsis": ("cmsis",),
    "stm32-cmsis-f4": ("stm32cubef4", "cmsis"),
    "stm32-cmsis-g4": ("stm32cubeg4", "cmsis"),
    "stm32-hal-f4": ("stm32cubef4",),
    "stm32-hal-g4": ("stm32cubeg4",),
    "system_drawing_common": ("system.drawing.common",),
    "vmx": ("vmx",),
    "nuget": ("microsoft.web.webview2", "microsoft.windows.ai.machinelearning", "microsoft.windows.sdk.net.ref"),
    "windows_app_sdk": ("microsoft.windowsappsdk", "microsoft software license terms"),
}

_FULL_LICENSE_PHRASES = (
    "permission is hereby granted",
    "permission to use, copy, modify",
    "redistribution and use in source and binary forms",
    "without warranty of any kind",
    "provided \"as is\"",
    "provided 'as is'",
    "provided as is",
    "terms and conditions for use, reproduction, and distribution",
    "microsoft software license terms",
    "gnu general public license",
    "boost software license",
    "creative commons",
    "grant of copyright license",
    "in no event shall",
)

_URL_RE = re.compile(r"https?://\S+", re.I)


def expected_libraries(kind: str, board: str | None = None) -> tuple[str, ...]:
    """Return the required license directory names for @p kind (and @p board)."""
    if kind == "firmware":
        if not board or board not in BOARD_LIBRARIES:
            raise ValueError(f"Unknown or missing board for firmware kind: {board!r}")
        return ARTIFACT_LIBRARIES[f"firmware:{board}"]
    if kind in ARTIFACT_LIBRARIES:
        return ARTIFACT_LIBRARIES[kind]
    raise ValueError(f"Unknown artifact kind: {kind!r}")


def project_version() -> str:
    text = (REPO / "CMakeLists.txt").read_text(encoding="utf-8")
    match = re.search(r"project\(\s*vmx-deck\s+VERSION\s+([0-9.]+)", text)
    if not match:
        sys.exit("CMakeLists.txt: no project(vmx-deck VERSION ...)")
    return match.group(1)


def find(preset: str, rel_dir: str, name: str) -> Path:
    base = BUILD / preset / rel_dir
    for folder in (base, base / "Release", base / "RelWithDebInfo"):
        if (folder / name).exists():
            return folder / name
    sys.exit(f"{name} not found under {base}: build the {preset} preset first")


def require_web_client(preset: str) -> None:
    """Refuses a host build without the web client's .wasm embedded: the web
    mixer page would only say how to add it."""
    data = BUILD / preset / "src/web_assets/generated/web_assets_data.inc"
    if not data.is_file() or '.pPath = "/vmxdeck_web_client.wasm"' not in data.read_text(encoding="utf-8"):
        sys.exit(f"{preset}: built without the web client's .wasm (see src/web_assets/CMakeLists.txt); "
                 "build the web preset or install Emscripten, then rebuild")


def _read_cmake_cache(preset: str) -> dict[str, str]:
    """Read key=value entries from build/<preset>/CMakeCache.txt (or inner ninja/)."""
    entries: dict[str, str] = {}
    for cache_path in (BUILD / preset / "CMakeCache.txt", BUILD / preset / "ninja" / "CMakeCache.txt"):
        if not cache_path.is_file():
            continue
        for line in cache_path.read_text(encoding="utf-8", errors="replace").splitlines():
            if not line or line.startswith(("#", "//")):
                continue
            if ":" in line and "=" in line:
                key_type, val = line.split("=", 1)
                key = key_type.split(":", 1)[0]
                entries[key] = val
        break
    return entries


def _copy_if_different_or_new(src: Path, dst: Path) -> None:
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dst)


def _merge_licenses_tree(src_licenses: Path, dst_licenses: Path) -> None:
    """Merge a licenses/<lib>/... tree into @p dst_licenses, deduplicating."""
    if not src_licenses.is_dir():
        return
    for path in sorted(src_licenses.rglob("*")):
        if not path.is_file():
            continue
        rel = path.relative_to(src_licenses)
        target = dst_licenses / rel
        if target.exists():
            continue
        _copy_if_different_or_new(path, target)


def _extract_tinysha1_notice(tinysha1_hpp: Path) -> str | None:
    """Extract TinySHA1's leading ISC license comment from TinySHA1.hpp."""
    if not tinysha1_hpp.is_file():
        return None
    text = tinysha1_hpp.read_text(encoding="utf-8", errors="replace")
    match = re.match(r"\s*/\*(.*?)\*/", text, re.DOTALL)
    if not match:
        return None
    lines = []
    for raw in match.group(1).splitlines():
        cleaned = re.sub(r"^\s*\*\s?", "", raw)
        lines.append(cleaned.rstrip())
    body = "\n".join(lines).strip()
    if "SAURAV MOHAPATRA" not in body or "Permission to use" not in body:
        return None
    return body + "\n"


def _copy_crow_extra_notices(crow_src: Path, target_dir: Path) -> None:
    """Add TinySHA1 (ISC) and http-parser (MIT) notices alongside Crow's LICENSE."""
    tinysha1 = _extract_tinysha1_notice(crow_src / "include" / "crow" / "TinySHA1.hpp")
    if not tinysha1:
        sys.exit(f"crow: TinySHA1 ISC license header not found in {crow_src / 'include/crow/TinySHA1.hpp'}")
    target_dir.mkdir(parents=True, exist_ok=True)
    (target_dir / "TinySHA1-LICENSE.txt").write_text(tinysha1, encoding="utf-8")

    http_parser_hdr = crow_src / "include" / "crow" / "http_parser_merged.h"
    if not http_parser_hdr.is_file():
        sys.exit(f"crow: missing {http_parser_hdr}")
    http_parser_notice = NOTICES_DIR / "crow" / "http_parser-LICENSE.txt"
    if not http_parser_notice.is_file():
        sys.exit(f"crow: missing committed http-parser notice at {http_parser_notice}")
    _copy_if_different_or_new(http_parser_notice, target_dir / "http_parser-LICENSE.txt")


def _copy_stm32_hal_g4_full_license(hal_g4_src: Path, target_dir: Path) -> None:
    """Copy ST's full BSD-3-Clause text alongside upstream's link-only License.md."""
    upstream_md = hal_g4_src / "License.md"
    if not upstream_md.is_file():
        sys.exit(f"stm32-hal-g4: missing {upstream_md}")
    if "STMicroelectronics" not in upstream_md.read_text(encoding="utf-8", errors="replace"):
        sys.exit(f"stm32-hal-g4: unexpected contents in {upstream_md}")
    full_bsd = NOTICES_DIR / "stm32-hal-g4" / "LICENSE-BSD-3-Clause.txt"
    if not full_bsd.is_file():
        sys.exit(f"stm32-hal-g4: missing committed BSD-3-Clause text at {full_bsd}")
    _copy_if_different_or_new(full_bsd, target_dir / full_bsd.name)


def _locate_embr_dir(presets: tuple[str, ...]) -> Path:
    candidates: list[Path] = []
    for var in ("VMXDECK_EMBR_SOURCE_DIR", "EMBR_SOURCE_DIR"):
        if os.environ.get(var):
            candidates.append(Path(os.environ[var]))
    for preset in presets:
        cache = _read_cmake_cache(preset)
        for key in ("FETCHCONTENT_SOURCE_DIR_EMBR", "embr_SOURCE_DIR"):
            if cache.get(key):
                candidates.append(Path(cache[key]))
    candidates.append(REPO / ".embr" / "src")
    for cand in candidates:
        if (cand / "LICENSE").is_file():
            return cand
    sys.exit("embr: LICENSE not found (checked VMXDECK_EMBR_SOURCE_DIR, EMBR_SOURCE_DIR, .embr/src)")


def _collect_embr(folder: Path, presets: tuple[str, ...]) -> None:
    embr_dir = _locate_embr_dir(presets)
    for item in sorted(embr_dir.iterdir()):
        if item.is_file() and LICENSE_NAME.match(item.name):
            _copy_if_different_or_new(item, folder / "licenses" / "embr" / item.name)


def _locate_espidf_dir(presets: tuple[str, ...]) -> Path:
    candidates: list[Path] = []
    for preset in presets:
        cache = _read_cmake_cache(preset)
        if cache.get("IDF_PATH"):
            candidates.append(Path(cache["IDF_PATH"]))
    if os.environ.get("IDF_PATH"):
        candidates.append(Path(os.environ["IDF_PATH"]))
    candidates.append(REPO / ".espidf" / "esp-idf")
    for cand in candidates:
        if cand.is_dir():
            return cand
    sys.exit("esp-idf: ESP-IDF directory not found (checked IDF_PATH and .espidf/esp-idf)")


def _collect_espidf(folder: Path, presets: tuple[str, ...]) -> None:
    idf_dir = _locate_espidf_dir(presets)
    required = (
        ("esp-idf", idf_dir / "LICENSE", "LICENSE"),
        ("freertos_kernel", idf_dir / "components" / "freertos" / "FreeRTOS-Kernel" / "LICENSE.md", "LICENSE.md"),
        ("newlib", idf_dir / "components" / "newlib" / "COPYING.NEWLIB", "COPYING.NEWLIB"),
    )
    for library, src_path, dst_name in required:
        if not src_path.is_file():
            sys.exit(f"{library}: missing required ESP-IDF license file {src_path}")
        _copy_if_different_or_new(src_path, folder / "licenses" / library / dst_name)


def _locate_riscv_toolchain_root(presets: tuple[str, ...]) -> Path | None:
    candidates: list[Path] = []
    for preset in presets:
        dep = BUILD / preset / "_deps" / "xpack_riscv_gcc-src"
        if dep.is_dir():
            candidates.append(dep)
        cache = _read_cmake_cache(preset)
        if cache.get("EMBR_RISCV_TOOLCHAIN_PATH"):
            candidates.append(Path(cache["EMBR_RISCV_TOOLCHAIN_PATH"]))
    if os.environ.get("EMBR_RISCV_TOOLCHAIN_PATH"):
        candidates.append(Path(os.environ["EMBR_RISCV_TOOLCHAIN_PATH"]))
    local_tools = REPO / ".tools" / "riscv-gcc"
    if local_tools.is_dir():
        candidates.append(local_tools)
    for exe in ("riscv32-unknown-elf-gcc", "riscv-none-elf-gcc"):
        found = shutil.which(exe)
        if found:
            candidates.append(Path(found).resolve().parent.parent)
    for cand in candidates:
        if cand.is_dir():
            return cand
    return None


def _collect_riscv_newlib(folder: Path, presets: tuple[str, ...]) -> None:
    root = _locate_riscv_toolchain_root(presets)
    if not root:
        sys.exit("newlib: RISC-V toolchain not found (checked _deps/xpack_riscv_gcc-src, EMBR_RISCV_TOOLCHAIN_PATH, PATH)")
    dst = folder / "licenses" / "newlib"
    copied = 0
    # xPack layout: distro-info/licenses/newlib-*/ and gcc-*/
    for newlib_dir in sorted((root / "distro-info" / "licenses").glob("newlib*")):
        for fname in ("COPYING.NEWLIB", "COPYING.LIBGLOSS"):
            src = newlib_dir / fname
            if src.is_file():
                _copy_if_different_or_new(src, dst / fname)
                copied += 1
    for gcc_dir in sorted((root / "distro-info" / "licenses").glob("gcc*")):
        for fname in ("COPYING.RUNTIME", "COPYING3", "COPYING3.LIB"):
            src = gcc_dir / fname
            if src.is_file():
                _copy_if_different_or_new(src, dst / f"GCC-{fname}")
                copied += 1
    if copied == 0:
        # Fallback for non-xPack / system toolchains.
        for pattern in ("COPYING.NEWLIB", "COPYING.RUNTIME", "license.txt", "share/**/COPYING.NEWLIB", "share/**/COPYING*"):
            for src in sorted(root.glob(pattern)):
                if src.is_file():
                    _copy_if_different_or_new(src, dst / src.name)
                    copied += 1
    if copied == 0:
        sys.exit(f"newlib: no newlib/toolchain license files found under {root}")


def _locate_arm_toolchain_license(presets: tuple[str, ...]) -> Path | None:
    candidates: list[Path] = []
    for preset in presets:
        dep = BUILD / preset / "_deps" / "arm_gnu_toolchain-src"
        if dep.is_dir():
            candidates.append(dep)
        cache = _read_cmake_cache(preset)
        for key in ("STM32_TOOLCHAIN_PATH", "EMBR_ARM_TOOLCHAIN_PATH"):
            if cache.get(key):
                candidates.append(Path(cache[key]))
    for var in ("STM32_TOOLCHAIN_PATH", "EMBR_ARM_TOOLCHAIN_PATH"):
        if os.environ.get(var):
            candidates.append(Path(os.environ[var]))
    for cand in candidates:
        for rel in ("license.txt", "LICENSE.txt", "share/doc/gcc-arm-none-eabi/license.txt"):
            p = cand / rel
            if p.is_file():
                return p
    return None


def _locate_emscripten_root(presets: tuple[str, ...]) -> Path | None:
    candidates: list[Path] = []
    if os.environ.get("EMSCRIPTEN_ROOT"):
        candidates.append(Path(os.environ["EMSCRIPTEN_ROOT"]))
    for preset in presets:
        cache = _read_cmake_cache(preset)
        if cache.get("EMSCRIPTEN_ROOT"):
            candidates.append(Path(cache["EMSCRIPTEN_ROOT"]))
    if os.environ.get("EMSDK"):
        candidates.append(Path(os.environ["EMSDK"]) / "upstream" / "emscripten")
    em_config = shutil.which("em-config")
    if em_config:
        res = subprocess.run([em_config, "EMSCRIPTEN_ROOT"], capture_output=True, text=True)
        if res.returncode == 0 and res.stdout.strip():
            candidates.append(Path(res.stdout.strip()))
    candidates.append(REPO / ".emsdk" / "upstream" / "emscripten")
    for cand in candidates:
        if (cand / "LICENSE").is_file():
            return cand
    return None


def _collect_emscripten(folder: Path, presets: tuple[str, ...]) -> None:
    dst = folder / "licenses" / "emscripten"
    staged_candidates = [
        Path(os.environ["VMXDECK_WEB_LICENSES_DIR"]) if os.environ.get("VMXDECK_WEB_LICENSES_DIR") else None,
        BUILD / "web" / "licenses" / "emscripten",
    ]
    for staged in staged_candidates:
        if staged and staged.is_dir() and any(staged.iterdir()):
            for path in sorted(staged.rglob("*")):
                if path.is_file():
                    _copy_if_different_or_new(path, dst / path.relative_to(staged))
            return

    em_root = _locate_emscripten_root(presets)
    if not em_root:
        sys.exit("emscripten: Emscripten installation or staged web licenses not found "
                 "(checked VMXDECK_WEB_LICENSES_DIR, build/web/licenses/emscripten, EMSCRIPTEN_ROOT, EMSDK, em-config, .emsdk)")
    files = (
        (em_root / "LICENSE", "LICENSE"),
        (em_root / "system" / "lib" / "libc" / "musl" / "COPYRIGHT", "musl-COPYRIGHT"),
        (em_root / "system" / "lib" / "compiler-rt" / "LICENSE.TXT", "compiler-rt-LICENSE.TXT"),
        (em_root / "emscripten-version.txt", "emscripten-version.txt"),
    )
    for src, dst_name in files:
        if not src.is_file():
            sys.exit(f"emscripten: missing required license file {src}")
        _copy_if_different_or_new(src, dst / dst_name)


def _windows_nuget_roots_and_versions() -> tuple[list[Path], dict[str, str]]:
    """Return NuGet package cache directories and restored package versions."""
    roots: list[Path] = []
    versions: dict[str, str] = {}

    for env_var in ("VMXDECK_NUGET_PACKAGES", "NUGET_PACKAGES"):
        if os.environ.get(env_var):
            roots.append(Path(os.environ[env_var]))

    assets_candidates = sorted((REPO / "apps" / "windows" / "VmxDeckMixer" / "obj").rglob("project.assets.json"))
    for assets_path in assets_candidates:
        try:
            data = json.loads(assets_path.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            continue
        for folder in data.get("packageFolders", {}):
            roots.append(Path(folder))
        for lib_key in data.get("libraries", {}):
            if "/" in lib_key:
                pkg_id, ver = lib_key.split("/", 1)
                versions.setdefault(pkg_id.lower(), ver)

    deps_candidates = [
        BUILD / "windows-app" / "VmxDeckMixer" / "VmxDeckMixer.deps.json",
        REPO / "apps" / "windows" / "VmxDeckMixer" / "bin" / "x64" / "Release" / "VmxDeckMixer.deps.json",
    ]
    for deps_path in deps_candidates:
        if not deps_path.is_file():
            continue
        try:
            data = json.loads(deps_path.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            continue
        for target_libs in data.get("targets", {}).values():
            for lib_key in target_libs:
                if "/" in lib_key:
                    pkg_id, ver = lib_key.split("/", 1)
                    if pkg_id.lower().startswith("runtimepack."):
                        pkg_id = pkg_id[len("runtimepack.") :]
                    versions.setdefault(pkg_id.lower(), ver)

    csproj = REPO / "apps" / "windows" / "VmxDeckMixer" / "VmxDeckMixer.csproj"
    if csproj.is_file():
        for match in re.finditer(r'<PackageReference\s+Include="([^"]+)"\s+Version="([^"]+)"', csproj.read_text(encoding="utf-8")):
            versions.setdefault(match.group(1).lower(), match.group(2))

    default_nuget = Path.home() / ".nuget" / "packages"
    if default_nuget not in roots:
        roots.append(default_nuget)

    dedup_roots: list[Path] = []
    for root in roots:
        if root.is_dir() and root not in dedup_roots:
            dedup_roots.append(root)
    return dedup_roots, versions


def shipped_nuget_packages(deps_json: str) -> dict[str, str]:
    """{package: version} of the packages whose files an app ships, from the
    list .NET writes beside it (<app>.deps.json)."""
    deps = json.loads(deps_json)
    # The rest are our own projects, and single files out of a package.
    kinds = {key: entry["type"] for key, entry in deps["libraries"].items()}
    packages: dict[str, str] = {}
    for target in deps["targets"].values():
        for key, entry in target.items():
            ships = any(entry.get(kind) for kind in ("runtime", "native", "resources"))
            if ships and kinds[key] in ("package", "runtimepack"):
                name, version = key.split("/", 1)
                packages[name.removeprefix("runtimepack.")] = version
    return packages


def _windows_app_packages() -> dict[str, str]:
    path = BUILD / "windows-app" / "VmxDeckMixer" / "VmxDeckMixer.deps.json"
    if not path.is_file():
        sys.exit(f"{path}: not found, so the packages the app ships are unknown")
    return shipped_nuget_packages(path.read_text(encoding="utf-8"))


def _nuget_license(package_dir: Path) -> tuple[str, str]:
    """(SPDX licence, authors) a package declares. A licence it only has as a
    file gets the name LicenseRef-NuGet-<package>."""
    nuspecs = sorted(package_dir.glob("*.nuspec"))
    text = nuspecs[0].read_text(encoding="utf-8-sig", errors="replace") if nuspecs else ""
    authors = re.search(r"<authors>([^<]+)</authors>", text)
    expression = re.search(r'<license type="expression">([^<]+)</license>', text)
    if expression:
        licence = expression[1].strip()
    elif "Redistributions in binary form must reproduce" in "".join(
        p.read_text(encoding="utf-8", errors="replace") for p in package_dir.glob("LICENSE*")
    ):
        licence = "BSD-3-Clause"
    else:
        licence = f"LicenseRef-NuGet-{package_dir.parent.name}"
    return licence, authors[1].strip() if authors else ""


def _collect_nuget_packages(folder: Path) -> None:
    """The licence of every package the Windows app ships, in licenses/nuget/<package>/."""
    roots, _ = _windows_nuget_roots_and_versions()
    for name, version in sorted(_windows_app_packages().items()):
        source = _find_nuget_package_dir(roots, name, version)
        if source is None or source.name != version:
            sys.exit(f"{name} {version}: not found in the NuGet package cache")
        target = folder / "licenses" / "nuget" / name.lower()
        texts = [p for p in sorted(source.iterdir()) if p.is_file()
                 and (LICENSE_NAME.match(p.name) or re.search(r"third-?party-?notices", p.name, re.I))]
        for text in texts:
            _copy_if_different_or_new(text, target / text.name)
        licence, authors = _nuget_license(source)
        if any(LICENSE_NAME.match(p.name) for p in texts):
            continue
        # The package has no licence file of its own.
        if licence == "MIT" and authors.lower() == "havendv":
            fallback = NOTICES_DIR / "h_notifyicon" / "LICENSE.md"
        elif licence == "MIT" and authors == "Microsoft":
            runtime = _find_nuget_package_dir(roots, "microsoft.netcore.app.runtime.win-x64", None)
            fallback = runtime / "LICENSE.TXT" if runtime else Path()
        elif name.lower() == "microsoft.windows.sdk.net.ref":
            fallback = NOTICES_DIR / "windows_sdk" / "NOTICE.txt"
        else:
            sys.exit(f"{name} {version}: no licence text in the package, and none known for it")
        if not fallback.is_file():
            sys.exit(f"{name} {version}: {fallback} not found")
        _copy_if_different_or_new(fallback, target / fallback.name)


def _find_nuget_package_dir(roots: list[Path], pkg_id: str, preferred_version: str | None) -> Path | None:
    pkg_lower = pkg_id.lower()
    for root in roots:
        pkg_root = root / pkg_lower
        if not pkg_root.is_dir():
            continue
        if preferred_version and (pkg_root / preferred_version).is_dir():
            return pkg_root / preferred_version
        ver_dirs = sorted([d for d in pkg_root.iterdir() if d.is_dir()])
        if ver_dirs:
            return ver_dirs[-1]
    return None


def _collect_windows_packages(folder: Path) -> None:
    """Collect .NET runtime, WindowsAppSDK, H.NotifyIcon, and System.Drawing.Common licenses."""
    roots, versions = _windows_nuget_roots_and_versions()

    # 1. Microsoft.WindowsAppSDK (proprietary Microsoft Software License Terms)
    wasdk_dir = _find_nuget_package_dir(roots, "microsoft.windowsappsdk", versions.get("microsoft.windowsappsdk"))
    if not wasdk_dir:
        sys.exit("windows_app_sdk: Microsoft.WindowsAppSDK not found in NuGet package cache")
    copied = 0
    for item in sorted(wasdk_dir.iterdir()):
        if item.is_file() and LICENSE_NAME.match(item.name):
            _copy_if_different_or_new(item, folder / "licenses" / "windows_app_sdk" / item.name)
            copied += 1
    if copied == 0:
        sys.exit(f"windows_app_sdk: no license/notice files found in {wasdk_dir}")

    # 2. System.Drawing.Common (MIT)
    sysdraw_dir = _find_nuget_package_dir(roots, "system.drawing.common", versions.get("system.drawing.common"))
    if not sysdraw_dir:
        sys.exit("system_drawing_common: System.Drawing.Common not found in NuGet package cache")
    copied = 0
    for item in sorted(sysdraw_dir.iterdir()):
        if item.is_file() and (LICENSE_NAME.match(item.name) or "third-party-notices" in item.name.lower()):
            _copy_if_different_or_new(item, folder / "licenses" / "system_drawing_common" / item.name)
            copied += 1
    if copied == 0:
        sys.exit(f"system_drawing_common: no license files found in {sysdraw_dir}")

    # 3. .NET 10 runtime (MIT)
    dotnet_dir = _find_nuget_package_dir(
        roots, "microsoft.netcore.app.runtime.win-x64", versions.get("microsoft.netcore.app.runtime.win-x64")
    )
    copied = 0
    if dotnet_dir:
        for item in sorted(dotnet_dir.iterdir()):
            if item.is_file() and (LICENSE_NAME.match(item.name) or "third-party-notices" in item.name.lower()):
                _copy_if_different_or_new(item, folder / "licenses" / "dotnet" / item.name)
                copied += 1
    if copied == 0:
        dotnet_roots: list[Path] = []
        if os.environ.get("DOTNET_ROOT"):
            dotnet_roots.append(Path(os.environ["DOTNET_ROOT"]))
        dotnet_exe = shutil.which("dotnet")
        if dotnet_exe:
            dotnet_roots.append(Path(dotnet_exe).resolve().parent)
        for droot in dotnet_roots:
            for item in sorted(droot.iterdir()) if droot.is_dir() else ():
                if item.is_file() and (LICENSE_NAME.match(item.name) or "thirdpartynotices" in item.name.lower()):
                    _copy_if_different_or_new(item, folder / "licenses" / "dotnet" / item.name)
                    copied += 1
            if copied:
                break
    if copied == 0:
        sys.exit("dotnet: .NET runtime license files not found in NuGet cache or DOTNET_ROOT")

    # 4. H.NotifyIcon.WinUI (MIT)
    hnotify_dir = _find_nuget_package_dir(roots, "h.notifyicon.winui", versions.get("h.notifyicon.winui"))
    if not hnotify_dir:
        hnotify_dir = _find_nuget_package_dir(roots, "h.notifyicon", versions.get("h.notifyicon"))
    if not hnotify_dir:
        sys.exit("h_notifyicon: H.NotifyIcon.WinUI not found in NuGet package cache")
    copied = 0
    for item in sorted(hnotify_dir.iterdir()):
        if item.is_file() and LICENSE_NAME.match(item.name):
            _copy_if_different_or_new(item, folder / "licenses" / "h_notifyicon" / item.name)
            copied += 1
    if copied == 0:
        nuspecs = sorted(hnotify_dir.glob("*.nuspec"))
        if not nuspecs or "<license" not in nuspecs[0].read_text(encoding="utf-8", errors="replace").lower():
            sys.exit(f"h_notifyicon: no license file or nuspec license metadata found in {hnotify_dir}")
        nuspec_text = nuspecs[0].read_text(encoding="utf-8", errors="replace")
        if not re.search(r"<license[^>]*>MIT</license>", nuspec_text, re.I):
            sys.exit(f"h_notifyicon: expected MIT license expression in {nuspecs[0]}")
        fallback = NOTICES_DIR / "h_notifyicon" / "LICENSE.md"
        if not fallback.is_file():
            sys.exit(f"h_notifyicon: missing committed notice at {fallback}")
        _copy_if_different_or_new(fallback, folder / "licenses" / "h_notifyicon" / fallback.name)


def _merge_firmware_license_zips(folder: Path, firmware_folder: Path, version: str | None = None) -> None:
    """Merge every board's *-licenses.zip from @p firmware_folder into @p folder/licenses."""
    missing: list[str] = []
    zips: list[Path] = []
    for board, tag in RELEASE_TAGS.items():
        if version:
            cand = firmware_folder / f"vmxdeck-firmware-{version}-{tag}-licenses.zip"
            matches = [cand] if cand.is_file() else []
        else:
            matches = sorted(firmware_folder.glob(f"vmxdeck-firmware-*-{tag}-licenses.zip"))
        if not matches:
            missing.append(f"{board} ({tag})")
        else:
            zips.append(matches[-1])
    if missing:
        sys.exit(f"{firmware_folder}: missing firmware license archives for: {', '.join(missing)}")

    dst_licenses = folder / "licenses"
    dst_licenses.mkdir(parents=True, exist_ok=True)
    for zip_path in zips:
        with zipfile.ZipFile(zip_path) as archive:
            names = [n for n in archive.namelist() if not n.endswith("/") and not n.startswith("__MACOSX/")]
            prefix = _archive_root_prefix(names)
            lic_prefix = f"{prefix}licenses/"
            found_any = False
            for name in names:
                if not name.startswith(lic_prefix):
                    continue
                rel = name[len(lic_prefix) :]
                if not rel or ".." in Path(rel).parts:
                    continue
                found_any = True
                target = dst_licenses / rel
                if target.exists():
                    continue
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(archive.read(name))
            if not found_any:
                sys.exit(f"{zip_path}: contains no licenses/ directory")


def _preset_dep_dirs(preset: str) -> dict[str, Path]:
    """Return {library: source_dir} for a built preset's fetched dependencies."""
    deps: dict[str, Path] = {}
    deps_dir = BUILD / preset / "_deps"
    if deps_dir.is_dir():
        for src in sorted(deps_dir.glob("*-src")):
            if src.is_dir():
                deps[src.name[: -len("-src")]] = src
    cache = _read_cmake_cache(preset)
    for key, val in cache.items():
        if key.startswith("FETCHCONTENT_SOURCE_DIR_") and val:
            lib = key[len("FETCHCONTENT_SOURCE_DIR_") :].lower()
            p = Path(val)
            if p.is_dir() and lib not in deps:
                deps[lib] = p
    return deps


def recorded_libraries(kind: str, board: str | None = None) -> tuple[str, ...]:
    """The libraries an artifact's own record has to name. The apps' firmware
    comes with records of its own."""
    if kind == "macos":
        return APP_LIBRARIES
    if kind == "windows":
        return tuple(sorted(set(APP_LIBRARIES) | set(WINDOWS_APP_LIBRARIES)))
    return expected_libraries(kind, board)


def component_record(
    folder: Path, presets: tuple[str, ...], deps: dict[str, Path], kind: str | None, board: str | None
) -> components.Record:
    """The version of every library built into an artifact, from its sources."""
    record: components.Record = {lib: components.source_version(src) for lib, src in deps.items()}
    record["embr"] = components.source_version(_locate_embr_dir(presets))
    if kind in ("macos", "windows"):
        record = {lib: found for lib, found in record.items() if lib not in HOST_LIBRARIES or lib in APP_LIBRARIES}
    if kind in ("server", "macos", "windows"):
        stamp = folder / "licenses" / "emscripten" / "emscripten-version.txt"
        record["emscripten"] = {"version": stamp.read_text(encoding="utf-8").strip().strip('"')} if stamp.is_file() else {}
    if kind == "windows":
        record.update(_windows_package_versions())
    if kind in ("server", "windows") and sys.platform == "win32":
        record["msvc_runtime"] = {"version": msvc_runtime_dlls()[0].parents[2].name}
    if kind == "firmware" and board:
        if full_image.is_esp_board(board):
            idf = components.espidf_version(_locate_espidf_dir(presets))
            record["esp-idf"] = idf
            for lib in ("freertos_kernel", "newlib"):
                record[lib] = {"version": f"esp-idf-{idf.get('version', '')}", "inside": "ESP-IDF"} if idf else {}
        else:
            compiler = next((c for c in (_compiler(preset) for preset in presets) if c), "")
            runtime = "newlib" if "newlib" in expected_libraries("firmware", board) else "arm_gnu_toolchain"
            record[runtime] = components.gcc_version(compiler)
    return record


def _compiler(preset: str) -> str:
    """The C compiler @p preset was built with."""
    for found in sorted((BUILD / preset / "CMakeFiles").glob("*/CMakeCCompiler.cmake")):
        match = re.search(r'set\(CMAKE_C_COMPILER "([^"]+)"\)', found.read_text(encoding="utf-8"))
        if match:
            return match[1]
    return ""


def _windows_package_versions() -> components.Record:
    """The restored version of each NuGet package the Windows app ships."""
    roots, versions = _windows_nuget_roots_and_versions()
    record: components.Record = {}
    for lib in WINDOWS_APP_LIBRARIES:
        package = components.LIBRARIES[lib].nuget.lower()
        found = _find_nuget_package_dir(roots, package, versions.get(package))
        version = versions.get(package) or (found.name if found else "")
        record[lib] = {"version": version} if version else {}
    named = {components.LIBRARIES[lib].nuget.lower() for lib in WINDOWS_APP_LIBRARIES}
    for name, version in _windows_app_packages().items():
        source = _find_nuget_package_dir(roots, name, version)
        if name.lower() not in named and source is not None:
            licence, authors = _nuget_license(source)
            record[f"nuget:{name}"] = {"version": version, "license": licence, "supplier": authors}
    return record


def with_licenses(
    folder: Path,
    *presets: str,
    kind: str | None = None,
    board: str | None = None,
    firmware_dir_path: Path | None = None,
    include_windows_packages: bool = False,
) -> None:
    """Copy VMX Deck's license and notices, plus the full license text of every
    shipped dependency for @p presets / @p kind into @p folder/licenses/."""
    for name in LICENSE_FILES:
        _copy_if_different_or_new(REPO / name, folder / name)

    # 1. Fetched dependencies from CMake _deps/*-src (preserving relative paths, no cap).
    seen_deps: dict[str, Path] = {}
    for preset in presets:
        for library, src in _preset_dep_dirs(preset).items():
            if library in NOT_SHIPPED:
                continue
            seen_deps.setdefault(library, src)
            candidates = sorted(
                {
                    p
                    for p in list(src.iterdir()) + list(src.glob("*/*"))
                    if p.is_file() and ".git" not in p.relative_to(src).parts and LICENSE_NAME.match(p.name)
                }
            )
            for text in candidates:
                rel = text.relative_to(src)
                _copy_if_different_or_new(text, folder / "licenses" / library / rel)
            if library == "crow":
                _copy_crow_extra_notices(src, folder / "licenses" / "crow")
            elif library == "stm32-hal-g4":
                _copy_stm32_hal_g4_full_license(src, folder / "licenses" / "stm32-hal-g4")

    # 2. Embr (checked out into .embr/src, outside _deps).
    _collect_embr(folder, presets)

    # 3. Toolchain / SDK / runtime collectors per kind & board.
    if kind in ("server", "macos", "windows"):
        _collect_emscripten(folder, presets)
    if kind == "firmware" and board:
        if full_image.is_esp_board(board):
            _collect_espidf(folder, presets)
        elif board == "rp2350_pico2_riscv":
            _collect_riscv_newlib(folder, presets)
        elif "arm_gnu_toolchain" in expected_libraries("firmware", board):
            if not (folder / "licenses" / "arm_gnu_toolchain").is_dir():
                lic = _locate_arm_toolchain_license(presets)
                if lic:
                    _copy_if_different_or_new(lic, folder / "licenses" / "arm_gnu_toolchain" / lic.name)
    if kind in ("macos", "windows") and firmware_dir_path is not None:
        _merge_firmware_license_zips(folder, firmware_dir_path)
    if kind == "windows" or include_windows_packages:
        _collect_windows_packages(folder)
        _collect_nuget_packages(folder)

    # 4. What was built, for the release's SBOM.
    record = component_record(folder, presets, seen_deps, kind, board)
    components.write_record(folder, record)

    # 5. Strict verification against the manifest table when kind is specified.
    if kind is not None:
        problems = check_notices_dir(folder, kind=kind, board=board, label=folder.name)
        problems += components.check_record(folder.name, record, recorded_libraries(kind, board))
        if problems:
            sys.exit("\n".join(problems))


def zip_folder(folder: Path, out: Path, keep_parent: bool) -> None:
    """Zips folder; on macOS with ditto, which keeps bundles' symlinks and
    signatures intact."""
    if sys.platform == "darwin":
        args = ["ditto", "-c", "-k", "--sequesterRsrc"] + (["--keepParent"] if keep_parent else [])
        subprocess.run(args + [str(folder), str(out)], check=True)
        return
    root = folder.parent if keep_parent else folder
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as archive:
        for path in sorted(folder.rglob("*")):
            archive.write(path, path.relative_to(root))


def server_folder(work: Path, exe: Path, version: str, extra: list[Path] | tuple[Path, ...] = ()) -> Path:
    """The server's archive folder: the executable, extra files, licenses."""
    folder = work / f"vmxdeck-server-{version}"
    folder.mkdir()
    shutil.copy2(exe, folder / exe.name)
    for path in extra:
        shutil.copy2(path, folder / path.name)
    with_licenses(folder, "host-release", kind="server")
    return folder


def msvc_runtime_dlls() -> list[Path]:
    """The Visual C++ runtime DLLs, shipped beside the executables (app-local
    deployment) so users need not install the redistributable."""
    vswhere = Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) / "Microsoft Visual Studio/Installer/vswhere.exe"
    result = subprocess.run(
        [str(vswhere), "-latest", "-products", "*", "-find", r"VC\Redist\MSVC\*\x64\Microsoft.VC*.CRT"],
        check=True, capture_output=True, text=True)
    folders = [Path(line) for line in result.stdout.splitlines() if line.strip()]
    if not folders:
        sys.exit("vswhere: no Visual C++ x64 runtime (VC\\Redist\\MSVC\\*\\x64\\Microsoft.VC*.CRT) found")
    return sorted(folders[-1].glob("*.dll"))


def _require_firmware_dir_env(version: str) -> Path:
    value = os.environ.get("VMXDECK_FIRMWARE_DIR")
    if not value:
        sys.exit("VMXDECK_FIRMWARE_DIR is not set: firmware packages and *-licenses.zip are required for desktop apps")
    fw_dir = Path(value)
    if not fw_dir.is_dir():
        sys.exit(f"VMXDECK_FIRMWARE_DIR: no such directory: {fw_dir}")
    board_packages(fw_dir, version)
    return fw_dir


def package_macos_licenses(version: str, out: Path, work: Path) -> None:
    """Populate VMX Deck.app/Contents/Resources/Licenses before code signing."""
    del work
    fw_dir = _require_firmware_dir_env(version)
    out.mkdir(parents=True, exist_ok=True)
    with_licenses(out, "macos-app", kind="macos", firmware_dir_path=fw_dir)


def package_web_licenses(version: str, out: Path, work: Path) -> None:
    """Stage Emscripten's LICENSE, musl COPYRIGHT, and compiler-rt LICENSE.TXT."""
    del version, work
    em_dir = out / "emscripten"
    em_dir.mkdir(parents=True, exist_ok=True)
    temp_root = out.parent / f".stage-{out.name}"
    if temp_root.exists():
        shutil.rmtree(temp_root)
    try:
        _collect_emscripten(temp_root, ("web",))
        for item in sorted((temp_root / "licenses" / "emscripten").rglob("*")):
            if item.is_file():
                _copy_if_different_or_new(item, em_dir / item.relative_to(temp_root / "licenses" / "emscripten"))
    finally:
        shutil.rmtree(temp_root, ignore_errors=True)


def package_macos(version: str, out: Path, work: Path) -> None:
    require_web_client("macos-app")
    require_web_client("host-release")
    fw_dir = _require_firmware_dir_env(version)
    boards = firmware_dir(version)
    app = find("macos-app", "", "VMX Deck.app")
    if firmware_package() and not (app / "Contents/Resources/client.embr").is_file():
        sys.exit("VMX Deck.app has no client.embr: build macos-app with $VMXDECK_FIRMWARE_PACKAGE set")
    bundled = app / "Contents/Resources/firmware"
    absent = [p.name for p in boards if not (bundled / p.name).is_file()]
    if absent:
        sys.exit(f"VMX Deck.app's firmware/ lacks {', '.join(absent)}: build macos-app with $VMXDECK_FIRMWARE_DIR set")
    app_licenses = app / "Contents/Resources/Licenses"
    app_problems = check_notices_dir(app_licenses, kind="macos", label="VMX Deck.app/Contents/Resources/Licenses")
    if app_problems:
        sys.exit("VMX Deck.app/Contents/Resources/Licenses is missing or incomplete "
                 "(rebuild macos-app with $VMXDECK_FIRMWARE_DIR set before signing):\n  "
                 + "\n  ".join(app_problems))
    stage = work / "dmg"
    stage.mkdir()
    subprocess.run(["ditto", str(app), str(stage / app.name)], check=True)
    (stage / "Applications").symlink_to("/Applications")
    (stage / "Licenses").mkdir()
    with_licenses(stage / "Licenses", "macos-app", kind="macos", firmware_dir_path=fw_dir)
    dmg = out / f"VMX-Deck-{version}-macos.dmg"
    # The release job can't open a disk image, so the record goes with it.
    shutil.copy2(stage / "Licenses" / "licenses" / components.RECORD, out / f"{dmg.name}.{components.RECORD}")
    subprocess.run(["hdiutil", "create", "-volname", f"VMX Deck {version}", "-srcfolder", str(stage),
                    "-fs", "HFS+", "-format", "UDZO", "-ov", str(dmg)], check=True)
    folder = server_folder(work, find("host-release", "src/server", "server"), version)
    zip_folder(folder, out / f"vmxdeck-server-{version}-macos-arm64.zip", keep_parent=True)


def package_windows(version: str, out: Path, work: Path) -> None:
    require_web_client("windows-app")
    require_web_client("host-release")
    fw_dir = _require_firmware_dir_env(version)
    boards = firmware_dir(version)
    runtime = msvc_runtime_dlls()
    app = work / "VMX Deck"
    shutil.copytree(BUILD / "windows-app/VmxDeckMixer", app)
    for dll in runtime:
        if not (app / dll.name).exists():
            shutil.copy2(dll, app / dll.name)
    package = firmware_package()
    if package:
        shutil.copy2(package, app / "client.embr")
    if boards:
        (app / "firmware").mkdir(exist_ok=True)
        for board_package in boards:
            shutil.copy2(board_package, app / "firmware" / board_package.name)
    with_licenses(
        app,
        "windows-app",
        "host-release",
        kind="windows",
        firmware_dir_path=fw_dir,
        include_windows_packages=True,
    )
    zip_folder(app, out / f"VMX-Deck-{version}-windows-x64.zip", keep_parent=True)

    iscc = shutil.which("iscc") or r"C:\Program Files (x86)\Inno Setup 6\ISCC.exe"
    if not Path(iscc).is_file():
        sys.exit("Inno Setup's ISCC.exe not found: choco install innosetup")
    subprocess.run([iscc, "/Qp", f"/DAppVersion={version}", f"/DSourceDir={app}", f"/DOutputDir={out}",
                    str(REPO / "apps/windows/installer/VmxDeck.iss")], check=True)

    folder = server_folder(work, find("host-release", "src/server", "server.exe"), version, runtime)
    zip_folder(folder, out / f"vmxdeck-server-{version}-windows-x64.zip", keep_parent=True)


# Ubuntu 22.04's C library, the oldest the Linux server runs on (Debian 12 has 2.36)
OLDEST_GLIBC = (2, 35)


def newest_glibc(exe: Path) -> tuple[int, ...]:
    """The newest C library version whose functions @p exe uses, so the oldest it runs with."""
    found = re.findall(rb"GLIBC_(\d+(?:\.\d+)+)", exe.read_bytes())
    return max((tuple(map(int, version.split(b"."))) for version in found), default=(0,))


def package_linux(version: str, out: Path, work: Path) -> None:
    require_web_client("host-release")
    exe = find("host-release", "src/server", "server")
    if newest_glibc(exe) > OLDEST_GLIBC:
        sys.exit(f"{exe} needs glibc {'.'.join(map(str, newest_glibc(exe)))}, but has to run with "
                 f"{'.'.join(map(str, OLDEST_GLIBC))}: build it on Ubuntu 22.04")
    folder = server_folder(work, exe, version)
    with tarfile.open(out / f"vmxdeck-server-{version}-linux-x64.tar.gz", "w:gz") as archive:
        archive.add(folder, arcname=folder.name)


def firmware_package() -> Path | None:
    """$VMXDECK_FIRMWARE_PACKAGE, the client.embr the apps carry; None if unset."""
    value = os.environ.get("VMXDECK_FIRMWARE_PACKAGE")
    if not value:
        return None
    path = Path(value)
    if not path.is_file():
        sys.exit(f"VMXDECK_FIRMWARE_PACKAGE: no such file: {path}")
    return path


def release_preset(board: str) -> str:
    """The board's release preset (firmware-release, firmware-g474-release, ...)."""
    return full_image.boards.board(board).release_preset


def full_image_suffix(board: str) -> str:
    """What the board's one-time install takes: .bin (ESP32 esptool), .uf2
    (RP2350 BOOTSEL) or .hex (STM32 SWD)."""
    return full_image.boards.board(board).full_image_suffix


def firmware_names(version: str, board: str) -> list[str]:
    """The release assets `firmware --board <board>` makes."""
    stem = f"vmxdeck-firmware-{version}-{RELEASE_TAGS[board]}"
    return [f"{stem}.embr", f"{stem}-full{full_image_suffix(board)}", f"{stem}.elf", f"{stem}-licenses.zip"]


def package_board_id(package: Path) -> int:
    """The board ID in @p package's header."""
    header = package.read_bytes()[:PACKAGE_BOARD_ID_OFFSET + 4]
    if len(header) < PACKAGE_BOARD_ID_OFFSET + 4 or not header.startswith(PACKAGE_MAGIC):
        sys.exit(f"{package}: not an Embr package")
    return int.from_bytes(header[PACKAGE_BOARD_ID_OFFSET:], "little")


def check_package_board(package: Path, board: str) -> None:
    """Refuses @p package unless its header names @p board's ID (flash_map.cmake)."""
    expected = full_image.flash_map(board)["VMXDECK_FLASH_BOARD_ID"]
    found = package_board_id(package)
    if found != expected:
        sys.exit(f"{package.name}: board ID 0x{found:08X}, but {board} is 0x{expected:08X}")


def board_packages(folder: Path, version: str) -> list[Path]:
    """Every board's .embr in @p folder; exits naming any missing or made for
    another board, before anything is packaged."""
    packages = [folder / firmware_names(version, board)[0] for board in RELEASE_TAGS]
    absent = [p.name for p in packages if not p.is_file()]
    if absent:
        sys.exit(f"{folder}: missing board firmware: {', '.join(absent)}")
    for board, package in zip(RELEASE_TAGS, packages):
        check_package_board(package, board)
    return packages


def firmware_dir(version: str) -> list[Path]:
    """$VMXDECK_FIRMWARE_DIR's board packages (checked); [] if it is unset."""
    value = os.environ.get("VMXDECK_FIRMWARE_DIR")
    if not value:
        return []
    folder = Path(value)
    if not folder.is_dir():
        sys.exit(f"VMXDECK_FIRMWARE_DIR: no such directory: {folder}")
    return board_packages(folder, version)


def package_firmware(version: str, out: Path, work: Path, board: str = DEFAULT_BOARD) -> None:
    preset = release_preset(board)
    embr, full, elf, licenses = (out / name for name in firmware_names(version, board))
    built = find(preset, "src/client", "client.embr")
    check_package_board(built, board)
    shutil.copy2(find(preset, "src/client", "client.elf"), elf)
    shutil.copy2(built, embr)
    boot_dir = "src/bootloader/firmware/bootloader"
    if full_image.is_esp_board(board):
        full_image.make_full_bin(find(preset, boot_dir, "vmxdeck_bootloader-full.bin"), embr, full, board)
    elif full.suffix == ".uf2":
        full_image.make_full_uf2(find(preset, boot_dir, "vmxdeck_bootloader.bin"), embr, full, board)
    else:
        full_image.make_full_hex(find(preset, boot_dir, "vmxdeck_bootloader.bin"), embr, full, board)
    folder = work / licenses.stem
    folder.mkdir()
    with_licenses(folder, preset, kind="firmware", board=board)
    zip_folder(folder, licenses, keep_parent=True)


def check_firmware(version: str, out: Path, work: Path, board: str = DEFAULT_BOARD) -> None:
    """Every board's firmware assets are in @p out (the gathered release)."""
    del work, board
    absent = [name for b in RELEASE_TAGS for name in firmware_names(version, b) if not (out / name).is_file()]
    if absent:
        sys.exit(f"{out}: missing firmware assets: {', '.join(absent)}")
    board_packages(out, version)


# ==== License Verification (`license-check`) ==================================


def _has_full_license_text(text: str) -> bool:
    """True when @p text contains operative license/permission terms rather than
    just a bare URL stub or brief pointer."""
    lower = text.lower()
    if any(phrase in lower for phrase in _FULL_LICENSE_PHRASES):
        return True
    stripped_urls = _URL_RE.sub("", lower).strip()
    if _URL_RE.search(lower) and len(stripped_urls) < 500:
        return False
    return len(stripped_urls) >= 500


def _is_link_only_stub(text: str) -> bool:
    """True when @p text points to a URL without carrying full license terms."""
    return bool(text.strip()) and bool(_URL_RE.search(text)) and not _has_full_license_text(text)


def _archive_root_prefix(names: list[str]) -> str:
    """Find whether archive entries sit directly at root or under one wrapper dir."""
    top_names = {n.split("/", 1)[0] for n in names if n}
    if any(n in top_names for n in ("LICENSE", "THIRD_PARTY_NOTICES.md", "licenses")):
        return ""
    if len(top_names) == 1:
        top = next(iter(top_names))
        if any("/" in n for n in names):
            return f"{top}/"
    return ""


def _notice_present(notices_text: str, library: str) -> bool:
    lower = notices_text.lower()
    patterns = LIBRARY_NOTICE_PATTERNS.get(library)
    if patterns:
        return all(pat in lower for pat in patterns)
    normalized = library.replace("_", " ").replace("-", " ").lower()
    return library.lower() in lower or normalized in lower


def _check_notices_mapping(
    files: dict[str, str],
    kind: str,
    board: str | None,
    label: str,
) -> list[str]:
    """Validate an in-memory {relpath: text} map of a notices tree."""
    problems: list[str] = []
    expected = expected_libraries(kind, board)

    for root_file in LICENSE_FILES:
        if root_file not in files:
            problems.append(f"{label}: missing {root_file}")
        elif not files[root_file].strip():
            problems.append(f"{label}: empty {root_file}")

    notices_text = files.get("THIRD_PARTY_NOTICES.md", "")

    by_lib: dict[str, dict[str, str]] = {}
    for relpath, content in sorted(files.items()):
        if not relpath.startswith("licenses/"):
            continue
        rest = relpath[len("licenses/") :]
        if "/" not in rest:
            continue
        lib, sub = rest.split("/", 1)
        by_lib.setdefault(lib, {})[sub] = content

    for lib in expected:
        if lib not in by_lib or not by_lib[lib]:
            problems.append(f"{label}: {lib}: missing license directory")

    for lib in sorted(by_lib):
        lib_files = by_lib[lib]
        non_empty_texts: list[str] = []
        only_links = True
        for sub, content in sorted(lib_files.items()):
            if not content.strip():
                problems.append(f"{label}: {lib}: empty license file {sub}")
                continue
            non_empty_texts.append(content)
            if _has_full_license_text(content):
                only_links = False
        if non_empty_texts and only_links:
            if any(_is_link_only_stub(t) for t in non_empty_texts):
                problems.append(f"{label}: {lib}: license is only a link (missing full license text)")
            else:
                problems.append(f"{label}: {lib}: missing full license text")

        combined = "\n".join(non_empty_texts).lower()
        if lib == "crow" and non_empty_texts and not only_links:
            if "saurav mohapatra" not in combined and "tinysha1" not in combined:
                problems.append(f"{label}: crow: missing TinySHA1 ISC license notice")
            if "http-parser" not in combined and "joyent" not in combined:
                problems.append(f"{label}: crow: missing http-parser MIT license notice")
        if lib == "emscripten" and non_empty_texts and not only_links:
            if "musl" not in combined and "rich felker" not in combined:
                problems.append(f"{label}: emscripten: missing musl MIT license notice")
            if "llvm exceptions" not in combined and "compiler-rt" not in combined:
                problems.append(f"{label}: emscripten: missing LLVM compiler-rt license notice")

    if notices_text.strip():
        checked_libs = sorted(set(expected) | set(by_lib))
        for lib in checked_libs:
            if not _notice_present(notices_text, lib):
                problems.append(f"{label}: {lib}: absent from THIRD_PARTY_NOTICES.md")

    return problems


def _read_dir_tree(directory: Path) -> dict[str, str]:
    files: dict[str, str] = {}
    if not directory.is_dir():
        return files
    for path in sorted(directory.rglob("*")):
        if not path.is_file():
            continue
        rel = path.relative_to(directory).as_posix()
        files[rel] = path.read_text(encoding="utf-8", errors="replace")
    return files


def check_notices_dir(
    directory: Path,
    kind: str,
    board: str | None = None,
    label: str | None = None,
) -> list[str]:
    """Validate an unpacked notices directory."""
    display = label or str(directory)
    if not directory.is_dir():
        return [f"{display}: missing directory"]
    return _check_notices_mapping(_read_dir_tree(directory), kind=kind, board=board, label=display)


def _check_zip_archive(path: Path, kind: str, board: str | None) -> list[str]:
    with zipfile.ZipFile(path) as archive:
        names = [n for n in archive.namelist() if not n.endswith("/") and not n.startswith("__MACOSX/")]
        prefix = _archive_root_prefix(names)
        files: dict[str, str] = {}
        for name in names:
            if not name.startswith(prefix):
                continue
            rel = name[len(prefix) :]
            if rel in LICENSE_FILES or rel.startswith("licenses/"):
                files[rel] = archive.read(name).decode("utf-8", errors="replace")
        apps = [n for n in names if n.endswith("/VmxDeckMixer.deps.json")] if kind == "windows" else []
        shipped = shipped_nuget_packages(archive.read(apps[0]).decode("utf-8-sig")) if apps else {}
    problems = _check_notices_mapping(files, kind=kind, board=board, label=path.name)
    if kind == "windows" and not apps:
        problems.append(f"{path.name}: no VmxDeckMixer.deps.json, so the packages it ships are unknown")
    problems += [f"{path.name}: {name}: shipped without its licence" for name in sorted(shipped)
                 if not any(f.startswith(f"licenses/nuget/{name.lower()}/") for f in files)]
    return problems


def _check_tar_archive(path: Path, kind: str, board: str | None) -> list[str]:
    with tarfile.open(path, "r:gz") as archive:
        members = [m for m in archive.getmembers() if m.isfile()]
        names = [m.name.lstrip("./") for m in members]
        prefix = _archive_root_prefix(names)
        files: dict[str, str] = {}
        for member, norm in zip(members, names):
            if not norm.startswith(prefix):
                continue
            rel = norm[len(prefix) :]
            if rel in LICENSE_FILES or rel.startswith("licenses/"):
                extracted = archive.extractfile(member)
                if extracted is not None:
                    files[rel] = extracted.read().decode("utf-8", errors="replace")
    return _check_notices_mapping(files, kind=kind, board=board, label=path.name)


def _check_macos_dmg(path: Path) -> list[str]:
    if sys.platform != "darwin" or not shutil.which("hdiutil"):
        raise RuntimeError(f"{path.name}: hdiutil on macOS is required to inspect .dmg files")
    problems: list[str] = []
    with tempfile.TemporaryDirectory() as mnt_tmp:
        mnt = Path(mnt_tmp)
        subprocess.run(
            ["hdiutil", "attach", str(path), "-mountpoint", str(mnt), "-nobrowse", "-readonly", "-quiet"],
            check=True,
        )
        try:
            problems.extend(
                check_notices_dir(mnt / "Licenses", kind="macos", label=f"{path.name} (Licenses)")
            )
            app_notices = mnt / "VMX Deck.app" / "Contents" / "Resources" / "Licenses"
            if not app_notices.is_dir():
                problems.append(f"{path.name}: missing VMX Deck.app/Contents/Resources/Licenses")
            else:
                problems.extend(
                    check_notices_dir(
                        app_notices,
                        kind="macos",
                        label=f"{path.name} (VMX Deck.app/Contents/Resources/Licenses)",
                    )
                )
        finally:
            subprocess.run(["hdiutil", "detach", str(mnt), "-quiet"], check=False)
    return problems


def infer_artifact_kind(path: Path) -> tuple[str, str | None] | None:
    """Infer (kind, board) from a published release artifact filename."""
    name = path.name
    fw_match = re.match(r"^vmxdeck-firmware-[^-]+-(.+)-licenses\.zip$", name)
    if fw_match:
        tag = fw_match.group(1)
        board = TAG_TO_BOARD.get(tag)
        if board:
            return ("firmware", board)
        return None
    if re.match(r"^vmxdeck-server-.+\.(zip|tar\.gz|tgz)$", name):
        return ("server", None)
    if re.match(r"^VMX-Deck-.+-macos\.dmg$", name):
        return ("macos", None)
    if re.match(r"^VMX-Deck-.+-windows-x64\.zip$", name):
        return ("windows", None)
    return None


def _parse_kind_flag(raw_kind: str | None, raw_board: str | None) -> tuple[str | None, str | None]:
    if raw_kind is None:
        return (None, raw_board)
    if raw_kind.startswith("firmware:"):
        kind, kind_board = "firmware", raw_kind.split(":", 1)[1]
        if raw_board and raw_board != kind_board:
            raise ValueError(f"--kind {raw_kind} conflicts with --board {raw_board}")
        if kind_board not in BOARD_LIBRARIES:
            raise ValueError(f"Unknown board in --kind {raw_kind}")
        return (kind, kind_board)
    if raw_kind not in ("server", "macos", "windows", "firmware"):
        raise ValueError(f"Unknown --kind {raw_kind!r}")
    if raw_kind == "firmware":
        if not raw_board:
            raise ValueError("--kind firmware requires --board <board>")
        if raw_board not in BOARD_LIBRARIES:
            raise ValueError(f"Unknown --board {raw_board!r}")
        return ("firmware", raw_board)
    if raw_board:
        raise ValueError(f"--board is only valid with firmware, not --kind {raw_kind}")
    return (raw_kind, None)


def check_artifact(path: Path, kind: str | None = None, board: str | None = None) -> list[str]:
    """Check one artifact file or unpacked directory; returns problem lines."""
    if path.is_dir():
        if kind is None:
            raise ValueError(f"{path}: unpacked directory requires --kind")
        if kind == "macos":
            if (path / "Contents" / "Resources").is_dir():
                app_notices = path / "Contents" / "Resources" / "Licenses"
                if not app_notices.is_dir():
                    return [f"{path.name}: missing Contents/Resources/Licenses"]
                return check_notices_dir(app_notices, kind="macos", label=f"{path.name}/Contents/Resources/Licenses")
            if (path / "Licenses").is_dir() and (path / "VMX Deck.app").is_dir():
                problems = check_notices_dir(path / "Licenses", kind="macos", label=f"{path.name} (Licenses)")
                app_notices = path / "VMX Deck.app" / "Contents" / "Resources" / "Licenses"
                if not app_notices.is_dir():
                    problems.append(f"{path.name}: missing VMX Deck.app/Contents/Resources/Licenses")
                else:
                    problems.extend(
                        check_notices_dir(
                            app_notices,
                            kind="macos",
                            label=f"{path.name} (VMX Deck.app/Contents/Resources/Licenses)",
                        )
                    )
                return problems
        return check_notices_dir(path, kind=kind, board=board, label=path.name)

    if kind is None:
        inferred = infer_artifact_kind(path)
        if inferred is None:
            raise ValueError(f"{path.name}: cannot infer artifact kind from filename (pass --kind)")
        kind, board = inferred

    name_lower = path.name.lower()
    if name_lower.endswith(".dmg"):
        return _check_macos_dmg(path)
    if name_lower.endswith((".tar.gz", ".tgz")):
        return _check_tar_archive(path, kind=kind, board=board)
    if name_lower.endswith(".zip"):
        return _check_zip_archive(path, kind=kind, board=board)
    raise ValueError(f"{path.name}: unsupported artifact format")


def run_license_check(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(
        prog="package.py license-check",
        description="Inspect release artifacts or unpacked directories for license compliance.",
    )
    parser.add_argument("artifacts", nargs="+", type=Path, help="Release archive(s) or unpacked directory")
    parser.add_argument("--kind", help="Artifact kind (server, macos, windows, firmware, or firmware:<board>)")
    parser.add_argument("--board", choices=tuple(RELEASE_TAGS), help="Board name when --kind firmware")
    args = parser.parse_args(argv)

    try:
        explicit_kind, explicit_board = _parse_kind_flag(args.kind, args.board)
    except ValueError as exc:
        print(f"license-check: {exc}", file=sys.stderr)
        return 2

    all_problems: list[str] = []
    for artifact in args.artifacts:
        if not artifact.exists():
            print(f"license-check: no such file or directory: {artifact}", file=sys.stderr)
            return 2
        try:
            all_problems.extend(check_artifact(artifact, kind=explicit_kind, board=explicit_board))
        except (ValueError, RuntimeError, zipfile.BadZipFile, tarfile.TarError) as exc:
            print(f"license-check: {exc}", file=sys.stderr)
            return 2

    if all_problems:
        for line in all_problems:
            print(line, file=sys.stderr)
        return 1
    return 0


def package_sbom(version: str, out: Path, work: Path) -> None:
    """The SBOM of every download in @p out: vmxdeck-<v>.spdx.json."""
    del work
    downloads: dict[Path, components.Record] = {}
    problems: list[str] = []

    def add(paths: list[Path], record: components.Record | None, kind: str, board: str | None = None) -> None:
        for path in paths:
            if not path.is_file():
                problems.append(f"{path.name}: missing")
        if record is None:
            problems.append(f"{paths[0].name}: no {components.RECORD}")
            return
        problems.extend(components.check_record(paths[0].name, record, recorded_libraries(kind, board)))
        downloads.update({path: record for path in paths if path.is_file()})

    packages: list[Path] = []
    for board in RELEASE_TAGS:
        embr, full, elf, licenses = (out / name for name in firmware_names(version, board))
        add([embr, full, elf], components.read_record(licenses) if licenses.is_file() else None, "firmware", board)
        packages.append(embr)
    for name in ("macos-arm64.zip", "windows-x64.zip", "linux-x64.tar.gz"):
        server = out / f"vmxdeck-server-{version}-{name}"
        add([server], components.read_record(server) if server.is_file() else None, "server")
    portable, setup = (out / f"VMX-Deck-{version}-windows-x64{end}" for end in (".zip", "-setup.exe"))
    add([portable, setup], components.read_record(portable) if portable.is_file() else None, "windows")
    dmg = out / f"VMX-Deck-{version}-macos.dmg"
    beside = out / f"{dmg.name}.{components.RECORD}"
    add([dmg], json.loads(beside.read_text(encoding="utf-8")) if beside.is_file() else None, "macos")
    if problems:
        sys.exit("\n".join(problems))

    document = components.make_sbom(version, downloads, {app: packages for app in (dmg, portable, setup)})
    (out / f"vmxdeck-{version}.spdx.json").write_text(json.dumps(document, indent=2) + "\n", encoding="utf-8")
    beside.unlink()


PACKAGERS = {
    "macos": package_macos,
    "windows": package_windows,
    "linux": package_linux,
    "firmware": package_firmware,
    "firmware-check": check_firmware,
    "macos-licenses": package_macos_licenses,
    "web-licenses": package_web_licenses,
    "sbom": package_sbom,
}


def main(argv: list[str] | None = None) -> int:
    args_list = sys.argv[1:] if argv is None else argv
    if args_list[:1] == ["license-check"]:
        return run_license_check(args_list[1:])

    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("platform", choices=PACKAGERS)
    parser.add_argument("--board", choices=RELEASE_TAGS, default=DEFAULT_BOARD,
                        help="firmware: the deck board to package (default %(default)s)")
    parser.add_argument("--out", type=Path, default=REPO / "dist")
    args = parser.parse_args(args_list)
    version = project_version()
    args.out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        if args.platform in ("firmware", "firmware-check"):
            PACKAGERS[args.platform](version, args.out.resolve(), Path(tmp), args.board)
        else:
            PACKAGERS[args.platform](version, args.out.resolve(), Path(tmp))
    for path in sorted(args.out.iterdir()):
        print(f"{path.stat().st_size:>12,}  {path.name}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
