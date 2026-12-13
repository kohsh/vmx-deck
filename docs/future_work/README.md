# Future Work

Plans that haven't been executed yet, ready to hand off to an agent. Once a plan is complete, move it to [`../agent_archive/`](../agent_archive/).

| Plan | Status | Scope |
| :-- | :-- | :-- |
| [`usb_bootloader_plan.md`](usb_bootloader_plan.md) | Proposed | A bootloader for firmware updates over the deck's USB-C cable (revision 3): a single 448 KB app slot with every check done before the erase and resumable uploads, write-once state flags, Ed25519 signing, a separate USB identity, a corner-case catalogue, prior art (MCUboot and others), and layered validation with an exhaustive power-cut simulator before any hardware. Phase 4's optional device view and authentication for network clients are recorded in [`../agent_archive/host_tray_app_plan.md`](../agent_archive/host_tray_app_plan.md) |
| [`embr_framework_plan.md`](embr_framework_plan.md) | In progress | Embr, a reusable embedded framework (OS, HAL, drivers, bootloader, flashing) with one shared namespace: Embr Boot first, then the renames of the deck's codec, OS, HAL, driver and board libraries |
