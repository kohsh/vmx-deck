# Embr Boot Image

**Component** (C11, host and firmware). The image format the bootloader and
the host share: the 256-byte header (`embrBootImageHeaderDecode()`,
`embrBootImageHeaderSeal()`), CRC-32/MPEG-2 over words (the STM32 CRC unit's),
the body hash (the first 32 bytes of SHA-512) and Ed25519 signatures over
header bytes 4-127 (Monocypher).

Used by the [Embr Boot Core](../core/README.md), the
[Embr Boot Contract](../contract/README.md) and
[Embr Boot Update](../update/README.md).

API: [`embr_boot_image`](https://kohsh.github.io/vmx-deck/group__embr__boot__image.html).
