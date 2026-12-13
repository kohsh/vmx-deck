#!/usr/bin/env python3
"""
A narrated tour of the USB bootloader in the emulator.

Starts the emulator (sim/run_emulator.py) on the bootloader with the mock
mixer, then drives the front panel's host controls through every update
flow: installing, the 1200-baud touch, faults part way through and resuming,
the update button, crashing apps, and every reason the deck refuses an
image. Each step is captioned in the panel's window and saved as a snapshot.

  python3 sim/bootloader_tour.py                 # watch it (about 9 minutes)
  python3 sim/bootloader_tour.py --list          # print the steps and their times
  python3 sim/bootloader_tour.py --headless      # no window: snapshots only

Snapshots go to build/bootloader-tour/ (BMP). Add a scenario by appending to
tour() below: choose an image and a fault by name, press, wait, snap.
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bootloader_packages  # noqa: E402

REPO = Path(__file__).resolve().parents[1]
BOOTLOADER_ELF = "build/firmware-release/src/bootloader/firmware/bootloader/vmxdeck_bootloader.elf"

# The order of the panel's fault chooser (client_front_panel_sim UpdateFault).
FAULTS = ["NONE", "RESET", "POWER CUT", "DROP LINK", "HOST SLEEP", "CORRUPT FRAME", "CORRUPT DATA"]
IMAGES = [name for name, *_ in bootloader_packages.PACKAGES]

# How long things take in Renode (ms), with room to spare.
WAIT_INFO = 6000
WAIT_UPDATE = 26000
WAIT_REFUSED = 8000


@dataclass
class Tour:
    """Builds the panel's script: presses, captions and snapshots at times."""

    snapshot_dir: Path
    t: int = 4000
    image: int = 0
    fault: int = 0
    deck_only: bool = False
    args: list[str] = field(default_factory=list)
    steps: list[tuple[int, str]] = field(default_factory=list)
    shot: int = 0

    def _at(self, flag: str, value: str, t: int | None = None) -> None:
        self.args += [f"--panel-arg={flag}", f"--panel-arg={value}@{self.t if t is None else t}"]

    def press(self, action: str, wait: int = 0) -> None:
        self._at("--press", action)
        self.t += 20 + wait

    def wait(self, ms: int) -> None:
        self.t += ms

    def say(self, text: str) -> None:
        """A caption, shown from now on; also listed by --list."""
        self._at("--caption", text)
        self.steps.append((self.t, text))
        self.t += 1500  # time to read it before anything moves

    def snap(self, name: str) -> None:
        self.shot += 1
        self._at("--snapshot", str(self.snapshot_dir / f"{self.shot:02d}_{name}.bmp"))

    def choose_image(self, name: str) -> None:
        target = IMAGES.index(next(n for n in IMAGES if n.startswith(name)))
        steps = (target - self.image) % len(IMAGES)
        for _ in range(steps):
            self.press("next-image")
        self.image = target

    def choose_fault(self, name: str) -> None:
        target = FAULTS.index(name)
        for _ in range((target - self.fault) % len(FAULTS)):
            self.press("next-fault")
        self.fault = target

    def checks(self, deck_only: bool) -> None:
        if deck_only != self.deck_only:
            self.press("host-checks")
            self.deck_only = deck_only

    def update(self, image: str, fault: str = "NONE", wait: int = WAIT_UPDATE) -> None:
        self.choose_image(image)
        self.choose_fault(fault)
        self.press("update", wait)

    def info(self) -> None:
        self.press("info", WAIT_INFO)


def tour(t: Tour) -> None:
    t.say("An empty board: the bootloader has no app to start, so it waits for the computer.")
    t.info()
    t.snap("no_app")

    t.say("Install 1.0.0. The deck shows the erase and the upload; then the app starts.")
    t.update("01-good", wait=9000)
    t.snap("installing")
    t.wait(WAIT_UPDATE - 9000)
    t.snap("installed")

    t.say("The 1200-baud touch: the app restarts into the bootloader, as an updater asks it to.")
    t.press("touch", 6000)
    t.info()
    t.snap("touch")

    t.say("Update to 1.1.0, and cut the power halfway through the upload.")
    t.update("02-good", "POWER CUT", 22000)
    t.info()
    t.snap("power_cut")

    t.say("Try again with no fault: the deck kept what it had, so the upload resumes.")
    t.update("02-good", wait=24000)
    t.snap("resumed")

    t.say("Reset while holding the VOL knob: the update button, for when no app answers.")
    t.press("reset-vol", 15000)
    t.info()
    t.snap("button")

    t.say("Corrupt one write's data in a well-formed frame: only the deck's check of the whole image at the end catches it.")
    t.update("03-good", "CORRUPT DATA", 24000)
    t.snap("corrupt_data")

    t.say("Send it again: the resumed image fails its check, so the updater erases and starts over.")
    t.update("03-good", wait=45000)
    t.snap("corrupt_retried")

    t.say("An app that crashes as it starts (sent to the running app, which the updater touches into the bootloader first): after three tries the bootloader keeps the deck in update mode.")
    t.update("06-crash", wait=34000)  # with the touch: 2.0.0 is running
    t.info()
    t.snap("crash_app")

    t.say("A forged signature: the deck refuses it.")
    t.update("09-forged", wait=WAIT_REFUSED)
    t.snap("forged")

    t.say("Images the computer refuses first. Set CHECKS to DECK ONLY so each reaches the deck, which says why.")
    t.checks(True)
    t.update("10-wrong-board", wait=WAIT_REFUSED)
    t.snap("deck_wrong_board")
    t.update("11-wrong-address", wait=WAIT_REFUSED)
    t.snap("deck_wrong_address")
    t.update("12-too-large", wait=WAIT_REFUSED)
    t.snap("deck_too_large")
    t.update("13-needs-newer", wait=WAIT_REFUSED)
    t.snap("deck_needs_newer")

    t.say("With the computer checking again, a wrong-board image never leaves it.")
    t.checks(False)
    t.update("10-wrong-board", wait=5000)
    t.snap("host_wrong_board")

    t.say("An unsigned image, with no one at the knob: the deck asks; when the computer stops waiting, it refuses it.")
    t.update("08-unsigned", wait=9000)
    t.snap("consent_asked")
    t.wait(74000)  # the computer gives up after 70 s; Renode runs slower than that
    t.snap("consent_timed_out")

    t.say("Send it again; this time the tour presses the VOL knob to accept it.")
    t.update("08-unsigned", wait=9000)
    t.press("vol-knob", 26000)
    t.snap("consent_given")

    t.say("End of the tour. Close the window to stop the emulator.")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--snapshots", default=str(REPO / "build/bootloader-tour"), help="where snapshots go")
    parser.add_argument("--elf", default=str(REPO / BOOTLOADER_ELF))
    parser.add_argument("--list", action="store_true", help="print the steps and their times, and stop")
    parser.add_argument("--headless", action="store_true", help="no window (SDL's dummy driver); quit at the end")
    args = parser.parse_args()

    snapshot_dir = Path(args.snapshots)
    t = Tour(snapshot_dir)
    tour(t)
    if args.list:
        for at, text in t.steps:
            print(f"{at // 60000}:{at // 1000 % 60:02d}  {text}")
        print(f"{t.t // 60000}:{t.t // 1000 % 60:02d}  (end)")
        return 0

    snapshot_dir.mkdir(parents=True, exist_ok=True)
    for old in snapshot_dir.glob("*.bmp"):
        old.unlink()
    env = dict(os.environ)
    command = [sys.executable, str(REPO / "sim/run_emulator.py"), "--mock-mixer", "--elf", args.elf, *t.args]
    if args.headless:
        env["SDL_VIDEODRIVER"] = "dummy"
        command += ["--panel-arg=--quit-after", f"--panel-arg={t.t + 2000}"]
    print(f"[tour] {len(t.steps)} steps, about {t.t // 60000} min {t.t // 1000 % 60} s; snapshots in {snapshot_dir}")
    return subprocess.run(command, cwd=REPO, env=env).returncode


if __name__ == "__main__":
    raise SystemExit(main())
