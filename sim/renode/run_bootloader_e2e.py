#!/usr/bin/env python3
"""
Bootloader end-to-end test in Renode (docs/future_work/usb_bootloader_plan.md).

Runs Embr Boot's scenarios (embr.renode.boot_e2e, E1-E9) on the deck's board:
vmxdeck_bootloader.elf on the emulated STM32F411 (vmxdeck_client_usb.resc,
with Embr's stricter EmbrStm32F4Flash and the USB OTG_FS model), driven by
embr_boot_tool over the emulated USB cable, with the deck's test apps
(vmxdeck_test_app_<kind>.bin) packed and signed with the test key:

  E1  a fresh board: update mode, reason no-app
  E2  first install (GOOD 1.0.0): the app boots, confirms itself, answers
  E3  the 1200-baud touch: update mode, reason requested, app still valid
  E4  upgrade to GOOD 1.1.0 from there
  E5  a package signed by an unknown key with a known key ID: refused, the
      installed app untouched
  E6  a reset in the middle of the upload: the next update resumes it
  E7  a HANG app: three watchdog-reset trials, then update mode (failed-trials)
  E8  a LATE app (confirms, then crashes): five crashes, then update mode
      (crash-loop) with the fault recorded
  E9  recovery from the crash loop with GOOD 1.2.0

and then the deck's own:

  E10 the deck's app (client_slot, linked for the slot): installed after the
      touch, started by the bootloader, and saying CLIENT_HELLO over USB
  E11 the deck's app keeps the bootloader's watchdog fed and confirms itself
      after 10 s healthy (CLIENT_HELLO's capability bits; the watchdog is 8 s,
      so a confirmed image proves the feeding)
  E12 the deck's own 1200-baud touch handler: update mode, reason requested,
      with the deck's image still installed and confirmed
  E13 the host's own updater: `server --update-firmware` installs the deck's
      image as 11.0.0 from update mode (DeckFirmwareUpdate over tcp:, the
      deck's USB port in emulation), and the deck runs it
  E14 the release key's slot (ID 1): a package that claims it but is signed
      with the test key is refused, and the installed image stays. With
      --release-key (the real seed, kept offline; never in CI), a package
      signed with it installs and runs.

A fault or a stuck task in the deck's app can't be injected here: the
boot_app host tests (A06, A11) and Embr's E7/E8 cover those paths.

Usage: python3 sim/renode/run_bootloader_e2e.py [--firmware-dir DIR]
           [--client-bin PATH] [--fwtool PATH] [--server PATH]
           [--release-key SEED]
"""

from __future__ import annotations

import argparse
import socket
import subprocess
import sys
import time
from pathlib import Path
from typing import Callable

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from embr_paths import import_embr, renode_path_add  # noqa: E402

import_embr()
from embr.renode.boot_e2e import (  # noqa: E402
    DATA_PORT,
    Bench,
    BootBoard,
    Renode,
    run,
    wait_info,
)

# vmxDeckHeader_t: version, then msgType (vmx_serial_if.h).
MSG_CLIENT_HELLO = 0x01
# CLIENT_HELLO's capabilities: after the 6-byte header, u16 maxFrameSize and
# u16 requestedPeakPeriodMs, a little-endian u32 (VMXDECK_CLIENT_CAP_*).
HELLO_CAPS_OFFSET = 10
CAP_BOOTLOADER = 1 << 0
CAP_CONFIRMED = 1 << 1


def cobs_decode(data: bytes) -> bytes:
    """Undoes COBS byte stuffing (one frame, without its 0x00 delimiter)."""
    out = bytearray()
    i = 0
    while i < len(data):
        code = data[i]
        if code == 0:
            return b""
        out += data[i + 1:i + code]
        i += code
        if code < 0xFF and i < len(data):
            out.append(0)
    return bytes(out)


def read_hello(timeout_s: float = 60) -> bytes:
    """The first deck packet (COBS-decoded, CRC included) whose header says
    CLIENT_HELLO, or b"" if none arrives within @p timeout_s."""
    deadline = time.time() + timeout_s
    buf = b""
    try:
        with socket.create_connection(("127.0.0.1", DATA_PORT), timeout=2) as s:
            s.settimeout(1)
            while time.time() < deadline:
                try:
                    chunk = s.recv(512)
                except socket.timeout:
                    continue
                if not chunk:
                    break
                buf += chunk
                while b"\x00" in buf:
                    frame, buf = buf.split(b"\x00", 1)
                    packet = cobs_decode(frame)
                    if len(packet) >= 2 and packet[1] == MSG_CLIENT_HELLO:
                        return packet
    except OSError:
        pass
    return b""


def hello_caps(packet: bytes) -> int:
    """CLIENT_HELLO's capability bits, or -1 if @p packet is too short."""
    if len(packet) < HELLO_CAPS_OFFSET + 4:
        return -1
    return int.from_bytes(packet[HELLO_CAPS_OFFSET:HELLO_CAPS_OFFSET + 4], "little")


def wait_caps(want: int, timeout_s: float) -> int:
    """Reads CLIENT_HELLOs (one every 500 ms while no host answers) until
    their capabilities include @p want; returns the last seen."""
    deadline = time.time() + timeout_s
    caps = -1
    while time.time() < deadline:
        caps = hello_caps(read_hello(timeout_s=10))
        if caps >= 0 and (caps & want) == want:
            break
    return caps


def pack_with_key(bench: Bench, body: Path, version: str, key: Path, key_id: int) -> Path:
    """Packs the deck's @p body as @p version, signed with @p key as key ID
    @p key_id (Bench.pack always uses key ID 0)."""
    out = bench.work / f"client-{version}-key{key_id}.embr"
    result = bench.run(
        "pack", "--in", str(body), "--out", str(out), "--version", version,
        "--key", str(key), "--key-id", str(key_id), "--board-id", bench.board.board_id,
        "--load-address", bench.board.load_address,
    )
    if "package" not in result:
        raise RuntimeError(f"pack failed: {result['_text']}")
    return out


def deck_scenarios(client_bin: Path, server: Path,
                   release_key: Path | None) -> Callable[[Bench, Renode], None]:
    def e10(bench: Bench, renode: Renode) -> None:
        print("E10 the deck's own app")
        client = bench.pack("client", "10.0.0", body=client_bin)
        renode.touch()
        info = wait_info(bench, renode, "requested", 90)
        bench.check("E10 update mode after the touch", info.get("reason") == "requested",
                    info["_text"])
        result = bench.update(client)
        bench.check("E10 update", result.get("result") == "ok", result["_text"])
        renode.open_port()
        bench.check("E10 the deck's app runs: CLIENT_HELLO over USB", bool(read_hello()),
                    "no CLIENT_HELLO frame")

        print("E11 the deck's app feeds the watchdog and confirms itself")
        caps = hello_caps(read_hello())
        bench.check("E11 running under the bootloader, on trial",
                    caps >= 0 and (caps & CAP_BOOTLOADER) != 0 and (caps & CAP_CONFIRMED) == 0,
                    f"caps={caps}")
        caps = wait_caps(CAP_BOOTLOADER | CAP_CONFIRMED, 240)
        bench.check("E11 confirmed after 10 s healthy",
                    caps >= 0 and (caps & (CAP_BOOTLOADER | CAP_CONFIRMED))
                    == (CAP_BOOTLOADER | CAP_CONFIRMED), f"caps={caps}")

        print("E12 the deck's own 1200-baud touch")
        renode.touch()
        info = wait_info(bench, renode, "requested", 90)
        bench.check("E12 update mode, requested", info.get("reason") == "requested",
                    info.get("_text", ""))
        bench.check("E12 the deck's image still installed, confirmed",
                    info.get("app_status") == "1" and info.get("app_version") == "10.0.0",
                    info.get("_text", ""))

        print("E13 server --update-firmware")
        client11 = bench.pack("client", "11.0.0", body=client_bin)
        out = subprocess.run(
            [str(server), "--update-firmware", str(client11), "--serial", bench.port(),
             "--response-timeout-ms", "5000"],
            capture_output=True, text=True, timeout=600,
        )
        text = out.stdout + out.stderr
        bench.check("E13 server --update-firmware succeeds",
                    out.returncode == 0 and "Updated to 11.0.0" in text, text)
        renode.open_port()
        bench.check("E13 the new image runs: CLIENT_HELLO over USB", bool(read_hello()),
                    "no CLIENT_HELLO frame")
        renode.touch()
        info = wait_info(bench, renode, "requested", 90)
        bench.check("E13 the bootloader reports 11.0.0",
                    info.get("app_version") == "11.0.0", info.get("_text", ""))

        print("E14 the release key's slot")
        claims_release = pack_with_key(bench, client_bin, "12.0.0", bench.board.key, 1)
        result = bench.update(claims_release)
        bench.check("E14 key ID 1 signed with the test key is refused",
                    result.get("result") == "error" and
                    "signature" in result.get("error", ""), result["_text"])
        info = bench.info()
        bench.check("E14 the installed image stays", info.get("app_version") == "11.0.0" and
                    info.get("app_status") not in (None, "0"), info["_text"])
        if release_key is None:
            print("  (no --release-key: a release-signed install is not tried)")
            return
        signed = pack_with_key(bench, client_bin, "12.0.0", release_key, 1)
        result = bench.update(signed)
        bench.check("E14 a release-signed package installs",
                    result.get("result") == "ok", result["_text"])
        renode.open_port()
        bench.check("E14 the release-signed image runs: CLIENT_HELLO over USB",
                    bool(read_hello()), "no CLIENT_HELLO frame")

    return e10


def main() -> int:
    repo = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[1])
    parser.add_argument("--firmware-dir",
                        default=str(repo / "build/firmware-release/src/bootloader/firmware"))
    parser.add_argument("--client-bin",
                        default=str(repo / "build/firmware-release/src/client/client_slot.bin"))
    parser.add_argument("--fwtool",
                        default=str(repo / "build/host-debug/_embr/src/boot/tool/embr_boot_tool"))
    parser.add_argument("--server", default=str(repo / "build/host-debug/src/server/server"))
    parser.add_argument("--release-key", default=None,
                        help="the release signing seed, to also install a release-signed image")
    args = parser.parse_args()

    firmware = Path(args.firmware_dir)
    client_bin = Path(args.client_bin)
    if not client_bin.exists():
        print(f"missing: {client_bin}", file=sys.stderr)
        return 2
    board = BootBoard(
        renode_script=f"{renode_path_add()}; include @sim/renode/vmxdeck_client_usb.resc",
        bootloader_elf=firmware / "bootloader/vmxdeck_bootloader.elf",
        test_app=lambda kind: firmware / f"test_app/vmxdeck_test_app_{kind}.bin",
        key=repo / "tests/bootloader/keys/test_signing_seed.hex",
        board_id="0x0F411B01",
    )
    return run(repo, board, Path(args.fwtool),
               extra=deck_scenarios(client_bin, Path(args.server),
                                    Path(args.release_key) if args.release_key else None))


if __name__ == "__main__":
    sys.exit(main())
