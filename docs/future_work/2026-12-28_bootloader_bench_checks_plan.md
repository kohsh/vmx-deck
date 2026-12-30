# Bootloader Bench Checks Plan

**Status:** in progress (2026-12-30). HW-07 passed, and the mid-upload part of HW-05/HW-06, on the
maintainer's Black Pill with VMX Deck 0.8.3, its bootloader (which reports 0.1.0) and the 0.8.3
macOS app. After the reinstall over USB the new image confirmed itself ("Bootloader: image
confirmed" on the debug console, which works through the ST-Link). Left: the rest of HW-05/HW-06 (the cable pulled at the consent prompt and during
`FINISH`), HW-13 (no time recorded yet), HW-09, HW-08, HW-10, HW-11, HW-12, HW-14, HW-01, and
HW-04 at a Windows PC. It needs a deck, and somebody at it: nothing here can be done in simulation.

What is left of [the bootloader's validation](../agent_archive/2026-12-14_bootloader_validation_plan.md),
whose simulated part is done. The IDs are those of
[Embr Boot's design](https://github.com/kohsh/embr/blob/main/docs/design/embr_boot_design.md), section 9.
HW-02 and HW-03 passed on 2026-12-14. All of it is for the deck's Black Pill, with the ST-Link at hand.

| ID | Check | Needs | Result |
| :-- | :-- | :-- | :-- |
| HW-01 | Recovery: reach the ROM bootloader over USART1 and USB DFU | A USB-serial adapter on PA9/PA10 | |
| HW-04 | Update from the Windows tray app, twice; no driver install | A Windows PC | |
| HW-05, HW-06 | Pull the cable at the consent prompt, mid-upload, and during `FINISH` | | Mid-upload passed, 2026-12-30, 0.8.3: plugged in again, the deck waits in update mode and a second try works. At the prompt and during `FINISH`: to do |
| HW-07 | Hold the knob while plugging in: update mode, then back after 30 s | | Passed, 2026-12-30, 0.8.3 |
| HW-08 | The hang test build: three resets, then update mode | The `HANG` test app, signed with the test key | |
| HW-09 | Ten updates in a row | | |
| HW-10 | Program zeroes over a torn word | Cutting a program with the ST-Link | |
| HW-11 | Halt in the debugger for 30 s: no watchdog reset | | |
| HW-12 | Erase sector 0, then recover over USART alone | HW-01 first | |
| HW-13 | Time an update (under 20 s) and a cold boot | | To do: an update over USB from the macOS app's Devices tab worked, 2026-12-30, 0.8.3, but wasn't timed |
| HW-14 | 1,000 random power cuts during updates | The power-cut rig (design D12), optional | |

## Order

1. What needs nothing new: HW-05 to HW-09, HW-11 and HW-13. They exercise what users run today.
2. Recovery: HW-01, then HW-12 and HW-10.
3. HW-04 on a Windows PC, and HW-14 if the rig gets built.

Record each result in the table as it lands.
