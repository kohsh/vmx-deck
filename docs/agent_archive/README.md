# Agent Plan Archive

Long-form plans that AI agents have already **executed** during this project. They're kept for historical context and design rationale only. They are **not** kept up to date with the codebase, so file names, APIs and paths in them may be stale. For current behaviour, see the top-level `docs/` guides and the source.

| Plan | Scope |
| :-- | :-- |
| [`2026-12-02_host_server_mock_client_plan.md`](2026-12-02_host_server_mock_client_plan.md) | Original host `server` + mock client pair, wire protocol and transports |
| [`2026-12-04_firmware_development_plan.md`](2026-12-04_firmware_development_plan.md) | STM32F411CE FreeRTOS firmware client and full-ELF Renode emulation |
| [`2026-12-07_bsp_display_geometry_plan.md`](2026-12-07_bsp_display_geometry_plan.md) | Board-owned display geometry (`vso::board_spec`), UI layout reflowed from a run-time display spec, board-sized simulator and Renode panel, with an execution record |
| [`2026-12-08_review_cleanup_plan.md`](2026-12-08_review_cleanup_plan.md) | Code-review cleanup queue (17 one-commit tasks, wire_protocol → CMake), with an execution record. Source notes: [`2026-12-08_review_cleanup_original_notes.txt`](2026-12-08_review_cleanup_original_notes.txt) |
| [`2026-12-10_host_tray_app_plan.md`](2026-12-10_host_tray_app_plan.md) | Shared mixer and multi-client host (`MixerHost`, `ClientHost`, `AppCore`), the macOS menu bar app, the Windows tray app and the WebAssembly web mixer, with what each phase changed from the plan |
| [`2026-12-12_usb_bootloader_plan.md`](2026-12-12_usb_bootloader_plan.md) | The USB bootloader's design (revision 3): one app slot, checks before the erase, resumable uploads, write-once state flags, Ed25519 signing, corner cases and the validation plan. Now product-neutral in Embr as `docs/design/embr_boot_design.md` |
| [`2026-12-13_bootloader_adoption_plan.md`](2026-12-13_bootloader_adoption_plan.md) | The deck moved onto Embr Boot: the slot link, the app's side of the contract, updates from the host apps, release signing, flashing and packaging (released in 0.5.0) |
| [`2026-12-13_embr_framework_plan.md`](2026-12-13_embr_framework_plan.md) | Embr split out as its own repository (`kohsh/embr`), fetched with `FetchContent`, with per-module versions checked in CI (phase 1), then the bootloader (phase 2) |
| [`2026-12-14_reuse_extraction_plan.md`](2026-12-14_reuse_extraction_plan.md) | The deck's generic code moved into its libraries: test doubles, peak rates and volume memory into VMX (0.4.0, 0.5.0), and the host link (transports, serial, secure channel, pairing) into Embr Link (1.4.0, 1.5.0). The graphics milestone was dropped; the final two parts were completed in [`2026-12-16_reuse_extraction_remaining.md`](2026-12-16_reuse_extraction_remaining.md) |
| [`2026-12-16_reuse_extraction_remaining.md`](2026-12-16_reuse_extraction_remaining.md) | The final two reuse extraction milestones: `ReleaseCatalog` in `embr::boot_update` (Embr 1.6.0, PR #37), and panel simulator layout/multi-knob/CLI/bench sidebar & `BenchHost` extraction with the 1:1 digital twin pattern in `embr::sim_panel` / `embr::boot_bench` (Embr 1.7.0) |
| [`2026-12-18_multi_board_plan.md`](2026-12-18_multi_board_plan.md) | Five more deck boards on Embr v2.x: STM32G474CE, Raspberry Pi Pico 2 (RP2350 ARM and RISC-V), ESP32-P4 and ESP32-S3, with their bootloaders, Renode twins and e2e suites, multi-board app updates, the six-board CI matrix and multi-board releases (VMX Deck v2.5.0). The hardware bench bring-up (section 5) is still open |
| [`2026-12-24_fuzzing_plan.md`](2026-12-24_fuzzing_plan.md) | Fuzzers for the wire protocol, the server's sessions and web checks, the deck's client code, convergence, and local input (DF-01 to DF-17), with corpus replay in CTest and CI workflows |
| [`2026-12-24_licensing_compliance_plan.md`](2026-12-24_licensing_compliance_plan.md) | Every release artifact carries the full licence text of what it ships, and `package.py license-check` refuses one that does not, checked by a release dry run on all platforms |
| [`2026-12-25_linux_plan.md`](2026-12-25_linux_plan.md) | The Linux server on VMX's PulseAudio and PipeWire backend, volumes above 100 % with a capability bit each way, and `server --install`, with an execution record |

When a plan in [`../future_work/`](../future_work/) is fully executed, move it here and add a row.
