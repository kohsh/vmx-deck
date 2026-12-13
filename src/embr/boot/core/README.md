# Embr Boot Core

**Component** (C11, host and firmware). The bootloader without a platform:
the boot decision (`embrBootBoot()`: requested, button, no app,
unfinished, corrupt, failed trials, crash loop) and the update-mode session
(`embrBootSessionFeed()`, `embrBootSessionPoll()`) with its
asynchronous erase, resumable uploads, consent and idle timeout. All flash,
time and transport access goes through `embrBootHal_t`, which the
[firmware](../../../bootloader/firmware/bootloader/README.md) and the host simulator in
[tests/bootloader](../../../../tests/bootloader/README.md) each supply.

API: [`embr_boot_core`](https://kohsh.github.io/vmx-deck/group__embr__boot__core.html).
