# Embr Boot Contract

**Component** (C11, host and firmware). What the bootloader and the apps it
starts agree on: the app slot's write-once state words (`slot_layout.h`),
the 64-byte RAM mailbox at the top of SRAM (`mailbox.h`) and the
bootloader's info block (`info_block.h`).

Used by the [Embr Boot Core](../core/README.md) and the
[Bootloader Test Apps](../../../bootloader/firmware/test_app/README.md).

API: [`embr_boot_contract`](https://kohsh.github.io/vmx-deck/group__embr__boot__contract.html).
