#!/usr/bin/env python3
"""Checks a deck firmware build's images with the vendor tools, as CI does
after every firmware build (.github/workflows/_reusable-firmware.yml).

Thin wrapper around Embr's `embr.boot.validate_images` checks, pointed at
the deck's own images (the bootloader, test apps and client under `src/`):

* every board: `client.elf`, the bootloader and the `good` test app exist;
* RP2350 (`rp2350_pico2_arm` / `rp2350_pico2_riscv`): `picotool info -a` on
  the bootloader's UF2 shows an RP2350 image of the board's ISA starting at
  the flash base;
* ESP32 (`esp32p4_pico` / `esp32s3_feather`): `esptool image_info` on
  ESP-IDF's 2nd-stage bootloader, the deck's bootloader and every test app
  shows the chip and a valid appended SHA-256; `gen_esp32part.py` parses the
  partition table (app partitions 64 KB-aligned); the merged
  `vmxdeck_bootloader-full.bin` is the flash size, with the bootloader and
  the partition table at their offsets.

  python3 tools/firmware/validate_images.py --board esp32s3_feather \\
      --build-dir build/firmware-esp32s3-release

`--board files-only` checks only that the images exist. The ESP32 checks
need ESP-IDF's environment (`esptool.py` on `PATH`, `IDF_PATH`); `--esptool`
and `--picotool` name the tools explicitly.
"""

from __future__ import annotations

import argparse
import os
import shutil
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "sim"))
from embr_paths import import_embr  # noqa: E402

import_embr()
from embr.boot import validate_images as _embr  # noqa: E402

BOOT_DIR = Path("src/bootloader/firmware")


def build_root(build_dir: Path) -> Path:
    """@p build_dir, or the inner Ninja build a Visual Studio build keeps its images in."""
    if not (build_dir / BOOT_DIR / "bootloader").is_dir() and (build_dir / "ninja" / BOOT_DIR / "bootloader").is_dir():
        return build_dir / "ninja"
    return build_dir


def validate(board: str, build_dir: Path, esptool: str | None = None, picotool: str | None = None) -> list[str]:
    """Run every check for @p board on @p build_dir; return what was checked."""
    root = build_root(build_dir)
    boot = root / BOOT_DIR
    need = _embr._need
    checked = [str(need(root / "src/client/client.elf")),
               str(need(boot / "bootloader/vmxdeck_bootloader.elf")),
               str(need(boot / "test_app/vmxdeck_test_app_good.elf"))]
    if board in _embr.RP2350_BOARDS:
        tool = picotool or shutil.which("picotool")
        if not tool:
            raise _embr.ValidationError("picotool not found (pass --picotool)")
        uf2 = need(boot / "bootloader/vmxdeck_bootloader.uf2")
        _embr.check_picotool_info(_embr._run([tool, "info", "-a", str(uf2)]), _embr.RP2350_BOARDS[board])
        checked.append(f"{uf2} (picotool)")
    elif board in _embr.ESP_BOARDS:
        esp = _embr.ESP_BOARDS[board]
        tool = esptool or shutil.which("esptool.py") or shutil.which("esptool")
        if not tool:
            raise _embr.ValidationError("esptool not found (export ESP-IDF's environment or pass --esptool)")
        images = [root / "bootloader/bootloader.bin", boot / "bootloader/vmxdeck_bootloader.bin"]
        images += sorted((boot / "test_app").glob("vmxdeck_test_app_*.bin"))
        for image in images:
            _embr.check_esptool_image_info(
                _embr._run([tool, "--chip", esp.chip, "image_info", "--version", "2", str(need(image))]), esp)
            checked.append(f"{image} (esptool)")
        gen = Path(os.environ.get("IDF_PATH", "")) / "components/partition_table/gen_esp32part.py"
        if not gen.is_file():
            raise _embr.ValidationError("gen_esp32part.py not found (set IDF_PATH)")
        table = need(root / "partition_table/partition-table.bin")
        _embr.check_partitions(_embr.parse_partition_csv(_embr._run([sys.executable, str(gen), str(table)])), esp)
        checked.append(f"{table} (gen_esp32part)")
        full = need(boot / "bootloader/vmxdeck_bootloader-full.bin")
        _embr.check_full_bin(full.read_bytes(), esp)
        checked.append(str(full))
    return checked


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--board", required=True, help="the deck board, or files-only")
    parser.add_argument("--build-dir", required=True, type=Path)
    parser.add_argument("--esptool", default=None)
    parser.add_argument("--picotool", default=None)
    args = parser.parse_args(argv)
    try:
        for item in validate(args.board, args.build_dir, args.esptool, args.picotool):
            print(f"ok  {item}")
    except _embr.ValidationError as exc:
        print(f"FAIL {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
