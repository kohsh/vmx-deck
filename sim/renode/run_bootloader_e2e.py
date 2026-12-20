#!/usr/bin/env python3
"""
Bootloader end-to-end test in Renode (Embr's docs/design/embr_boot_design.md).

Runs Embr Boot's scenarios (embr.renode.boot_e2e, E1-E9) on the selected deck
board (`stm32f411ce_blackpill`, `stm32g474ce_weact`, `rp2350_pico2_arm`,
`rp2350_pico2_riscv`, `esp32p4_pico` or `esp32s3_feather`, where update mode is the `factory`
app and the slot's body the `ota_0` app), driven by embr_boot_tool over the emulated USB cable,
with the deck's test apps (vmxdeck_test_app_<kind>.bin) packed and signed with
the test key:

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

  E10 the deck's app (client, linked for the slot): installed after the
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
      with the test key is refused, and the installed image stays, and a
      cross-board package (F411 <-> G474, RP2350 ARM <-> RISC-V, ESP32-P4 ->
      F411, ESP32-S3 -> ESP32-P4) is refused. With --release-key (the
      real seed, kept offline; never in CI), a package signed with it installs
      and runs.

Usage: python3 sim/renode/run_bootloader_e2e.py [--board BOARD]
           [--firmware-dir DIR] [--client-bin PATH] [--fwtool PATH]
           [--server PATH] [--release-key SEED]
"""

from __future__ import annotations

import argparse
import socket
import subprocess
import sys
import time
from pathlib import Path
from typing import Callable

sys.path.insert(0, str(Path(__file__).resolve().parent))
import deck_firmware  # noqa: E402

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from embr_paths import import_embr, renode_path_add  # noqa: E402

import_embr()
from embr.renode.boot_e2e import (  # noqa: E402
    DATA_PORT,
    EMULATOR_RESPONSE_TIMEOUT_MS,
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


def pack_with_key(bench: Bench, body: Path, version: str, key: Path, key_id: int,
                  board_id: str | None = None, load_address: str | None = None) -> Path:
    """Packs the deck's @p body as @p version, signed with @p key as key ID
    @p key_id (Bench.pack always uses key ID 0)."""
    bid = board_id or bench.board.board_id
    laddr = load_address or bench.board.load_address
    out = bench.work / f"client-{version}-key{key_id}-{bid}.embr"
    result = bench.run(
        "pack", "--in", str(body), "--out", str(out), "--version", version,
        "--key", str(key), "--key-id", str(key_id), "--board-id", bid,
        "--load-address", laddr,
    )
    if "package" not in result:
        raise RuntimeError(f"pack failed: {result['_text']}")
    return out


def deck_scenarios(client_bin: Path, server: Path, board_name: str,
                   release_key: Path | None,
                   response_timeout_ms: int = EMULATOR_RESPONSE_TIMEOUT_MS) -> Callable[[Bench, Renode], None]:
    other_board_map = {
        "stm32f411ce_blackpill": "stm32g474ce_weact",
        "stm32g474ce_weact": "stm32f411ce_blackpill",
        "rp2350_pico2_arm": "rp2350_pico2_riscv",
        "rp2350_pico2_riscv": "rp2350_pico2_arm",
        "esp32p4_pico": "stm32f411ce_blackpill",
        "esp32s3_feather": "esp32p4_pico",
    }
    other_board = other_board_map.get(board_name, "stm32f411ce_blackpill")
    other_board_id, other_load_addr = deck_firmware.board_flash_params(other_board)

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
             "--response-timeout-ms", str(response_timeout_ms)],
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

        print("E14 the release key's slot and cross-board refusal")
        claims_release = pack_with_key(bench, client_bin, "12.0.0", bench.board.key, 1)
        result = bench.update(claims_release)
        bench.check("E14 key ID 1 signed with the test key is refused",
                    result.get("result") == "error" and
                    "signature" in result.get("error", ""), result["_text"])
        wrong_board = pack_with_key(
            bench, client_bin, "12.0.0", bench.board.key, 0,
            board_id=other_board_id, load_address=other_load_addr,
        )
        wrong_result = bench.update(wrong_board)
        bench.check(f"E14 cross-board ({other_board}) package is refused",
                    wrong_result.get("result") == "error" and
                    "board" in wrong_result.get("error", ""), wrong_result["_text"])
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
    parser.add_argument("--board", default=deck_firmware.DEFAULT_BOARD,
                        choices=sorted(deck_firmware.BOARD_PRESET_PREFIX))
    parser.add_argument("--firmware-dir", default=None)
    parser.add_argument("--client-bin", default=None)
    parser.add_argument("--fwtool",
                        default=str(repo / "build/host-debug/_embr/src/boot/tool/embr_boot_tool"))
    parser.add_argument("--server", default=str(repo / "build/host-debug/src/server/server"))
    parser.add_argument("--release-key", default=None,
                        help="the release signing seed, to also install a release-signed image")
    args = parser.parse_args()

    default_build = deck_firmware.default_build_dir(args.board, "release")
    firmware = Path(args.firmware_dir) if args.firmware_dir else (default_build / "src/bootloader/firmware")
    client_bin = Path(args.client_bin) if args.client_bin else (default_build / "src/client/client.bin")
    if not client_bin.exists():
        print(f"missing: {client_bin}", file=sys.stderr)
        return 2
    board_id, load_address = deck_firmware.board_flash_params(args.board)
    renode_vars = deck_firmware.board_renode_vars(args.board)
    expected_opt = (
        "0xaa0007"
        if args.board == "stm32f411ce_blackpill"
        else ("0x3000000" if args.board.startswith("rp2350_") else None)
    )
    response_timeout_ms = EMULATOR_RESPONSE_TIMEOUT_MS
    if args.board.startswith("rp2350_"):
        reset_cause_addr = "0x4010002C"
        reset_cause_pin = "0x00040000"
    elif args.board == "esp32p4_pico":
        # LP_CLKRST_RESET_CAUSE through the LP_AON twin: POWERON on both cores.
        reset_cause_addr = "0x50111010"
        reset_cause_pin = "0x4080"
        # The twin runs the real mask ROM and two harts in serial: on a loaded
        # host it falls well behind the Cortex-M twins (as in Embr's profile).
        response_timeout_ms = 20000
    elif args.board == "esp32s3_feather":
        # RTC_CNTL_RESET_STATE through the RTC_CNTL twin: POWERON on both cores.
        reset_cause_addr = "0x60008038"
        reset_cause_pin = "0x41"
        # The real mask ROM and two Xtensa cores in serial, like the ESP32-P4.
        response_timeout_ms = 20000
    else:
        reset_cause_addr = "0x60000004"
        reset_cause_pin = "0x04000000"
    # On ESP32 Renode loads the bootloader's merged flash image (ESP-IDF's
    # 2nd-stage bootloader, the partition table and update mode).
    bootloader_elf = firmware / "bootloader/vmxdeck_bootloader.elf"
    board = BootBoard(
        renode_script=f"{renode_path_add()}; {renode_vars}; include @sim/renode/vmxdeck_client_usb.resc",
        bootloader_elf=(
            deck_firmware.bootloader_image(bootloader_elf, args.board)
            if args.board in deck_firmware.FLASH_IMAGE_LOADER
            else bootloader_elf
        ),
        test_app=lambda kind: firmware / f"test_app/vmxdeck_test_app_{kind}.bin",
        key=repo / "tests/bootloader/keys/test_signing_seed.hex",
        board_id=board_id,
        load_address=load_address,
        name=args.board,
        expected_option_bytes=expected_opt,
        reset_cause_address=reset_cause_addr,
        reset_cause_pin=reset_cause_pin,
        response_timeout_ms=response_timeout_ms,
    )
    return run(repo, board, Path(args.fwtool),
               extra=deck_scenarios(client_bin, Path(args.server), args.board,
                                    Path(args.release_key) if args.release_key else None,
                                    response_timeout_ms))


if __name__ == "__main__":
    sys.exit(main())
