/**
 * @file bl_slot.c
 * @brief Reading the app slot, its checks, and state-word programming.
 */

/* ==== Application Includes ================================================ */

#include <embr/boot/core/bl_slot.h>

/* ==== Library Includes ==================================================== */

#include <embr/boot/image/image_crypto.h>

/* ==== Public Function Implementations ===================================== */

void
embrBootConfigDefaults
(
    embrBootConfig_t       *pConfig,
    const embrBootLayout_t *pLayout
)
{
    *pConfig               = (embrBootConfig_t){0};
    pConfig->pLayout       = pLayout;
    pConfig->capabilities  = EMBR_BOOT_CAP_ED25519 | EMBR_BOOT_CAP_RESUME |
                             EMBR_BOOT_CAP_CONSENT | EMBR_BOOT_CAP_CRASH_REPORT;
    pConfig->bRequireBor   = true;
    pConfig->buttonHoldMs  = 1000U;
    pConfig->idleTimeoutMs = 30000U;
    pConfig->consentTimeoutMs = 60000U;
}

uint32_t
embrBootBodyAddress
(
    const embrBootConfig_t *pConfig
)
{
    return pConfig->pLayout->slotAddress + EMBR_BOOT_SLOT_OFF_BODY;
}

uint32_t
embrBootMaxBodySize
(
    const embrBootConfig_t *pConfig
)
{
    return pConfig->pLayout->slotSize - EMBR_BOOT_SLOT_OFF_BODY;
}

embrBootImageLimits_t
embrBootLimits
(
    const embrBootConfig_t *pConfig
)
{
    const embrBootImageLimits_t limits = {
        .boardId       = pConfig->boardId,
        .loadAddress   = embrBootBodyAddress(pConfig),
        .maxBodySize   = embrBootMaxBodySize(pConfig),
        .protocolMinor = EMBR_BOOT_PROTOCOL_MINOR,
    };
    return limits;
}

uint32_t
embrBootSlotReadWord
(
    const embrBootHal_t    *pHal,
    const embrBootConfig_t *pConfig,
    uint32_t                offset
)
{
    uint8_t bytes[4];
    pHal->flashRead(
        pHal->pCtx, pConfig->pLayout->slotAddress + offset, bytes, sizeof bytes
    );
    return embrBootImageReadU32(bytes);
}

void
embrBootSlotRead
(
    const embrBootHal_t    *pHal,
    const embrBootConfig_t *pConfig,
    embrBootSlot_t         *pSlot
)
{
    pHal->flashRead(
        pHal->pCtx, pConfig->pLayout->slotAddress, pSlot->header,
        EMBR_BOOT_IMAGE_HEADER_SIZE
    );
    pSlot->bMagic =
        embrBootImageReadU32(&pSlot->header[EMBR_BOOT_IMAGE_OFF_MAGIC]) ==
        EMBR_BOOT_IMAGE_MAGIC;
    const embrBootImageLimits_t limits = embrBootLimits(pConfig);
    pSlot->verdict = embrBootImageHeaderCheck(pSlot->header, &limits, false);

    pSlot->uploadOpen = embrBootSlotClassify(
        embrBootSlotReadWord(pHal, pConfig, EMBR_BOOT_SLOT_OFF_UPLOAD_OPEN),
        EMBR_BOOT_SLOT_SET_UPLOAD_OPEN
    );
    pSlot->consented = embrBootSlotClassify(
        embrBootSlotReadWord(pHal, pConfig, EMBR_BOOT_SLOT_OFF_CONSENTED),
        EMBR_BOOT_SLOT_SET_CONSENTED
    );
    pSlot->confirmed = embrBootSlotClassify(
        embrBootSlotReadWord(pHal, pConfig, EMBR_BOOT_SLOT_OFF_CONFIRMED),
        EMBR_BOOT_SLOT_SET_CONFIRMED
    );
    pSlot->trialsUsed = 0U;
    for (uint32_t i = 0U; i < EMBR_BOOT_SLOT_TRIALS; ++i)
    {
        if (embrBootSlotReadWord(
                pHal, pConfig, EMBR_BOOT_SLOT_OFF_TRIAL0 + (4U * i)
            ) != EMBR_BOOT_SLOT_WORD_ERASED)
        {
            pSlot->trialsUsed++;
        }
    }
}

bool
embrBootSlotProgramWord
(
    const embrBootHal_t    *pHal,
    const embrBootConfig_t *pConfig,
    uint32_t                offset,
    uint32_t                value
)
{
    if (!pHal->flashProgramWord(
            pHal->pCtx, pConfig->pLayout->slotAddress + offset, value
        ))
    {
        return false;
    }
    return embrBootSlotReadWord(pHal, pConfig, offset) == value;
}

bool
embrBootSlotBodyCrcMatches
(
    const embrBootHal_t    *pHal,
    const embrBootConfig_t *pConfig,
    const uint8_t           header[EMBR_BOOT_IMAGE_HEADER_SIZE]
)
{
    const uint32_t bodySize =
        embrBootImageReadU32(&header[EMBR_BOOT_IMAGE_OFF_BODY_SIZE]);
    const uint32_t expected =
        embrBootImageReadU32(&header[EMBR_BOOT_IMAGE_OFF_BODY_CRC]);
    return pHal->flashCrc(pHal->pCtx, embrBootBodyAddress(pConfig), bodySize) ==
           expected;
}

int
embrBootSignaturePolicy
(
    const embrBootConfig_t *pConfig,
    const uint8_t           header[EMBR_BOOT_IMAGE_HEADER_SIZE]
)
{
    if (embrBootImageReadU16(&header[EMBR_BOOT_IMAGE_OFF_SIGNATURE_SCHEME]) !=
        EMBR_BOOT_IMAGE_SIG_ED25519)
    {
        return 1;
    }
    const uint8_t keyId = header[EMBR_BOOT_IMAGE_OFF_KEY_ID];
    for (uint8_t i = 0U; (i < pConfig->keyCount) && (i < EMBR_BOOT_MAX_KEYS);
         ++i)
    {
        if (pConfig->keyIds[i] == keyId)
        {
            return embrBootImageSignatureCheck(header, pConfig->publicKeys[i])
                       ? 0
                       : -1;
        }
    }
    return 1;
}
