# Board Bring-Up Plan

**Status:** to do. It needs each board, and somebody at it: nothing here can be done in
simulation.

What is left of [the multi-board plan](../agent_archive/2026-12-18_multi_board_plan.md#5-deferred-hardware-bench-bring-up-hardware_pending),
whose simulated part is done: the five boards it added, the WeAct G474, the Pico 2 in Arm and
in RISC-V, the ESP32-P4 and the ESP32-S3, have run only in Renode. The Black Pill has been on a
bench; its bootloader's checks are in [the bench checks plan](2026-12-28_bootloader_bench_checks_plan.md).

For each board:

| Check | What shows it |
| :-- | :-- |
| Clocks and USB | It enumerates on a Mac and a Windows PC through a hub; the crystal, HSI48 or CRS settle as the twins assume. On the ESP32-P4-Pico: which USB-C port is the HS OTG one on the board bought |
| The one-time install | `install_bootloader.py`, `BOOTSEL` with the `.uf2`, or esptool with the full `.bin`, as [Hardware](../topics/hardware.md#flashing) says; the deck then starts its app |
| The apps find it | "VMX Deck Audio Controller" with `VXD-<UID>` connects in the macOS app, the Windows app and `server`, and again after the computer sleeps and wakes |
| Screen and knobs | No tearing at full rate on the ST7789, the backlight from 0 to 100 %, no missed or doubled detents, and the 700 ms press that puts the deck to sleep and wakes it |
| An update from the apps | The 1200-baud touch, `VXB-<UID>`, the upload, the app confirming itself; and a cable pulled during the upload leaves the deck in update mode, from which the next try works |

Record each result here, with the date and the version, as it lands.
