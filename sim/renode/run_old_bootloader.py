#!/usr/bin/env python3
"""
A deck that still has the first bootloader, 0.5.0's, updated with today's firmware and tools, on
the emulated Black Pill.

A deck keeps the bootloader it was installed with, so today's apps and packages have to work with
the oldest one in use. The Black Pill starts from v0.5.0's full image as the release shipped it
(its bootloader, 0.1.0, with 0.5.0's app in the slot), loaded alone so that its own code runs:

  O1  the 0.5.0 deck runs, and its bootloader says 0.1.0
  O2  today's firmware installs, runs and confirms itself; the bootloader still says 0.1.0
  O3  a version that used up its three trial starts installs again (0.6.3: the updater asks an
      older bootloader to erase first, where it used to report success and change nothing)
  O4  an update cut while it erases, and another one at once: it waits for the erase and works
      (0.6.3)

v0.5.0's full image comes from its GitHub release, once, and has to have the checksum below.

Usage: python3 sim/renode/run_old_bootloader.py [--firmware-dir DIR] [--client-bin PATH]
           [--fwtool PATH]
"""

from __future__ import annotations

import argparse
import dataclasses
import hashlib
import subprocess
import sys
import tempfile
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import deck_firmware  # noqa: E402
import run_bootloader_e2e as e2e  # noqa: E402  (puts Embr's Python on the path)

from embr.e2e import find_renode  # noqa: E402
from embr.renode.boot_e2e import Bench, Renode, suite_ports, wait_info  # noqa: E402

REPO = Path(__file__).resolve().parents[2]
BOARD = "stm32f411ce_blackpill"

#: The first release with a bootloader: its full image, and its SHA-256.
OLD_URL = ("https://github.com/kohsh/vmx-deck/releases/download/v0.5.0/"
           "vmxdeck-firmware-0.5.0-blackpill-f411-full.hex")
OLD_SHA256 = "cc95ab33c890024ebb76970c0a8119f315cb1bfd236af8f78e2df923b17703ef"
OLD_BOOTLOADER = "0.1.0"
#: How long a check waits for the app, in the emulated deck's time.
APP_TIMEOUT_S = 240


def old_image() -> Path:
    path = REPO / "build/old-bootloader" / OLD_URL.rsplit("/", 1)[1]
    if not path.is_file():
        path.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(OLD_URL, timeout=60) as reply:
            data = reply.read()
        if hashlib.sha256(data).hexdigest() != OLD_SHA256:
            raise SystemExit(f"{OLD_URL} isn't what v0.5.0 shipped")
        path.write_bytes(data)
    if hashlib.sha256(path.read_bytes()).hexdigest() != OLD_SHA256:
        raise SystemExit(f"{path} isn't what v0.5.0 shipped: delete it")
    return path


def runs_confirmed(renode: Renode) -> bool:
    """The app runs under the bootloader and has confirmed itself."""
    renode.open_port()
    want = e2e.CAP_BOOTLOADER | e2e.CAP_CONFIRMED
    caps = e2e.wait_caps(want, APP_TIMEOUT_S, renode.data_port)
    return caps >= 0 and (caps & want) == want


def scenarios(bench: Bench, renode: Renode, client_bin: Path) -> None:
    print("O1 the 0.5.0 deck")
    renode.open_port()
    bench.check("O1 0.5.0's app runs: CLIENT_HELLO over USB", bool(e2e.read_hello(port=renode.data_port)),
                "no CLIENT_HELLO frame")
    renode.touch()
    info = wait_info(bench, renode, "requested", 90)
    bench.check(f"O1 the bootloader says {OLD_BOOTLOADER}, the app 0.5.0",
                info.get("bootloader") == OLD_BOOTLOADER and info.get("app_version") == "0.5.0",
                info["_text"])

    print("O2 today's firmware")
    today = bench.pack("client", "20.0.0", body=client_bin)
    result = bench.update(today)
    bench.check("O2 update", result.get("result") == "ok", result["_text"])
    bench.check("O2 it runs and confirms itself", runs_confirmed(renode), "not confirmed")
    renode.touch()
    info = wait_info(bench, renode, "requested", 90)
    bench.check(f"O2 the bootloader still says {OLD_BOOTLOADER}, the app 20.0.0",
                info.get("bootloader") == OLD_BOOTLOADER and info.get("app_version") == "20.0.0",
                info["_text"])

    print("O3 a version that used up its trial starts, installed again")
    trial = bench.pack("client", "21.0.0", body=client_bin)
    result = bench.update(trial)
    bench.check("O3 update", result.get("result") == "ok", result["_text"])
    for start in range(3):
        hello = e2e.hello_at_start(renode)
        caps = e2e.hello_caps(hello)
        bench.check(f"O3 trial start {start + 1}, not confirmed yet",
                    caps >= 0 and (caps & e2e.CAP_CONFIRMED) == 0, f"caps={caps}")
        renode.monitor("machine Reset")
    info = wait_info(bench, renode, "failed-trials", 90)
    bench.check("O3 update mode after three trials", info.get("trials_used") == "3", info["_text"])
    result = bench.update(trial)
    bench.check("O3 the same version again", result.get("result") == "ok", result["_text"])
    bench.check("O3 it runs and confirms itself", runs_confirmed(renode), "not confirmed")

    print("O4 an update cut while it erases, and another one at once")
    renode.touch()
    wait_info(bench, renode, "requested", 90)
    cut = bench.pack("client", "22.0.0", body=client_bin)
    upload = subprocess.Popen(
        [str(bench.fwtool), "update", str(cut), "--force-erase", "--port", bench.port(),
         *bench.tool_options()],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
    )
    assert upload.stdout
    bCut = False
    for line in upload.stdout:
        if "stage=erasing" in line:
            renode.monitor("machine Reset")
            bCut = True
            break
    bench.wait(upload, 60)
    bench.check("O4 cut while erasing", bCut, "the update never said stage=erasing")
    result = bench.update(cut)
    bench.check("O4 the next update", result.get("result") == "ok", result["_text"])
    bench.check("O4 it runs and confirms itself", runs_confirmed(renode), "not confirmed")
    renode.touch()
    info = wait_info(bench, renode, "requested", 90)
    bench.check(f"O4 the bootloader still says {OLD_BOOTLOADER}, the app 22.0.0",
                info.get("bootloader") == OLD_BOOTLOADER and info.get("app_version") == "22.0.0",
                info["_text"])


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[1])
    parser.add_argument("--firmware-dir", type=Path, default=None,
                        help="today's bootloader build (its ELF only names the board's Renode files)")
    parser.add_argument("--client-bin", type=Path, default=None)
    parser.add_argument("--fwtool", type=Path, default=deck_firmware.DEFAULT_FWTOOL)
    args = parser.parse_args()

    build = deck_firmware.default_build_dir(BOARD, "release")
    firmware = args.firmware_dir or build / "src/bootloader/firmware"
    client = args.client_bin or build / "src/client/client.bin"
    missing = deck_firmware.missing(args.fwtool, client, firmware / "bootloader/vmxdeck_bootloader.elf", BOARD)
    if missing:
        print("missing: " + ", ".join(map(str, missing)), file=sys.stderr)
        return 2
    image = old_image().resolve().as_posix()
    board = e2e.boot_board(BOARD, firmware)
    board = dataclasses.replace(board, renode_script=board.renode_script.replace(
        "include @sim/renode/vmxdeck_client_usb.resc",
        f"$fullHex=@{image}; $loader=@sim/renode/load_full_hex.resc; include @sim/renode/vmxdeck_client_usb.resc"))

    renode = Renode(REPO, find_renode(REPO), board, *suite_ports())
    with tempfile.TemporaryDirectory() as tmp:
        bench = Bench(args.fwtool, board, Path(tmp), renode.data_port, renode)
        try:
            scenarios(bench, renode, client)
        except Exception as exc:  # noqa: BLE001 - report, then show the log
            bench.failures.append(f"exception: {exc}")
            print(f"  [FAIL] {exc}")
        finally:
            print("\nEmulator timing:\n" + (renode.timing() or "  (no answer)"))
            renode.close()
    if bench.failures:
        print("\n--- Renode log tail ---", file=sys.stderr)
        print("".join(renode.log[-60:]), file=sys.stderr)
        print(f"\nFAILED: {', '.join(bench.failures)}")
        return 1
    print("\nAll old-bootloader scenarios passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
