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
import sys
from dataclasses import dataclass
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bootloader_packages  # noqa: E402
sys.path.insert(0, str(Path(__file__).resolve().parent / "renode"))
import deck_firmware  # noqa: E402
from embr.tour import Tour as _Tour  # noqa: E402  (bootloader_packages puts Embr on the path)
from embr.tour import run  # noqa: E402

REPO = Path(__file__).resolve().parents[1]

# The order of the panel's fault chooser (client_front_panel_sim UpdateFault).
FAULTS = ["NONE", "RESET", "POWER CUT", "DROP LINK", "HOST SLEEP", "CORRUPT FRAME", "CORRUPT DATA"]
IMAGES = [name for name, *_ in bootloader_packages.PACKAGES]

# How long things take in Renode (ms), with room to spare.
WAIT_INFO = 6000
WAIT_UPDATE = 26000
WAIT_REFUSED = 8000


@dataclass
class Tour(_Tour):
    """Embr's tour engine with the panel's update controls."""

    image: int = 0
    fault: int = 0
    deck_only: bool = False

    def choose_image(self, name: str) -> None:
        target = IMAGES.index(next(n for n in IMAGES if n.startswith(name)))
        self.image = self.cycle("next-image", self.image, target, len(IMAGES))

    def choose_fault(self, name: str) -> None:
        self.fault = self.cycle("next-fault", self.fault, FAULTS.index(name), len(FAULTS))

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
    parser.add_argument("--board", default=deck_firmware.DEFAULT_BOARD,
                        choices=sorted(deck_firmware.BOARD_PRESET_PREFIX))
    parser.add_argument("--snapshots", default=str(REPO / "build/bootloader-tour"), help="where snapshots go")
    parser.add_argument("--elf", default="")
    parser.add_argument("--list", action="store_true", help="print the steps and their times, and stop")
    parser.add_argument("--headless", action="store_true", help="no window (SDL's dummy driver); quit at the end")
    args = parser.parse_args()

    t = Tour(Path(args.snapshots))
    tour(t)
    if args.list:
        print("\n".join(t.listing()))
        return 0
    elf = args.elf or str(deck_firmware.default_bootloader_elf(args.board, "release"))
    emulator = [
        sys.executable,
        str(REPO / "sim/run_emulator.py"),
        "--mock-mixer",
        "--board",
        args.board,
        "--elf",
        elf,
    ]
    return run(t, emulator, REPO, args.headless)

if __name__ == "__main__":
    raise SystemExit(main())
