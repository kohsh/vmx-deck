# Future Work

Plans that haven't been executed yet, ready to hand off to an agent. Once a
plan is complete, move it to [`../agent_archive/`](../agent_archive/).

| Plan | Status | What's left |
| :-- | :-- | :-- |
| [`bootloader_validation_plan.md`](bootloader_validation_plan.md) | Proposed | The bootloader checks still open after 0.5.0: the rest of the crash simulator, the fuzzers, coverage, size and soak gates in Embr, and the bench checks on the deck's board (HW-01, HW-04 to HW-14; HW-02 and HW-03 passed) |
| [`fuzzing_plan.md`](fuzzing_plan.md) | Proposed | Fuzzers for the wire protocol, the server's sessions and web checks, the deck's client code and local input (DF-01 to DF-17). Embr's plan covers the bootloader, the encrypted link and the drivers |
| [`licensing_compliance_plan.md`](licensing_compliance_plan.md) | Implemented | A release dry run, to check every artifact on its own platform; then archive the plan |
