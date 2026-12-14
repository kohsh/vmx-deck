#!/usr/bin/env python3
"""
Bootloader end-to-end test in Renode (docs/future_work/usb_bootloader_plan.md).

Boots vmxdeck_bootloader.elf on the emulated STM32F411 (vmxdeck_client_usb.resc,
with Embr's stricter EmbrStm32F4Flash and the USB OTG_FS model) and drives it
with the test host, embr_boot_tool, over the emulated USB cable. The test apps
(vmxdeck_test_app_<kind>.bin) are packed and signed with the test key first.

The scenarios run in order on one machine, each starting from the state the
last one left, the way a deck lives through its updates:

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

Usage: python3 sim/renode/run_bootloader_e2e.py [--firmware-dir DIR] [--fwtool PATH]
"""

from __future__ import annotations

import argparse
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from embr_paths import renode_path_add  # noqa: E402

DATA_PORT = 19011
CMD_PORT = 19012
BOARD_ID = "0x0F411B01"
LOAD_ADDRESS = "0x08010200"


def find_renode(repo: Path) -> str:
    candidates = [
        shutil.which("renode"),
        str(repo / ".renode-portable" / "renode"),
        "/opt/homebrew/bin/renode",
        "/Applications/Renode.app/Contents/MacOS/renode",
    ]
    for c in candidates:
        if c and Path(c).exists():
            return c
    raise FileNotFoundError("Renode not found")


class Renode:
    """One Renode process running the bootloader machine."""

    def __init__(self, repo: Path, renode: str, elf: Path) -> None:
        self.log: list[str] = []
        script = f"{renode_path_add()}; $elf=@{elf}; include @sim/renode/vmxdeck_client_usb.resc"
        self.proc = subprocess.Popen(
            [renode, "--disable-xwt", "--console", "-e", script],
            cwd=repo, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, text=True,
        )
        threading.Thread(target=self._collect, daemon=True).start()
        deadline = time.time() + 60
        while time.time() < deadline:
            try:
                socket.create_connection(("127.0.0.1", CMD_PORT), timeout=1).close()
                return
            except OSError:
                time.sleep(0.5)
        raise RuntimeError("Renode didn't open the USB command port")

    def _collect(self) -> None:
        assert self.proc.stdout
        for line in self.proc.stdout:
            self.log.append(line)

    def monitor(self, command: str) -> None:
        assert self.proc.stdin
        self.proc.stdin.write(command + "\n")
        self.proc.stdin.flush()

    def usb(self, command: str) -> dict[str, int]:
        with socket.create_connection(("127.0.0.1", CMD_PORT), timeout=10) as s:
            s.sendall((command + "\n").encode())
            reply = b""
            while not reply.endswith(b"\n"):
                chunk = s.recv(256)
                if not chunk:
                    break
                reply += chunk
        return {k: int(v) for k, v in re.findall(r"(\w+)=(\d+)", reply.decode())}

    def open_port(self, timeout_s: float = 60) -> None:
        """Waits for the device to enumerate, then opens its port (DTR)."""
        deadline = time.time() + timeout_s
        while time.time() < deadline:
            if self.usb("state").get("configured") == 1:
                self.usb("open")
                time.sleep(0.5)
                return
            time.sleep(0.5)
        raise RuntimeError("the device never enumerated")

    def count(self, text: str) -> int:
        return sum(text in line for line in self.log)

    def close(self) -> None:
        try:
            self.monitor("quit")
            self.proc.wait(10)
        except Exception:
            self.proc.kill()


class Bench:
    def __init__(self, repo: Path, fwtool: Path, firmware: Path, work: Path) -> None:
        self.repo = repo
        self.fwtool = fwtool
        self.firmware = firmware
        self.work = work
        self.key = repo / "tests/bootloader/keys/test_signing_seed.hex"
        self.failures: list[str] = []

    def run(self, *args: str, timeout: float = 300) -> dict[str, str]:
        out = subprocess.run(
            [str(self.fwtool), *args], capture_output=True, text=True, timeout=timeout
        )
        text = out.stdout + out.stderr
        fields: dict[str, str] = {}
        for k, v in re.findall(r'(\w+)=("[^"]*"|\S+)', text):
            fields[k] = v.strip('"')
        fields["_text"] = text
        return fields

    def pack(self, kind: str, version: str, key: Path | None = None) -> Path:
        out = self.work / f"{kind}-{version}.embr"
        result = self.run(
            "pack", "--in", str(self.firmware / f"test_app/vmxdeck_test_app_{kind}.bin"),
            "--out", str(out), "--version", version, "--key", str(key or self.key),
            "--key-id", "0", "--board-id", BOARD_ID, "--load-address", LOAD_ADDRESS,
        )
        if "package" not in result:
            raise RuntimeError(f"pack failed: {result['_text']}")
        return out

    def port(self) -> str:
        return f"tcp:127.0.0.1:{DATA_PORT}"

    def info(self) -> dict[str, str]:
        return self.run("info", "--port", self.port(), timeout=60)

    def update(self, package: Path) -> dict[str, str]:
        return self.run("update", str(package), "--port", self.port())

    def ask_app(self, want: str = "kind=", timeout_s: float = 15) -> str:
        """The GOOD app's status line once it starts with @p want (it
        confirms itself 500 ms after starting), else the last one seen."""
        deadline = time.time() + timeout_s
        last = ""
        while time.time() < deadline:
            try:
                with socket.create_connection(("127.0.0.1", DATA_PORT), timeout=2) as s:
                    s.settimeout(2)
                    s.sendall(b"?")
                    line = b""
                    while not line.endswith(b"\n"):
                        chunk = s.recv(128)
                        if not chunk:
                            break
                        line += chunk
                    last = line.decode().strip() or last
                    if last.startswith(want):
                        return last
            except OSError:
                pass
            time.sleep(0.5)
        return last

    def check(self, name: str, ok: bool, detail: str) -> None:
        print(f"  [{'PASS' if ok else 'FAIL'}] {name}" + ("" if ok else f": {detail}"))
        if not ok:
            self.failures.append(name)


def wait_info(bench: Bench, renode: Renode, reason: str, timeout_s: float) -> dict[str, str]:
    """Reopens the port after resets until INFO reports @p reason."""
    deadline = time.time() + timeout_s
    info: dict[str, str] = {}
    while time.time() < deadline:
        try:
            renode.open_port(timeout_s=10)
        except RuntimeError:
            continue
        info = bench.info()
        if info.get("reason") == reason:
            return info
        time.sleep(1)
    return info


def scenarios(bench: Bench, renode: Renode) -> None:
    good100 = bench.pack("good", "1.0.0")
    good110 = bench.pack("good", "1.1.0")
    good120 = bench.pack("good", "1.2.0")
    hang = bench.pack("hang", "2.0.0")
    late = bench.pack("late", "3.0.0")
    stranger = bench.work / "stranger.hex"
    bench.run("keygen", "--out", str(stranger))
    forged = bench.pack("good", "9.9.9", key=stranger)

    print("E1 a fresh board")
    renode.open_port()
    info = bench.info()
    bench.check("E1 update mode, no app", info.get("reason") == "no-app", info["_text"])
    bench.check("E1 option bytes: WRP 0-2, BOR 3, RDP 0",
                info.get("option_bytes") == "0xaa0007", info["_text"])

    print("E2 first install")
    result = bench.update(good100)
    bench.check("E2 update", result.get("result") == "ok", result["_text"])
    renode.open_port()
    line = bench.ask_app("kind=GOOD version=01000000 confirmed=1")
    bench.check("E2 app runs, confirmed",
                line == "kind=GOOD version=01000000 confirmed=1 crashes=0", line)

    print("E3 the 1200-baud touch")
    renode.usb("touch")
    info = wait_info(bench, renode, "requested", 30)
    bench.check("E3 update mode, requested", info.get("reason") == "requested", info["_text"])
    bench.check("E3 app still there", info.get("app_version") == "1.0.0", info["_text"])

    print("E4 upgrade")
    result = bench.update(good110)
    bench.check("E4 update", result.get("result") == "ok", result["_text"])
    renode.open_port()
    line = bench.ask_app("kind=GOOD version=01010000 confirmed=1")
    bench.check("E4 new app runs", line.startswith("kind=GOOD version=01010000 confirmed=1"), line)

    print("E5 a package from an unknown key")
    renode.usb("touch")
    wait_info(bench, renode, "requested", 30)
    result = bench.update(forged)
    bench.check("E5 refused", result.get("result") == "error" and
                "signature" in result.get("error", ""), result["_text"])
    info = bench.info()
    bench.check("E5 old app intact", info.get("app_version") == "1.1.0" and
                info.get("app_status") not in (None, "0"), info["_text"])

    print("E6 a reset in the middle of the upload")
    erases = renode.count("Erased sector")
    upload = subprocess.Popen(
        [str(bench.fwtool), "update", str(good120), "--port", bench.port()],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
    )
    assert upload.stdout
    for out_line in upload.stdout:
        if "stage=writing" in out_line and "percent=5" not in out_line:
            renode.monitor("sysbus WriteDoubleWord 0x60000004 0x04000000")
            renode.monitor("machine Reset")
            break
    upload.wait(60)
    info = wait_info(bench, renode, "unfinished", 30)
    bench.check("E6 update mode, unfinished", info.get("reason") == "unfinished", info["_text"])
    erases_before = renode.count("Erased sector")
    result = bench.update(good120)
    bench.check("E6 resumed", result.get("result") == "ok" and result.get("resumed") == "yes",
                result["_text"])
    bench.check("E6 no erase on resume", renode.count("Erased sector") == erases_before,
                f"{erases_before} -> {renode.count('Erased sector')} (first upload: {erases})")
    renode.open_port()
    line = bench.ask_app("kind=GOOD version=01020000 confirmed=1")
    bench.check("E6 app runs", line.startswith("kind=GOOD version=01020000 confirmed=1"), line)

    print("E7 an app that hangs")
    renode.usb("touch")
    wait_info(bench, renode, "requested", 30)
    result = bench.update(hang)
    bench.check("E7 update", result.get("result") == "ok", result["_text"])
    info = wait_info(bench, renode, "failed-trials", 240)
    bench.check("E7 update mode after three trials", info.get("reason") == "failed-trials"
                and info.get("trials_used") == "3", info["_text"])

    print("E8 an app that confirms, then crashes")
    result = bench.update(late)
    bench.check("E8 update", result.get("result") == "ok", result["_text"])
    info = wait_info(bench, renode, "crash-loop", 120)
    bench.check("E8 crash loop", info.get("reason") == "crash-loop"
                and info.get("crash_count") == "5", info["_text"])
    bench.check("E8 fault recorded", info.get("last_fault", "0x0") != "0x0", info["_text"])

    print("E9 recovery")
    result = bench.update(good120)
    bench.check("E9 update", result.get("result") == "ok", result["_text"])
    renode.open_port()
    line = bench.ask_app("kind=GOOD version=01020000 confirmed=1 crashes=0")
    bench.check("E9 app runs, crash count cleared",
                line == "kind=GOOD version=01020000 confirmed=1 crashes=0", line)


def main() -> int:
    repo = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[1])
    parser.add_argument("--firmware-dir",
                        default=str(repo / "build/firmware-release/src/bootloader/firmware"))
    parser.add_argument("--fwtool",
                        default=str(repo / "build/host-debug/_embr/src/boot/tool/embr_boot_tool"))
    args = parser.parse_args()

    firmware = Path(args.firmware_dir)
    elf = firmware / "bootloader/vmxdeck_bootloader.elf"
    for path in (elf, Path(args.fwtool)):
        if not path.exists():
            print(f"missing: {path}", file=sys.stderr)
            return 2

    renode = Renode(repo, find_renode(repo), elf)
    with tempfile.TemporaryDirectory() as tmp:
        bench = Bench(repo, Path(args.fwtool), firmware, Path(tmp))
        try:
            scenarios(bench, renode)
        except Exception as exc:  # noqa: BLE001 - report, then show the log
            bench.failures.append(f"exception: {exc}")
            print(f"  [FAIL] {exc}")
        finally:
            renode.close()

    if bench.failures:
        print("\n--- Renode log tail ---", file=sys.stderr)
        print("".join(renode.log[-60:]), file=sys.stderr)
        print(f"\nFAILED: {', '.join(bench.failures)}")
        return 1
    print("\nAll bootloader e2e scenarios passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
