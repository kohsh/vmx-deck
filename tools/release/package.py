#!/usr/bin/env python3
"""Packages built VMX Deck binaries into release assets. The Release workflow
(.github/workflows/release.yml) runs this once per platform after building;
it works locally too, on the same platform as the build.

  python3 tools/release/package.py <platform> [--out dist]

Platforms and what each needs built first (CMake presets):

  macos     macos-app, host-release  VMX-Deck-<v>-macos.dmg, vmxdeck-server-<v>-macos-arm64.zip
  windows   windows-app, host-release  VMX-Deck-<v>-windows-x64-setup.exe (Inno Setup),
                                     VMX-Deck-<v>-windows-x64.zip (portable),
                                     vmxdeck-server-<v>-windows-x64.zip
  linux     host-release             vmxdeck-server-<v>-linux-x64.tar.gz
  firmware  firmware-release         vmxdeck-firmware-<v>-blackpill-f411.embr (signed, for
            (with EMBR_BOOT_TOOL)    updates through the bootloader),
                                     vmxdeck-firmware-<v>-blackpill-f411-full.hex (the
                                     bootloader and that package installed, for the
                                     one-time install over SWD),
                                     vmxdeck-firmware-<v>-blackpill-f411.elf (the app, linked
                                     in the slot, for its symbols),
                                     vmxdeck-firmware-<v>-licenses.zip

Host builds must embed the web client's .wasm (the web mixer); packaging
refuses one that doesn't. With $VMXDECK_FIRMWARE_PACKAGE (the .embr the
firmware job made), both apps carry it as client.embr and offer it to older
decks; macOS bundles it at build time (tools/macos/bundle_app.sh), and
packaging checks it is there. The version comes from project() in CMakeLists.txt. Signing is not done here:
the macOS app is signed when it is bundled (tools/macos/bundle_app.sh, with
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
import full_image  # noqa: E402

REPO = Path(__file__).resolve().parents[2]
BUILD = REPO / "build"
LICENSE_FILES = ("LICENSE", "THIRD_PARTY_NOTICES.md")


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
    app = find("macos-app", "", "VMX Deck.app")
    if firmware_package() and not (app / "Contents/Resources/client.embr").is_file():
        sys.exit("VMX Deck.app has no client.embr: build macos-app with $VMXDECK_FIRMWARE_PACKAGE set")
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
    runtime = msvc_runtime_dlls()
    app = work / "VMX Deck"
    shutil.copytree(BUILD / "windows-app/VmxDeckMixer", app)
    for dll in runtime:
        if not (app / dll.name).exists():
            shutil.copy2(dll, app / dll.name)
    package = firmware_package()
    if package:
        shutil.copy2(package, app / "client.embr")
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
    """$VMXDECK_FIRMWARE_PACKAGE, the deck firmware the apps carry; None if unset."""
    value = os.environ.get("VMXDECK_FIRMWARE_PACKAGE")
    if not value:
        return None
    path = Path(value)
    if not path.is_file():
        sys.exit(f"VMXDECK_FIRMWARE_PACKAGE: no such file: {path}")
    return path


def package_firmware(version: str, out: Path, work: Path) -> None:
    shutil.copy2(find("firmware-release", "src/client", "client.elf"),
                 out / f"vmxdeck-firmware-{version}-blackpill-f411.elf")
    package = out / f"vmxdeck-firmware-{version}-blackpill-f411.embr"
    shutil.copy2(find("firmware-release", "src/client", "client.embr"), package)
    full_image.make_full_hex(
        find("firmware-release", "src/bootloader/firmware/bootloader", "vmxdeck_bootloader.bin"),
        package, out / f"vmxdeck-firmware-{version}-blackpill-f411-full.hex")
    folder = work / f"vmxdeck-firmware-{version}-licenses"
    folder.mkdir()
    with_licenses(folder, "firmware-release")
    zip_folder(folder, out / f"{folder.name}.zip", keep_parent=True)


PACKAGERS = {"macos": package_macos, "windows": package_windows, "linux": package_linux, "firmware": package_firmware}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("platform", choices=PACKAGERS)
    parser.add_argument("--out", type=Path, default=REPO / "dist")
    args = parser.parse_args()
    version = project_version()
    args.out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        PACKAGERS[args.platform](version, args.out.resolve(), Path(tmp))
    for path in sorted(args.out.iterdir()):
        print(f"{path.stat().st_size:>12,}  {path.name}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
