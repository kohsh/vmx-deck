# Bootloader Validation Plan: What's Left Before Wider Use

**Status:** done on 2026-12-28, with Embr 4.0.1 and VMX Deck 0.7.6. Everything the design asked for in
simulation has been run, and is in CI. What needs a real deck moved to
[a plan of its own](../future_work/2026-12-28_bootloader_bench_checks_plan.md).
Embr Boot runs on the deck as of 0.5.0, and the
release bootloader is installed on one Black Pill. This plan covers the
validation the [design](https://github.com/kohsh/embr/blob/main/docs/design/embr_boot_design.md)
asked for that hasn't been done yet.

The design (Embr's `docs/design/embr_boot_design.md`, first written here as
[`2026-12-12_usb_bootloader_plan.md`](2026-12-12_usb_bootloader_plan.md)) set gates
to pass in simulation before any hardware (§6.3), then bench checks (§9).
The deck went to hardware with part of §6.3 still open.

## Done

| Check | Where | Status |
| :-- | :-- | :-- |
| Image format, protocol, boot decision, host updater (U-\*, P-\*, B-\*, H-\*) | Embr's and the deck's host tests | In CI |
| Power cuts at every flash operation, then recovery (X-01 to X-04) | Simulated flash, host tests | In CI |
| The deck's update job (D-01 to D-08) | `vmxdeck_bootloader_tests` | In CI |
| Renode end to end (Embr's E1 to E9, the deck's E10 to E14) | `run_bootloader_e2e.py`, Embr's `--run renode-boot` | In CI on Ubuntu, macOS and Windows |
| HW-02: the one-time install over SWD, option bytes read back | The bench, 2026-12-14 | Passed: `OPTCR` `0x0FF8AAE1` (WRP sectors 0-2, BOR level 3, RDP 0) |
| HW-03: update from the macOS menu bar app | The bench, 2026-12-14 | Passed: 0.4.0 (test key) to 0.5.0 (release key) from Settings > Devices |

## What was left in Embr (design §6.3 and §7)

These are generic, so they belong in Embr, with the tests in `src/boot/tests`
and the long runs in a scheduled workflow.

| Item | Design IDs | Notes |
| :-- | :-- | :-- |
| The rest of the crash simulator | X-05 to X-09 | Done for Embr 4.0.0, in `PowerCutTest.cpp`, and X-15: a flash that refuses, fails or lies at any point. Embr Boot needed no change |
| Fuzzers | F-01 to F-05 | Done: f01 to f05, and f22 for power cuts. The frame decoder, the core's command sequences, the header parser (against a reference Python parser), the host's `INFO` and `STATUS` parsers, the boot decision |
| Branch coverage of `boot_core` | §6.3 item 4 | Done: 635 of 646 branches in CI (`embr.py --run boot-coverage`). The other 11 only guard against what an earlier check has refused; each is written down |
| Stack gate | §6.3 item 7 | Done, in both repositories' CI (`--run boot-stack`). The Pico 2 used 3 KB of the 2 reserved: harmless, as nothing else was in that memory, and fixed. Now half is left everywhere |
| Soak | S-01 | Done on 2026-12-28: 1,000 of 1,000 updates ended with the new app, 309 of them after a power cut (133 cuts during an erase), without a violation of the flash's rules. In the weekly workflow since, with S-02 and S-03. On the way: the F411's flash twin hid what it refused |
| Install rehearsal | §6.3 item 8 | Done, in CI (`--run boot-install`): from v0.4.0 on the Black Pill, and with the published 0.7.5 image. It found that the G474's install left the new option bytes to the next power cycle: until then the bootloader refused every update. Fixed |

The checks that need a real deck are in [a plan of their own](../future_work/2026-12-28_bootloader_bench_checks_plan.md).
