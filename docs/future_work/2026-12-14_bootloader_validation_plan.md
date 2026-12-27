# Bootloader Validation Plan: What's Left Before Wider Use

**Status:** proposed. Embr Boot runs on the deck as of 0.5.0, and the
release bootloader is installed on one Black Pill. This plan covers the
validation the [design](https://github.com/kohsh/embr/blob/main/docs/design/embr_boot_design.md)
asked for that hasn't been done yet.

The design (Embr's `docs/design/embr_boot_design.md`, first written here as
[`2026-12-12_usb_bootloader_plan.md`](../agent_archive/2026-12-12_usb_bootloader_plan.md)) set gates
to pass in simulation before any hardware (§6.3), then bench checks (§9).
The deck went to hardware with part of §6.3 still open. Nothing has failed;
the remaining checks just haven't been run.

## Done

| Check | Where | Status |
| :-- | :-- | :-- |
| Image format, protocol, boot decision, host updater (U-\*, P-\*, B-\*, H-\*) | Embr's and the deck's host tests | In CI |
| Power cuts at every flash operation, then recovery (X-01 to X-04) | Simulated flash, host tests | In CI |
| The deck's update job (D-01 to D-08) | `vmxdeck_bootloader_tests` | In CI |
| Renode end to end (Embr's E1 to E9, the deck's E10 to E14) | `run_bootloader_e2e.py`, Embr's `--run renode-boot` | In CI on Ubuntu, macOS and Windows |
| HW-02: the one-time install over SWD, option bytes read back | The bench, 2026-12-14 | Passed: `OPTCR` `0x0FF8AAE1` (WRP sectors 0-2, BOR level 3, RDP 0) |
| HW-03: update from the macOS menu bar app | The bench, 2026-12-14 | Passed: 0.4.0 (test key) to 0.5.0 (release key) from Settings > Devices |

## Left in Embr (design §6.3 and §7)

These are generic, so they belong in Embr, with the tests in `src/boot/tests`
and the long runs in a scheduled workflow.

| Item | Design IDs | Notes |
| :-- | :-- | :-- |
| The rest of the crash simulator | X-05 to X-09 | Cuts while the app confirms, double cuts, 10,000 random multi-cut sequences per CI run, system resets that keep SRAM, unstable bits after every cut |
| Fuzzers | F-01 to F-05 | The frame decoder, the core's command sequences, the header parser (against a reference Python parser), the host's `INFO` and `STATUS` parsers, the boot decision |
| Branch coverage of `boot_core` at 100% | §6.3 item 4 | A CI gate, with any exclusions written down |
| Size and stack gate | §6.3 item 7 | The bootloader under 44 KB with 50% stack headroom, checked in CI (the deck's release bootloader is about 26 KB today, but nothing enforces it) |
| Soak | S-01 to S-03 | 1,000 Renode updates with random power cuts, X-07 at 1,000,000 sequences, each fuzzer for 1 h. Weekly or on demand, not on every PR |
| Install rehearsal | §6.3 item 8 | The one-time install in Renode, starting from a pre-bootloader (v0.4.0) flash image |

## Left on the bench (design §9)

On the deck's Black Pill, with the ST-Link and a USB-serial adapter at hand.

| ID | Check | Needs |
| :-- | :-- | :-- |
| HW-01 | Recovery: reach the ROM bootloader over USART1 and USB DFU | A USB-serial adapter on PA9/PA10 |
| HW-04 | Update from the Windows tray app, twice; no driver install | A Windows PC |
| HW-05, HW-06 | Pull the cable at the consent prompt, mid-upload, and during `FINISH` | |
| HW-07 | Hold the knob while plugging in: update mode, then back after 30 s | |
| HW-08 | The hang test build: three resets, then update mode | The `HANG` test app, signed with the test key |
| HW-09 | Ten updates in a row | |
| HW-10 | Program zeroes over a torn word | Cutting a program with the ST-Link |
| HW-11 | Halt in the debugger for 30 s: no watchdog reset | |
| HW-12 | Erase sector 0, then recover over USART alone | HW-01 first |
| HW-13 | Time an update (under 20 s) and a cold boot | |
| HW-14 | 1,000 random power cuts during updates | The power-cut rig (design D12), optional |

## Order

1. The bench checks that need nothing new: HW-05 to HW-09, HW-11,
   HW-13. They exercise what users run today.
2. Embr's CI gates: size and stack, X-05 to X-09, coverage, then the
   fuzzers. Each goes in an Embr patch or minor release.
3. The soak workflow in Embr.
4. Recovery checks: HW-01, then HW-12 and HW-10.
5. HW-04 on a Windows PC, and HW-14 if the rig gets built.

Record each result in the table above as it lands. When every row is done,
move this plan to `../agent_archive/`.
