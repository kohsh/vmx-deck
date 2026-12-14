#!/usr/bin/env python3
"""Moves a deck onto the USB bootloader, once, over SWD.

Decks on v0.4.0 run their app from the start of flash, where the bootloader
goes, and an app can't replace the flash it runs from. This writes the full
image (the bootloader, and the app installed in its slot) with a debug probe
through OpenOCD, then sets the option bytes the bootloader needs and checks
them (docs/future_work/usb_bootloader_plan.md §4.16, D11):

  - WRP on sectors 0-2, so nothing but a debugger rewrites the bootloader
  - BOR level 3 (about 2.7 V), so flash isn't written on a sagging supply
  - RDP level 0, so the deck can always be recovered this way
  - the software watchdog, so the watchdog starts only when the bootloader
    starts it

After this, updates go over USB (the apps' Update Firmware, `server
--update-firmware`, or `embr_boot_tool update`); a probe is only needed again
to recover a deck whose bootloader can't run.

  python3 tools/firmware/install_bootloader.py --image vmxdeck-firmware-<v>-blackpill-f411-full.hex
  python3 tools/firmware/install_bootloader.py --image FULL.hex --probe stlink
  python3 tools/firmware/install_bootloader.py --image FULL.hex --dry-run   # print the OpenOCD script

Probes: a CMSIS-DAP probe such as the WeAct Mini Debugger (default), or an
ST-Link, on the Black Pill's SWD header (SWDIO, SWCLK, GND, 3V3).
"""

import argparse
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

#: OpenOCD interface script and SWD transport for each probe. OpenOCD drives
#: an ST-Link through its high-level adapter, whose SWD is `hla_swd`.
PROBES = {
    "cmsis-dap": ("interface/cmsis-dap.cfg", "swd"),
    "stlink": ("interface/stlink.cfg", "hla_swd"),
}

# STM32F411 flash interface (RM0383 §3.8).
FLASH_OPTKEYR = 0x40023C08
FLASH_SR = 0x40023C0C
FLASH_OPTCR = 0x40023C14
OPT_KEYS = (0x08192A3B, 0x4C5D6E7F)
SR_BSY = 1 << 16
OPTCR_LOCK = 1 << 0
OPTCR_START = 1 << 1
#: The OPTCR fields OPTSTRT commits: nWRP, RDP, USER, BOR_LEV.
OPTCR_FIELDS = 0x0FFFFFEC
#: RDP level 0 (anything else would block this install, or lock the chip).
RDP_LEVEL_0 = 0xAA

#: No write protection; RDP 0; software watchdog, no reset on stop or standby;
#: BOR off. What the install starts from, so it can erase the bootloader's
#: sectors.
OPTCR_UNPROTECTED = 0x0FFFAAEC
#: WRP on sectors 0-2 (nWRP bits 0-2 clear); RDP 0; software watchdog, no
#: reset on stop or standby; BOR level 3 (BOR_LEV 00). The bootloader's
#: `INFO` reports these as option_bytes=0xaa0007.
OPTCR_INSTALLED = 0x0FF8AAE0


def program_options(value: int) -> list[str]:
    """OpenOCD commands that commit @p value's option fields, wait, and lock."""
    return [
        f"mww 0x{FLASH_OPTKEYR:08X} 0x{OPT_KEYS[0]:08X}",
        f"mww 0x{FLASH_OPTKEYR:08X} 0x{OPT_KEYS[1]:08X}",
        f"mww 0x{FLASH_OPTCR:08X} 0x{value:08X}",
        f"mww 0x{FLASH_OPTCR:08X} 0x{value | OPTCR_START:08X}",
        "vmxdeck_wait_flash",
        f"mww 0x{FLASH_OPTCR:08X} 0x{value | OPTCR_LOCK:08X}",
    ]


def openocd_script(image: Path, speed_khz: int) -> str:
    """The Tcl the install runs once OpenOCD has the probe and the target."""
    path = image.resolve().as_posix()
    lines = [
        f"adapter speed {speed_khz}",
        "proc vmxdeck_wait_flash {} {",
        "    for {set i 0} {$i < 500} {incr i} {",
        f"        if {{([mrw 0x{FLASH_SR:08X}] & 0x{SR_BSY:X}) == 0}} {{ return }}",
        "        sleep 10",
        "    }",
        '    echo "The flash stayed busy"; shutdown error',
        "}",
        "proc vmxdeck_check_options {want what} {",
        f"    set got [expr {{[mrw 0x{FLASH_OPTCR:08X}] & 0x{OPTCR_FIELDS:08X}}}]",
        "    if {$got != $want} {",
        '        echo [format "Option bytes %s: OPTCR fields 0x%08X, expected 0x%08X" $what $got $want]',
        "        shutdown error",
        "    }",
        "}",
        "init",
        "reset halt",
        # Never touch a chip with read protection: changing RDP from level 1
        # erases it, and level 2 is permanent.
        f"if {{(([mrw 0x{FLASH_OPTCR:08X}] >> 8) & 0xFF) != 0x{RDP_LEVEL_0:02X}}} {{",
        '    echo "This chip has read protection (RDP not level 0): not installing"',
        "    shutdown error",
        "}",
        'echo "Removing write protection"',
        *program_options(OPTCR_UNPROTECTED),
        f"vmxdeck_check_options 0x{OPTCR_UNPROTECTED & OPTCR_FIELDS:08X} unprotected",
        "flash probe 0",
        'echo "Erasing and writing the full image"',
        "stm32f2x mass_erase 0",
        f"program {{{path}}} verify",
        'echo "Setting the option bytes: WRP 0-2, BOR 3, RDP 0, software watchdog"',
        "reset halt",
        *program_options(OPTCR_INSTALLED),
        f"vmxdeck_check_options 0x{OPTCR_INSTALLED & OPTCR_FIELDS:08X} installed",
        'echo "Installed. Starting the deck."',
        "reset run",
        "shutdown",
    ]
    return "\n".join(lines) + "\n"


def openocd_command(openocd: str, probe: str, script: Path) -> list[str]:
    interface, transport = PROBES[probe]
    return [openocd, "-f", interface, "-c", f"transport select {transport}",
            "-f", "target/stm32f4x.cfg", "-f", str(script)]


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--image", required=True,
                        help="the full image (vmxdeck-firmware-<v>-blackpill-f411-full.hex)")
    parser.add_argument("--probe", choices=sorted(PROBES), default="cmsis-dap")
    parser.add_argument("--openocd", default=None, help="OpenOCD (default: the one on PATH)")
    parser.add_argument("--speed", type=int, default=1000, help="SWD clock in kHz")
    parser.add_argument("--dry-run", action="store_true", help="print what would run, and stop")
    args = parser.parse_args(argv)

    image = Path(args.image)
    if not image.is_file() or image.suffix.lower() != ".hex":
        print(f"install_bootloader: not a .hex file: {image}", file=sys.stderr)
        return 2
    script_text = openocd_script(image, args.speed)
    openocd = args.openocd or shutil.which("openocd") or "openocd"
    with tempfile.TemporaryDirectory(prefix="vmxdeck-install-") as work:
        script = Path(work) / "install.tcl"
        script.write_text(script_text)
        command = openocd_command(openocd, args.probe, script)
        if args.dry_run:
            print(" ".join(command))
            print(script_text, end="")
            return 0
        if not (args.openocd or shutil.which("openocd")):
            print("install_bootloader: OpenOCD not found (macOS: brew install open-ocd; "
                  "Linux: sudo apt install openocd; or --openocd PATH)", file=sys.stderr)
            return 2
        print(f"Installing {image.name} with a {args.probe} probe. Don't unplug the deck.")
        result = subprocess.run(command)
    if result.returncode != 0:
        print("install_bootloader: OpenOCD failed; nothing is lost: run it again "
              "(the deck stays recoverable over SWD).", file=sys.stderr)
        return 1
    print("Done: the deck runs the bootloader, which starts the app. Updates now go over USB.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
