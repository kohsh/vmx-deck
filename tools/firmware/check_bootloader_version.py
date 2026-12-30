#!/usr/bin/env python3
"""Catches a bootloader that changed without a new version.

Compares the bootloader a firmware build made with the one in the last
release's full image for the same board, as CI does after every Linux
firmware build (.github/actions/firmware-board). The releases are built on
Linux with the same pinned toolchain, and the images are reproducible, so:

* the same bytes: nothing changed, whatever the version says;
* other bytes and a higher version (``VMXDECK_BL_VERSION_*`` in
  ``src/bootloader/firmware/CMakeLists.txt``): a change with its bump;
* other bytes and the same version: an error, unless
  ``src/bootloader/firmware/same_behaviour.txt`` lists this image's SHA-256
  for the board (a rebuild that behaves the same, for example after a
  toolchain update that only moves code);
* a lower version than the release's: an error.

  python3 tools/firmware/check_bootloader_version.py --board stm32f411ce_blackpill \\
      --build-dir build/firmware-release

``--release`` names the tag to compare with (default: the latest release);
``--full-image`` takes a local file in place of downloading it.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import struct
import sys
import urllib.request
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools/board"))
import boards  # noqa: E402

#: The info block's first word, "EMBL" (boot_contract/info_block.h).
INFO_MAGIC = 0x4C424D45
SAME_BEHAVIOUR = REPO / "src/bootloader/firmware/same_behaviour.txt"
BOOT_DIR = Path("src/bootloader/firmware/bootloader")
DEFAULT_REPOSITORY = "kohsh/vmx-deck"

_UF2_MAGIC_START0 = 0x0A324655
_UF2_MAGIC_START1 = 0x9E5D5157


def read_intel_hex(data: bytes) -> dict[int, int]:
    """Address -> byte."""
    memory: dict[int, int] = {}
    upper = 0
    for line in data.decode("ascii").splitlines():
        line = line.strip()
        if not line.startswith(":"):
            continue
        raw = bytes.fromhex(line[1:])
        count, address, kind, payload = raw[0], int.from_bytes(raw[1:3], "big"), raw[3], raw[4:4 + raw[0]]
        if kind == 0x00:
            for i, byte in enumerate(payload[:count]):
                memory[upper + address + i] = byte
        elif kind == 0x02:
            upper = int.from_bytes(payload, "big") << 4
        elif kind == 0x04:
            upper = int.from_bytes(payload, "big") << 16
        elif kind == 0x01:
            break
    return memory


def read_uf2(data: bytes) -> dict[int, int]:
    """Address -> byte, from 512-byte UF2 blocks."""
    memory: dict[int, int] = {}
    for offset in range(0, len(data) - 511, 512):
        start0, start1, _flags, address, size = struct.unpack_from("<IIIII", data, offset)
        if start0 != _UF2_MAGIC_START0 or start1 != _UF2_MAGIC_START1:
            raise ValueError(f"not a UF2 block at offset {offset}")
        for i, byte in enumerate(data[offset + 32:offset + 32 + size]):
            memory[address + i] = byte
    return memory


def bootloader_region(full_image: bytes, suffix: str, flash_base: int, size: int) -> bytes:
    """The bootloader's share of a full image: @p size bytes from @p flash_base, unwritten bytes 0xFF."""
    if suffix == ".bin":
        region = full_image[:size]
        return region + b"\xff" * (size - len(region))
    memory = read_intel_hex(full_image) if suffix == ".hex" else read_uf2(full_image)
    return bytes(memory.get(flash_base + i, 0xFF) for i in range(size))


def padded(image: bytes, size: int) -> bytes:
    """@p image filled out to @p size bytes with 0xFF (erased flash)."""
    if len(image) > size:
        raise ValueError(f"the bootloader is {len(image)} bytes, more than its {size}")
    return image + b"\xff" * (size - len(image))


def info_version(region: bytes) -> int:
    """The version word of the first info block in @p region."""
    magic = struct.pack("<I", INFO_MAGIC)
    for offset in range(0, len(region) - 7, 4):
        if region[offset:offset + 4] == magic:
            return struct.unpack_from("<I", region, offset + 4)[0]
    raise ValueError("no info block")


def version_text(word: int) -> str:
    return f"{word >> 24}.{(word >> 16) & 0xFF}.{word & 0xFFFF}"


def same_behaviour_entries(path: Path = SAME_BEHAVIOUR) -> set[tuple[str, str]]:
    """(board, SHA-256) pairs from @p path: `<board> <sha256> <why>` lines, # comments."""
    if not path.is_file():
        return set()
    entries = set()
    for line in path.read_text(encoding="utf-8").splitlines():
        fields = line.split("#", 1)[0].split()
        if len(fields) >= 2:
            entries.add((fields[0], fields[1].lower()))
    return entries


def verdict(board: str, built: bytes, released: bytes, release: str,
            allowed: set[tuple[str, str]]) -> tuple[bool, str]:
    """Whether @p built may ship beside @p released (both the bootloader's whole share), and why."""
    new_word, old_word = info_version(built), info_version(released)
    new, old = version_text(new_word), version_text(old_word)
    if built == released:
        return True, f"the same bootloader as {release}'s ({old})"
    if new_word < old_word:
        return False, f"version {new} is lower than {release}'s {old}"
    if new_word > old_word:
        return True, f"changed since {release}, and its version too ({old} -> {new})"
    digest = hashlib.sha256(built).hexdigest()
    if (board, digest) in allowed:
        return True, f"changed since {release} with the same version {new}, listed as the same behaviour"
    return False, (
        f"the bootloader changed since {release} but still says {new}. Bump VMXDECK_BL_VERSION_* in "
        f"src/bootloader/firmware/CMakeLists.txt (docs/topics/releasing.md says how far), or, if it "
        f"behaves exactly as before, add this line to {SAME_BEHAVIOUR.relative_to(REPO).as_posix()}:\n"
        f"  {board} {digest} <why it behaves the same>")


def _get(url: str) -> bytes:
    request = urllib.request.Request(url, headers={"User-Agent": "vmxdeck-check-bootloader-version"})
    token = os.environ.get("GITHUB_TOKEN")
    if token and url.startswith("https://api.github.com/"):
        request.add_header("Authorization", f"Bearer {token}")
    with urllib.request.urlopen(request, timeout=120) as reply:
        return reply.read()


def latest_release(repository: str) -> str:
    return json.loads(_get(f"https://api.github.com/repos/{repository}/releases/latest"))["tag_name"]


def download_full_image(repository: str, release: str, name: str) -> bytes:
    """@p name from @p release, checked against the release's SHA256SUMS."""
    base = f"https://github.com/{repository}/releases/download/{release}/"
    data = _get(base + name)
    sums = _get(base + "SHA256SUMS").decode("utf-8")
    expected = {line.split()[-1].lstrip("*"): line.split()[0] for line in sums.splitlines() if line.strip()}
    if expected.get(name) != hashlib.sha256(data).hexdigest():
        raise SystemExit(f"{base + name} doesn't match the release's SHA256SUMS")
    return data


def built_bootloader(build_dir: Path, is_esp: bool) -> Path:
    name = "vmxdeck_bootloader-full.bin" if is_esp else "vmxdeck_bootloader.bin"
    for root in (build_dir, build_dir / "ninja"):
        if (root / BOOT_DIR / name).is_file():
            return root / BOOT_DIR / name
    raise SystemExit(f"{name} not found under {build_dir}: build the board's release preset first")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--board", default=boards.DEFAULT_BOARD)
    parser.add_argument("--build-dir", type=Path, required=True, help="the board's release build")
    parser.add_argument("--release", default="latest", help="the tag to compare with")
    parser.add_argument("--full-image", type=Path, help="that release's full image, instead of downloading it")
    parser.add_argument("--repository", default=os.environ.get("GITHUB_REPOSITORY", DEFAULT_REPOSITORY))
    args = parser.parse_args(argv)

    deck = boards.board(args.board)
    release = latest_release(args.repository) if args.release == "latest" else args.release
    if args.full_image:
        full = args.full_image.read_bytes()
    else:
        name = f"vmxdeck-firmware-{release.lstrip('v')}-{deck.release_tag}-full{deck.full_image_suffix}"
        full = download_full_image(args.repository, release, name)
    released = bootloader_region(full, deck.full_image_suffix, deck.flash_base, deck.bootloader_size)
    image = built_bootloader(args.build_dir, deck.is_esp).read_bytes()
    # On ESP32 the build's image spans the whole flash: the bootloader's share is its start.
    built = padded(image[:deck.bootloader_size] if deck.is_esp else image, deck.bootloader_size)

    ok, why = verdict(args.board, built, released, release, same_behaviour_entries())
    print(f"{args.board}: {why}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
