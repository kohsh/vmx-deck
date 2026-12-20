#!/usr/bin/env python3
"""Packages built VMX Deck binaries into release assets. The Release workflow
(.github/workflows/release.yml) runs this once per platform after building,
and once per deck board for the firmware; it works locally too, on the same
platform as the build.

  python3 tools/release/package.py <platform> [--board <board>] [--out dist]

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

Host builds must embed the web client's .wasm (the web mixer); packaging
refuses one that doesn't. The apps carry the deck firmware and offer it to
older decks: with $VMXDECK_FIRMWARE_DIR (the gathered firmware assets), every
board's .embr goes in the app's firmware/ folder (AppCore::setFirmwareDirectory
picks a deck's package by the board ID in its header), and packaging first
checks every board's package is there and made for its board. With
$VMXDECK_FIRMWARE_PACKAGE (one .embr; the release uses the Black Pill's), the
apps also carry it as client.embr, the fallback older app builds and
single-board local builds use. macOS bundles both at build time
(tools/macos/bundle_app.sh), and packaging checks they are there. The version
comes from project() in CMakeLists.txt. Signing is not done here: the macOS
app is signed when it is bundled (tools/macos/bundle_app.sh, with
$VMXDECK_SIGN_IDENTITY), and the workflow signs Windows files when its signing
secrets are set (see docs/topics/releasing.md).
"""

import argparse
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
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "sim/renode"))
import deck_firmware  # noqa: E402
import full_image  # noqa: E402

REPO = Path(__file__).resolve().parents[2]
BUILD = REPO / "build"
LICENSE_FILES = ("LICENSE", "THIRD_PARTY_NOTICES.md")

#: Every deck board a release ships firmware for, in release order: the CMake
#: board name -> its release tag (BoardCatalog.cpp's releaseTag; the apps'
#: Other Versions list picks a deck's assets by it).
RELEASE_TAGS: dict[str, str] = {
    "stm32f411ce_blackpill": "blackpill-f411",
    "stm32g474ce_weact": "weact-g474",
    "rp2350_pico2_arm": "pico2-rp2350-arm",
    "rp2350_pico2_riscv": "pico2-rp2350-riscv",
    "esp32p4_pico": "esp32p4-pico",
    "esp32s3_feather": "esp32s3-feather",
}
DEFAULT_BOARD = "stm32f411ce_blackpill"
#: Where a package's header keeps its board ID ("EMFW", then u16 version, u16 size).
PACKAGE_MAGIC = b"EMFW"
PACKAGE_BOARD_ID_OFFSET = 8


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


# Fetched sources that are build tools or test-only, not part of a binary.
NOT_SHIPPED = {"googletest", "stm32-cmake", "ninja", "ftxui", "sdl2"}
LICENSE_NAME = re.compile(r"^(licen[cs]e|copying)([._-].*)?$", re.I)


def require_web_client(preset: str) -> None:
    """Refuses a host build without the web client's .wasm embedded: the web
    mixer page would only say how to add it."""
    data = BUILD / preset / "src/web_assets/generated/web_assets_data.inc"
    if not data.is_file() or '.pPath = "/vmxdeck_web_client.wasm"' not in data.read_text(encoding="utf-8"):
        sys.exit(f"{preset}: built without the web client's .wasm (see src/web_assets/CMakeLists.txt); "
                 "build the web preset or install Emscripten, then rebuild")


def with_licenses(folder: Path, *presets: str) -> None:
    """VMX Deck's license and notices, plus the license text of each library
    the presets fetched and linked (licenses/<library>/...)."""
    for name in LICENSE_FILES:
        shutil.copy2(REPO / name, folder / name)
    for preset in presets:
        for src in sorted((BUILD / preset / "_deps").glob("*-src")):
            library = src.name[: -len("-src")]
            if library in NOT_SHIPPED:
                continue
            texts = [p for p in list(src.iterdir()) + list(src.glob("*/*")) if p.is_file() and LICENSE_NAME.match(p.name)]
            for text in texts[:2]:
                target = folder / "licenses" / library / text.name
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(text, target)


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


def server_folder(work: Path, exe: Path, version: str, extra: list[Path] = ()) -> Path:
    """The server's archive folder: the executable, extra files, licenses."""
    folder = work / f"vmxdeck-server-{version}"
    folder.mkdir()
    shutil.copy2(exe, folder / exe.name)
    for path in extra:
        shutil.copy2(path, folder / path.name)
    with_licenses(folder, "host-release")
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


def package_macos(version: str, out: Path, work: Path) -> None:
    require_web_client("macos-app")
    require_web_client("host-release")
    boards = firmware_dir(version)
    app = find("macos-app", "", "VMX Deck.app")
    if firmware_package() and not (app / "Contents/Resources/client.embr").is_file():
        sys.exit("VMX Deck.app has no client.embr: build macos-app with $VMXDECK_FIRMWARE_PACKAGE set")
    bundled = app / "Contents/Resources/firmware"
    absent = [p.name for p in boards if not (bundled / p.name).is_file()]
    if absent:
        sys.exit(f"VMX Deck.app's firmware/ lacks {', '.join(absent)}: build macos-app with $VMXDECK_FIRMWARE_DIR set")
    stage = work / "dmg"
    stage.mkdir()
    subprocess.run(["ditto", str(app), str(stage / app.name)], check=True)
    (stage / "Applications").symlink_to("/Applications")
    (stage / "Licenses").mkdir()
    with_licenses(stage / "Licenses", "macos-app")
    dmg = out / f"VMX-Deck-{version}-macos.dmg"
    subprocess.run(["hdiutil", "create", "-volname", f"VMX Deck {version}", "-srcfolder", str(stage),
                    "-fs", "HFS+", "-format", "UDZO", "-ov", str(dmg)], check=True)
    folder = server_folder(work, find("host-release", "src/server", "server"), version)
    zip_folder(folder, out / f"vmxdeck-server-{version}-macos-arm64.zip", keep_parent=True)


def package_windows(version: str, out: Path, work: Path) -> None:
    require_web_client("windows-app")
    require_web_client("host-release")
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
    with_licenses(app, "windows-app", "host-release")
    zip_folder(app, out / f"VMX-Deck-{version}-windows-x64.zip", keep_parent=True)

    iscc = shutil.which("iscc") or r"C:\Program Files (x86)\Inno Setup 6\ISCC.exe"
    if not Path(iscc).is_file():
        sys.exit("Inno Setup's ISCC.exe not found: choco install innosetup")
    subprocess.run([iscc, "/Qp", f"/DAppVersion={version}", f"/DSourceDir={app}", f"/DOutputDir={out}",
                    str(REPO / "apps/windows/installer/VmxDeck.iss")], check=True)

    folder = server_folder(work, find("host-release", "src/server", "server.exe"), version, runtime)
    zip_folder(folder, out / f"vmxdeck-server-{version}-windows-x64.zip", keep_parent=True)


def package_linux(version: str, out: Path, work: Path) -> None:
    require_web_client("host-release")
    folder = server_folder(work, find("host-release", "src/server", "server"), version)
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
    return f"{deck_firmware.BOARD_PRESET_PREFIX[board]}-release"


def full_image_suffix(board: str) -> str:
    """What the board's one-time install takes: .bin (ESP32 esptool), .uf2
    (RP2350 BOOTSEL) or .hex (STM32 SWD)."""
    if full_image.is_esp_board(board):
        return ".bin"
    if board in full_image.BOARD_UF2_FAMILY_ID:
        return ".uf2"
    return ".hex"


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
    with_licenses(folder, preset)
    zip_folder(folder, licenses, keep_parent=True)


def check_firmware(version: str, out: Path, work: Path, board: str = DEFAULT_BOARD) -> None:
    """Every board's firmware assets are in @p out (the gathered release)."""
    del work, board
    absent = [name for b in RELEASE_TAGS for name in firmware_names(version, b) if not (out / name).is_file()]
    if absent:
        sys.exit(f"{out}: missing firmware assets: {', '.join(absent)}")
    board_packages(out, version)


PACKAGERS = {
    "macos": package_macos,
    "windows": package_windows,
    "linux": package_linux,
    "firmware": package_firmware,
    "firmware-check": check_firmware,
}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("platform", choices=PACKAGERS)
    parser.add_argument("--board", choices=RELEASE_TAGS, default=DEFAULT_BOARD,
                        help="firmware: the deck board to package (default %(default)s)")
    parser.add_argument("--out", type=Path, default=REPO / "dist")
    args = parser.parse_args()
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
