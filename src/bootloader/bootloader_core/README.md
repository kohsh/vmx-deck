# Bootloader Core

**Component** (C11, host and firmware). The bootloader without a platform:
the boot decision (`vmxDeckBlBoot()`: requested, button, no app,
unfinished, corrupt, failed trials, crash loop) and the update-mode session
(`vmxDeckBlSessionFeed()`, `vmxDeckBlSessionPoll()`) with its
asynchronous erase, resumable uploads, consent and idle timeout. All flash,
time and transport access goes through `vmxDeckBlHal_t`, which the
[firmware](../firmware/bootloader/README.md) and the host simulator in
[tests/bootloader](../../../tests/bootloader/README.md) each supply.

API: [`vmxdeck_bootloader_core`](https://kohsh.github.io/vmx-deck/group__vmxdeck__bootloader__core.html).
