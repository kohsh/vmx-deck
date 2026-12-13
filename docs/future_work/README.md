# Future Work

Plans that haven't been executed yet, ready to hand off to an agent. Once a plan is complete, move it to [`../agent_archive/`](../agent_archive/).

| Plan | Status | Scope |
| :-- | :-- | :-- |
| [`usb_bootloader_plan.md`](usb_bootloader_plan.md) | Proposed | A bootloader for firmware updates over the deck's USB-C cable (revision 3): a single 448 KB app slot with every check done before the erase and resumable uploads, write-once state flags, Ed25519 signing, a separate USB identity, a corner-case catalogue, prior art (MCUboot and others), and layered validation with an exhaustive power-cut simulator before any hardware. Phase 4's optional device view and authentication for network clients are recorded in [`../agent_archive/host_tray_app_plan.md`](../agent_archive/host_tray_app_plan.md) |
| [`embr_framework_plan.md`](embr_framework_plan.md) | In progress | Embr (embedded reuse) as its own repository, fetched by the deck with `FetchContent`: the OS, HAL (lite and regular), drivers, bootloader and board libraries, plus the host-side CMake recipes, Renode models and Python tooling; per-module semantic versions with declared dependency minimums, checked in CI |
| [`bootloader_adoption_plan.md`](bootloader_adoption_plan.md) | Proposed | Moving the deck's firmware and host apps onto Embr Boot: the slot link, the app's side of the boot contract, updates from the host apps, release signing, flashing and packaging |
