/**
 * @file bl_slot.c
 * @brief Reading the app slot, its checks, and state-word programming.
 */

/* ==== Application Includes ================================================ */

#include <vmxdeck/bootloader_core/bl_slot.h>

/* ==== Library Includes ==================================================== */

#include <vmxdeck/firmware_image/image_crypto.h>

/* ==== Public Function Implementations ===================================== */

void
vmxDeckBlConfigDefaults
(
    vmxDeckBlConfig_t       *pConfig,
    const vmxDeckBlLayout_t *pLayout
)
{
    *pConfig                  = (vmxDeckBlConfig_t){0};
    pConfig->pLayout          = pLayout;
    pConfig->capabilities     = VMXDECK_BL_CAP_ED25519 | VMXDECK_BL_CAP_RESUME |
                                VMXDECK_BL_CAP_CONSENT |
                                VMXDECK_BL_CAP_CRASH_REPORT;
    pConfig->bRequireBor      = true;
    pConfig->buttonHoldMs     = 1000U;
    pConfig->idleTimeoutMs    = 30000U;
    pConfig->consentTimeoutMs = 60000U;
}

uint32_t
vmxDeckBlBodyAddress
(
    const vmxDeckBlConfig_t *pConfig
)
{
    return pConfig->pLayout->slotAddress + VMXDECK_SLOT_OFF_BODY;
}

uint32_t
vmxDeckBlMaxBodySize
(
    const vmxDeckBlConfig_t *pConfig
)
{
    return pConfig->pLayout->slotSize - VMXDECK_SLOT_OFF_BODY;
}

vmxDeckFwLimits_t
vmxDeckBlLimits
(
    const vmxDeckBlConfig_t *pConfig
)
{
    const vmxDeckFwLimits_t limits = {
        .boardId       = pConfig->boardId,
        .loadAddress   = vmxDeckBlBodyAddress(pConfig),
        .maxBodySize   = vmxDeckBlMaxBodySize(pConfig),
        .protocolMinor = VMXDECK_BL_PROTOCOL_MINOR,
    };
    return limits;
}

uint32_t
vmxDeckBlSlotReadWord
(
    const vmxDeckBlHal_t    *pHal,
    const vmxDeckBlConfig_t *pConfig,
    uint32_t                 offset
)
{
    uint8_t bytes[4];
    pHal->flashRead(
        pHal->pCtx, pConfig->pLayout->slotAddress + offset, bytes, sizeof bytes
    );
    return vmxDeckFwReadU32(bytes);
}

void
vmxDeckBlSlotRead
(
    const vmxDeckBlHal_t    *pHal,
    const vmxDeckBlConfig_t *pConfig,
    vmxDeckBlSlot_t         *pSlot
)
{
    pHal->flashRead(
        pHal->pCtx, pConfig->pLayout->slotAddress, pSlot->header,
        VMXDECK_FW_HEADER_SIZE
    );
    pSlot->bMagic = vmxDeckFwReadU32(&pSlot->header[VMXDECK_FW_OFF_MAGIC]) ==
                    VMXDECK_FW_MAGIC;
    const vmxDeckFwLimits_t limits = vmxDeckBlLimits(pConfig);
    pSlot->verdict = vmxDeckFwHeaderCheck(pSlot->header, &limits, false);

    pSlot->uploadOpen = vmxDeckSlotClassify(
        vmxDeckBlSlotReadWord(pHal, pConfig, VMXDECK_SLOT_OFF_UPLOAD_OPEN),
        VMXDECK_SLOT_SET_UPLOAD_OPEN
    );
    pSlot->consented = vmxDeckSlotClassify(
        vmxDeckBlSlotReadWord(pHal, pConfig, VMXDECK_SLOT_OFF_CONSENTED),
        VMXDECK_SLOT_SET_CONSENTED
    );
    pSlot->confirmed = vmxDeckSlotClassify(
        vmxDeckBlSlotReadWord(pHal, pConfig, VMXDECK_SLOT_OFF_CONFIRMED),
        VMXDECK_SLOT_SET_CONFIRMED
    );
    pSlot->trialsUsed = 0U;
    for (uint32_t i = 0U; i < VMXDECK_SLOT_TRIALS; ++i)
    {
        if (vmxDeckBlSlotReadWord(
                pHal, pConfig, VMXDECK_SLOT_OFF_TRIAL0 + (4U * i)
            ) != VMXDECK_SLOT_WORD_ERASED)
        {
            pSlot->trialsUsed++;
        }
    }
}

bool
vmxDeckBlSlotProgramWord
(
    const vmxDeckBlHal_t    *pHal,
    const vmxDeckBlConfig_t *pConfig,
    uint32_t                 offset,
    uint32_t                 value
)
{
    if (!pHal->flashProgramWord(
            pHal->pCtx, pConfig->pLayout->slotAddress + offset, value
        ))
    {
        return false;
    }
    return vmxDeckBlSlotReadWord(pHal, pConfig, offset) == value;
}

bool
vmxDeckBlSlotBodyCrcMatches
(
    const vmxDeckBlHal_t    *pHal,
    const vmxDeckBlConfig_t *pConfig,
    const uint8_t            header[VMXDECK_FW_HEADER_SIZE]
)
{
    const uint32_t bodySize =
        vmxDeckFwReadU32(&header[VMXDECK_FW_OFF_BODY_SIZE]);
    const uint32_t expected =
        vmxDeckFwReadU32(&header[VMXDECK_FW_OFF_BODY_CRC]);
    return pHal->flashCrc(
               pHal->pCtx, vmxDeckBlBodyAddress(pConfig), bodySize
           ) == expected;
}

int
vmxDeckBlSignaturePolicy
(
    const vmxDeckBlConfig_t *pConfig,
    const uint8_t            header[VMXDECK_FW_HEADER_SIZE]
)
{
    if (vmxDeckFwReadU16(&header[VMXDECK_FW_OFF_SIGNATURE_SCHEME]) !=
        VMXDECK_FW_SIG_ED25519)
    {
        return 1;
    }
    const uint8_t keyId = header[VMXDECK_FW_OFF_KEY_ID];
    for (uint8_t i = 0U; (i < pConfig->keyCount) && (i < VMXDECK_BL_MAX_KEYS);
         ++i)
    {
        if (pConfig->keyIds[i] == keyId)
        {
            return vmxDeckFwSignatureCheck(header, pConfig->publicKeys[i]) ? 0
                                                                           : -1;
        }
    }
    return 1;
}
