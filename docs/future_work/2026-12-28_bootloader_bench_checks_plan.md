# Bootloader Bench Checks Plan

**Status:** in progress (2026-12-30). On the maintainer's Black Pill, with VMX Deck 0.8.3 and its
bootloader (which reports 0.1.0): HW-07 passed; five updates interrupted by a reset recovered (a
reset through the ST-Link, not a cable pull or power cut); an update's time is within HW-13's
limit. Left: HW-05/HW-06 with a real cable pull or power cut (at the consent prompt, mid-upload,
at 99 % and during `FINISH`), the cold boot of HW-13, HW-09, HW-08, HW-10, HW-11, HW-12, HW-14,
HW-01, and HW-04 at a Windows PC. It needs a deck, and somebody at it: nothing here can be done in
simulation.

That deck's bootloader said 0.1.0 but was 0.8.3's, with every fix up to then; releases from 0.8.4
carry bootloader 0.1.1 ([Releasing](../topics/releasing.md#the-bootloaders-version)). The results
below are for that bootloader. Later on 2026-12-30 the whole flash was erased and the deck got
bootloader 0.1.1 and the firmware that became 0.8.5 (a local build of `feat/diagnostics-pages`,
on Embr 5.0.0) over the ST-Link; the read-back matched and the image is confirmed. The new
Diagnostics pages (scroll bar, stacks in bytes, the heap "not used") were seen on it. None of the
interrupted updates has been repeated with 0.1.1 yet.

On 2026-12-30, also: a reinstall of 0.8.3 over 0.8.3 from the 0.8.3 macOS app's Devices tab
worked, with "Bootloader: image confirmed" on the debug console, which works through the ST-Link.
Over the same image the update resumes the finished one (no erase, the same bytes again), so it
shows the USB path, not an erase and a fresh write. A package signed with a trusted key (release
or test) needs no press of the knob, so the consent prompt hasn't been tried on the board. A
cable pulled during that reinstall was pulled before the flash was touched: the old firmware
started as before.

What is left of [the bootloader's validation](../agent_archive/2026-12-14_bootloader_validation_plan.md),
whose simulated part is done. The IDs are those of
[Embr Boot's design](https://github.com/kohsh/embr/blob/main/docs/design/embr_boot_design.md), section 9.
HW-02 and HW-03 passed on 2026-12-14. All of it is for the deck's Black Pill, with the ST-Link at hand.

| ID | Check | Needs | Result |
| :-- | :-- | :-- | :-- |
| HW-01 | Recovery: reach the ROM bootloader over USART1 and USB DFU | A USB-serial adapter on PA9/PA10 | |
| HW-04 | Update from the Windows tray app, twice; no driver install | A Windows PC | |
| HW-05, HW-06 | Pull the cable at the consent prompt, mid-upload, and during `FINISH` | | With a reset, not a cable pull or power cut (2026-12-30, 0.8.3; `halt; mww 0x2001FFC0 0 16; reset run` from OpenOCD): cut while erasing, the deck says no app and the next update starts over, as the table of cuts in Embr's design (§4.5) has it; the HW-05 row left that case out, fixed in Embr on 2026-12-31; cut at 20, 50 and 90 % of the write and early in the verify, it says the update is unfinished and the next one resumes. Each ended with the app confirmed. A real cable pull or power cut, at the prompt, at 99 % and during `FINISH`: to do |
| HW-07 | Hold the knob while plugging in: update mode, then back after 30 s | | Passed, 2026-12-30, 0.8.3 |
| HW-08 | The hang test build: three resets, then update mode | The `HANG` test app, signed with the test key | |
| HW-09 | Ten updates in a row | | |
| HW-10 | Program zeroes over a torn word | Cutting a program with the ST-Link | |
| HW-11 | Halt in the debugger for 30 s: no watchdog reset | | |
| HW-12 | Erase sector 0, then recover over USART alone | HW-01 first | |
| HW-13 | Time an update (under 20 s) and a cold boot | | Update passed, 2026-12-30, 0.8.3: erase to done 4.71 s (erase 1.6 s, write 2.7 s, verify 0.34 s), about 6.3 s from the 1200-baud touch to the app's banner. Cold boot: to do |
| HW-14 | 1,000 random power cuts during updates | The power-cut rig (design D12), optional | |

## Order

1. What needs nothing new: HW-05 to HW-09, HW-11 and HW-13. They exercise what users run today.
2. Recovery: HW-01, then HW-12 and HW-10.
3. HW-04 on a Windows PC, and HW-14 if the rig gets built.

Record each result in the table as it lands.
