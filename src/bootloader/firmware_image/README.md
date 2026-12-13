# Firmware Image

**Component** (C11, host and firmware). The image format the bootloader and
the host share: the 256-byte header (`vmxDeckFwHeaderParse()`,
`vmxDeckFwHeaderSeal()`), CRC-32/MPEG-2 over words (the STM32 CRC unit's),
the body hash (the first 32 bytes of SHA-512) and Ed25519 signatures over
header bytes 4-127 (Monocypher).

Used by the [Bootloader Core](../bootloader_core/README.md), the
[Boot Contract](../boot_contract/README.md) and
[Firmware Update](../firmware_update/README.md).

API: [`vmxdeck_firmware_image`](https://kohsh.github.io/vmx-deck/group__vmxdeck__firmware__image.html).
