# Future Work

Plans that haven't been executed yet, ready to hand off to an agent. Once a plan is complete, move it to [`../agent_archive/`](../agent_archive/).

| Plan | Status | Scope |
| :-- | :-- | :-- |
| [`reuse_extraction_plan.md`](reuse_extraction_plan.md) | In progress (milestones 1 to 4 done) | Moving the deck's generic code into its libraries: the mixer helpers and test doubles into VMX (`mixer_mock`, `mixer_host` and `volume_memory`, done); the host link (transports, serial discovery and touch, the secure channel and pairing, done), RGB565 graphics, test helpers and the firmware release catalog into Embr. Tooling, docs and the web transport stay here |
| [`bootloader_validation_plan.md`](bootloader_validation_plan.md) | Proposed | The bootloader checks still open after 0.5.0: the rest of the crash simulator, the fuzzers, coverage, size and soak gates in Embr, and the bench checks on the deck's board (HW-01, HW-04 to HW-14; HW-02 and HW-03 passed) |
