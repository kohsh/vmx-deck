/**
 * @file bl_session.c
 * @brief Update mode: request handling, the BEGIN erase sequence, writes,
 *        the FINISH check, and timeouts.
 */

/* ==== Application Includes ================================================ */

#include <vmxdeck/bootloader_core/bl_session.h>
#include <vmxdeck/bootloader_core/bl_slot.h>

/* ==== Library Includes ==================================================== */

#include <vmxdeck/bootloader_protocol/bl_info.h>
#include <vmxdeck/firmware_image/image_crypto.h>

/* ==== Standard Library Includes =========================================== */

#include <string.h>

/* ==== Private Macros ====================================================== */

enum
{
    /** @brief Bytes blank-checked per poll, so requests keep being answered. */
    SessionBlankCheckStep = 4096,
    /** @brief Read chunk for hashing and blank checks. */
    SessionReadChunk = 256,
    /** @brief Room for the largest `INFO` response. */
    SessionInfoCapacity = 400,
};

/* ==== Private Function Implementations ==================================== */

static void
sessionSend
(
    vmxDeckBlSession_t *pSession,
    uint8_t             type,
    uint8_t             seq,
    const uint8_t      *pPayload,
    uint16_t            payloadLen
)
{
    size_t len = 0U;
    if (vmxDeckBlFrameEncode(
            type, seq, pPayload, payloadLen, pSession->tx, sizeof pSession->tx,
            &len
        ))
    {
        pSession->pHal->transportWrite(pSession->pHal->pCtx, pSession->tx, len);
    }
}

static void
sessionReply
(
    vmxDeckBlSession_t     *pSession,
    const vmxDeckBlFrame_t *pFrame,
    vmxDeckBlStatus_t       status,
    const uint8_t          *pExtra,
    uint16_t                extraLen
)
{
    uint8_t payload[16];
    payload[0] = (uint8_t)status;
    if ((extraLen > 0U) && (extraLen < sizeof payload))
    {
        (void)memcpy(&payload[1], pExtra, extraLen);
    }
    else
    {
        extraLen = 0U;
    }
    sessionSend(
        pSession, (uint8_t)(pFrame->type | VMXDECK_BL_RESPONSE_BIT),
        pFrame->seq, payload, (uint16_t)(1U + extraLen)
    );
}

static void
sessionShow
(
    vmxDeckBlSession_t *pSession
)
{
    vmxDeckBlView_t view = {
        .state     = (uint8_t)pSession->state,
        .reason    = (uint8_t)pSession->reason,
        .percent   = 0U,
        .lastError = pSession->lastError,
    };
    if (pSession->progressTotal > 0U)
    {
        const uint32_t done = (pSession->progressDone > pSession->progressTotal)
                                  ? pSession->progressTotal
                                  : pSession->progressDone;
        view.percent        = (uint8_t)((done / 4U * 100U) /
                                        ((pSession->progressTotal / 4U) + 1U));
    }
    if ((pSession->pHal->display != NULL) &&
        (memcmp(&view, &pSession->view, sizeof view) != 0))
    {
        pSession->pHal->display(pSession->pHal->pCtx, &view);
    }
    pSession->view = view;
}

static void
sessionFail
(
    vmxDeckBlSession_t *pSession,
    vmxDeckBlStatus_t   status
)
{
    pSession->state         = VMXDECK_BL_STATE_IDLE;
    pSession->lastError     = (uint8_t)status;
    pSession->bAbortPending = false;
    sessionShow(pSession);
}

/**
 * Refuses an image (at BEGIN or FINISH) without leaving the state it is in:
 * the reason becomes the last error, which the screen shows.
 */
static void
sessionRefuse
(
    vmxDeckBlSession_t     *pSession,
    const vmxDeckBlFrame_t *pFrame,
    vmxDeckBlStatus_t       status
)
{
    pSession->lastError = (uint8_t)status;
    sessionReply(pSession, pFrame, status, NULL, 0U);
    sessionShow(pSession);
}

static bool
sessionPowerSafe
(
    const vmxDeckBlSession_t *pSession
)
{
    if (!pSession->pConfig->bRequireBor)
    {
        return true;
    }
    const uint32_t bor = (pSession->pHal->optionBytes(pSession->pHal->pCtx) >>
                          VMXDECK_BL_OPT_BOR_SHIFT) &
                         VMXDECK_BL_OPT_BOR_MASK;
    /* BOR_LEV 0b00 is level 3 (about 2.7 V), the level the one-time install sets. */
    return bor == 0U;
}

static vmxDeckBlStatus_t
sessionVerdictStatus
(
    vmxDeckFwHeaderVerdict_t verdict
)
{
    switch (verdict)
    {
        case VMXDECK_FW_HEADER_OK: return VMXDECK_BL_OK;
        case VMXDECK_FW_HEADER_WRONG_BOARD: return VMXDECK_BL_ERR_WRONG_BOARD;
        case VMXDECK_FW_HEADER_BODY_TOO_LARGE: return VMXDECK_BL_ERR_TOO_LARGE;
        case VMXDECK_FW_HEADER_NEEDS_NEWER_BOOTLOADER:
            return VMXDECK_BL_ERR_NEEDS_NEWER_BOOTLOADER;
        default: return VMXDECK_BL_ERR_BAD_HEADER;
    }
}

static uint32_t
sessionBodySize
(
    const vmxDeckBlSession_t *pSession
)
{
    return vmxDeckFwReadU32(&pSession->header[VMXDECK_FW_OFF_BODY_SIZE]);
}

/** @brief Plans the erase of every sector the body touches. */
static void
sessionStartErase
(
    vmxDeckBlSession_t *pSession
)
{
    const vmxDeckBlLayout_t *pLayout = pSession->pConfig->pLayout;
    const uint32_t           end =
        vmxDeckBlBodyAddress(pSession->pConfig) + sessionBodySize(pSession);

    pSession->eraseSector    = pLayout->slotFirstSector;
    pSession->eraseSectorEnd = pLayout->slotFirstSector;
    pSession->progressTotal  = 0U;
    while ((pSession->eraseSectorEnd < pLayout->sectorCount) &&
           (pLayout->pSectors[pSession->eraseSectorEnd].address < end))
    {
        pSession->progressTotal +=
            pLayout->pSectors[pSession->eraseSectorEnd].size;
        pSession->eraseSectorEnd++;
    }
    pSession->progressDone = 0U;
    pSession->eraseStep    = VMXDECK_BL_STEP_ZERO_MAGIC;
    pSession->state        = VMXDECK_BL_STATE_ERASING;
    pSession->appStatus    = (uint8_t)VMXDECK_BL_APP_NONE;
    pSession->uploadStatus = (uint8_t)VMXDECK_BL_UPLOAD_NONE;
    sessionShow(pSession);
}

static void
sessionEnterReceiving
(
    vmxDeckBlSession_t *pSession
)
{
    pSession->state         = VMXDECK_BL_STATE_RECEIVING;
    pSession->uploadStatus  = (uint8_t)VMXDECK_BL_UPLOAD_OPEN;
    pSession->appStatus     = (uint8_t)VMXDECK_BL_APP_UNFINISHED;
    pSession->progressDone  = 0U;
    pSession->progressTotal = sessionBodySize(pSession);
    sessionShow(pSession);
}

/** @brief Blank-checks the next stretch of the erased sectors. */
static void
sessionBlankCheckStep
(
    vmxDeckBlSession_t *pSession
)
{
    const vmxDeckBlHal_t    *pHal    = pSession->pHal;
    const vmxDeckBlLayout_t *pLayout = pSession->pConfig->pLayout;

    if (pSession->bAbortPending)
    {
        sessionFail(pSession, VMXDECK_BL_OK);
        return;
    }
    const uint32_t end =
        pLayout->pSectors[pSession->eraseSectorEnd - 1U].address +
        pLayout->pSectors[pSession->eraseSectorEnd - 1U].size;
    uint8_t chunk[SessionReadChunk];
    for (uint32_t step = 0U;
         (step < SessionBlankCheckStep) && (pSession->blankCursor < end);
         step += SessionReadChunk)
    {
        pHal->flashRead(pHal->pCtx, pSession->blankCursor, chunk, sizeof chunk);
        for (size_t i = 0U; i < sizeof chunk; ++i)
        {
            if (chunk[i] != 0xFFU)
            {
                sessionFail(pSession, VMXDECK_BL_ERR_FLASH);
                return;
            }
        }
        pSession->blankCursor += SessionReadChunk;
    }
    pHal->watchdogKick(pHal->pCtx);
    if (pSession->blankCursor >= end)
    {
        pSession->eraseStep = VMXDECK_BL_STEP_WRITE_HEADER;
    }
}

/** @brief Programs the header (all but the magic) and, if needed, CONSENTED. */
static void
sessionWriteHeader
(
    vmxDeckBlSession_t *pSession
)
{
    const vmxDeckBlHal_t    *pHal    = pSession->pHal;
    const vmxDeckBlConfig_t *pConfig = pSession->pConfig;

    /* Every header byte but the magic, which FINISH writes last. */
    for (uint32_t offset                          = VMXDECK_FW_CRC_BEGIN;
         offset < VMXDECK_FW_HEADER_SIZE; offset += 4U)
    {
        const uint32_t value = vmxDeckFwReadU32(&pSession->header[offset]);
        if ((value != VMXDECK_SLOT_WORD_ERASED) &&
            !vmxDeckBlSlotProgramWord(
                pHal, pConfig, VMXDECK_SLOT_OFF_HEADER + offset, value
            ))
        {
            sessionFail(pSession, VMXDECK_BL_ERR_FLASH);
            return;
        }
    }
    if (pSession->bNeedsConsent &&
        !vmxDeckBlSlotProgramWord(
            pHal, pConfig, VMXDECK_SLOT_OFF_CONSENTED,
            VMXDECK_SLOT_SET_CONSENTED
        ))
    {
        sessionFail(pSession, VMXDECK_BL_ERR_FLASH);
        return;
    }
    pSession->eraseStep = VMXDECK_BL_STEP_MARK_OPEN;
}

/** @brief One step of BEGIN's sequence: zero the magic, erase, blank-check, header, marks. */
static void
sessionEraseStep
(
    vmxDeckBlSession_t *pSession
)
{
    const vmxDeckBlHal_t    *pHal    = pSession->pHal;
    const vmxDeckBlConfig_t *pConfig = pSession->pConfig;
    const vmxDeckBlLayout_t *pLayout = pConfig->pLayout;

    switch (pSession->eraseStep)
    {
        case VMXDECK_BL_STEP_ZERO_MAGIC:
            if ((vmxDeckBlSlotReadWord(pHal, pConfig, VMXDECK_FW_OFF_MAGIC) !=
                 0U) &&
                !vmxDeckBlSlotProgramWord(
                    pHal, pConfig, VMXDECK_FW_OFF_MAGIC, 0U
                ))
            {
                sessionFail(pSession, VMXDECK_BL_ERR_FLASH);
                return;
            }
            pSession->eraseStep = VMXDECK_BL_STEP_ERASE_START;
            break;

        case VMXDECK_BL_STEP_ERASE_START:
            if (pSession->bAbortPending)
            {
                sessionFail(pSession, VMXDECK_BL_OK);
                return;
            }
            if (!pHal->flashEraseStart(
                    pHal->pCtx, pLayout->pSectors[pSession->eraseSector].index
                ))
            {
                sessionFail(pSession, VMXDECK_BL_ERR_FLASH);
                return;
            }
            pSession->eraseStep = VMXDECK_BL_STEP_ERASE_WAIT;
            break;

        case VMXDECK_BL_STEP_ERASE_WAIT:
        {
            const vmxDeckBlEraseState_t erase =
                pHal->flashErasePoll(pHal->pCtx);
            if (erase == VMXDECK_BL_ERASE_BUSY)
            {
                return;
            }
            if (erase == VMXDECK_BL_ERASE_ERROR)
            {
                sessionFail(pSession, VMXDECK_BL_ERR_FLASH);
                return;
            }
            pSession->progressDone +=
                pLayout->pSectors[pSession->eraseSector].size;
            pSession->eraseSector++;
            if (pSession->eraseSector < pSession->eraseSectorEnd)
            {
                pSession->eraseStep = VMXDECK_BL_STEP_ERASE_START;
            }
            else
            {
                pSession->blankCursor = pLayout->slotAddress;
                pSession->eraseStep   = VMXDECK_BL_STEP_BLANK_CHECK;
            }
            sessionShow(pSession);
            break;
        }

        case VMXDECK_BL_STEP_BLANK_CHECK:
            sessionBlankCheckStep(pSession);
            break;

        case VMXDECK_BL_STEP_WRITE_HEADER: sessionWriteHeader(pSession); break;

        case VMXDECK_BL_STEP_MARK_OPEN:
            if (!vmxDeckBlSlotProgramWord(
                    pHal, pConfig, VMXDECK_SLOT_OFF_UPLOAD_OPEN,
                    VMXDECK_SLOT_SET_UPLOAD_OPEN
                ))
            {
                sessionFail(pSession, VMXDECK_BL_ERR_FLASH);
                return;
            }
            if (pSession->bAbortPending)
            {
                pSession->uploadStatus = (uint8_t)VMXDECK_BL_UPLOAD_OPEN;
                pSession->appStatus    = (uint8_t)VMXDECK_BL_APP_UNFINISHED;
                sessionFail(pSession, VMXDECK_BL_OK);
                return;
            }
            sessionEnterReceiving(pSession);
            break;

        default: sessionFail(pSession, VMXDECK_BL_ERR_FLASH); break;
    }
}

static void
sessionHandleInfo
(
    vmxDeckBlSession_t     *pSession,
    const vmxDeckBlFrame_t *pFrame
)
{
    const vmxDeckBlHal_t    *pHal    = pSession->pHal;
    const vmxDeckBlConfig_t *pConfig = pSession->pConfig;

    uint8_t header[VMXDECK_FW_HEADER_SIZE];
    pHal->flashRead(
        pHal->pCtx, pConfig->pLayout->slotAddress, header, sizeof header
    );
    const bool bMagic =
        vmxDeckFwReadU32(&header[VMXDECK_FW_OFF_MAGIC]) == VMXDECK_FW_MAGIC;

    vmxDeckBlInfo_t info   = {0};
    info.protocolMajor     = VMXDECK_BL_PROTOCOL_MAJOR;
    info.protocolMinor     = VMXDECK_BL_PROTOCOL_MINOR;
    info.maxPayload        = VMXDECK_BL_MAX_PAYLOAD;
    info.capabilities      = pConfig->capabilities;
    info.bootloaderVersion = pConfig->bootloaderVersion;
    info.boardId           = pConfig->boardId;
    (void)memcpy(info.uid, pConfig->uid, sizeof info.uid);
    info.slotAddress  = pConfig->pLayout->slotAddress;
    info.slotSize     = pConfig->pLayout->slotSize;
    info.state        = (uint8_t)pSession->state;
    info.entryReason  = (uint8_t)pSession->reason;
    info.appStatus    = pSession->appStatus;
    info.uploadStatus = pSession->uploadStatus;
    info.appVersion =
        bMagic ? vmxDeckFwReadU32(&header[VMXDECK_FW_OFF_VERSION]) : 0U;
    info.appHashPrefix =
        bMagic ? vmxDeckFwReadU32(&header[VMXDECK_FW_OFF_BODY_HASH]) : 0U;
    info.optionBytes = pHal->optionBytes(pHal->pCtx);

    uint8_t payload[SessionInfoCapacity];
    payload[0] = (uint8_t)VMXDECK_BL_OK;
    vmxDeckBlInfoEncodePrefix(&info, &payload[1]);
    size_t len = VMXDECK_BL_INFO_PREFIX_SIZE;

    uint8_t     *pBody = &payload[1];
    const size_t cap   = sizeof payload - 1U;
    uint8_t      word[5];
    (void)vmxDeckBlInfoAppendTlv(
        pBody, cap, &len, VMXDECK_BL_TLV_GIT_SHA, pConfig->gitSha,
        sizeof pConfig->gitSha
    );
    vmxDeckFwWriteU32(word, pSession->pMailbox->resetCause);
    (void)vmxDeckBlInfoAppendTlv(
        pBody, cap, &len, VMXDECK_BL_TLV_RESET_FLAGS, word, 4U
    );
    word[0] = (uint8_t)((pSession->pMailbox->crashCount > 255U)
                            ? 255U
                            : pSession->pMailbox->crashCount);
    vmxDeckFwWriteU32(&word[1], pSession->pMailbox->lastFault);
    (void)vmxDeckBlInfoAppendTlv(
        pBody, cap, &len, VMXDECK_BL_TLV_CRASH, word, 5U
    );
    (void)vmxDeckBlInfoAppendTlv(
        pBody, cap, &len, VMXDECK_BL_TLV_KEY_IDS, pConfig->keyIds,
        pConfig->keyCount
    );
    (void)vmxDeckBlInfoAppendTlv(
        pBody, cap, &len, VMXDECK_BL_TLV_SLOT_HEADER_LO, header, 128U
    );
    (void)vmxDeckBlInfoAppendTlv(
        pBody, cap, &len, VMXDECK_BL_TLV_SLOT_HEADER_HI, &header[128], 128U
    );

    sessionSend(
        pSession, (uint8_t)(pFrame->type | VMXDECK_BL_RESPONSE_BIT),
        pFrame->seq, payload, (uint16_t)(1U + len)
    );
}

static void
sessionHandleBegin
(
    vmxDeckBlSession_t     *pSession,
    const vmxDeckBlFrame_t *pFrame
)
{
    const vmxDeckBlHal_t    *pHal    = pSession->pHal;
    const vmxDeckBlConfig_t *pConfig = pSession->pConfig;

    if ((pSession->state == VMXDECK_BL_STATE_CONSENT) ||
        (pSession->state == VMXDECK_BL_STATE_ERASING))
    {
        sessionReply(pSession, pFrame, VMXDECK_BL_ERR_BAD_STATE, NULL, 0U);
        return;
    }
    if (pFrame->payloadLen < VMXDECK_BL_BEGIN_REQUEST_SIZE)
    {
        sessionReply(pSession, pFrame, VMXDECK_BL_ERR_BAD_FRAME, NULL, 0U);
        return;
    }
    const uint8_t          *pHeader = pFrame->pPayload;
    const uint8_t           flags   = pFrame->pPayload[VMXDECK_FW_HEADER_SIZE];
    const vmxDeckFwLimits_t limits  = vmxDeckBlLimits(pConfig);
    const vmxDeckBlStatus_t verdict =
        sessionVerdictStatus(vmxDeckFwHeaderCheck(pHeader, &limits, true));
    vmxDeckBlStatus_t refusal = verdict;
    const int         policy  = (refusal == VMXDECK_BL_OK)
                                    ? vmxDeckBlSignaturePolicy(pConfig, pHeader)
                                    : 0;
    if (policy < 0)
    {
        refusal = VMXDECK_BL_ERR_BAD_SIGNATURE;
    }
    else if ((refusal == VMXDECK_BL_OK) && !sessionPowerSafe(pSession))
    {
        refusal = VMXDECK_BL_ERR_UNSAFE_POWER;
    }
    if (refusal != VMXDECK_BL_OK)
    {
        sessionRefuse(pSession, pFrame, refusal);
        return;
    }

    (void)memcpy(pSession->header, pHeader, VMXDECK_FW_HEADER_SIZE);
    pSession->bNeedsConsent = policy > 0;
    pSession->bBeginSeen    = true;
    pSession->bAbortPending = false;
    pSession->lastError     = 0U;

    vmxDeckBlSlot_t slot;
    vmxDeckBlSlotRead(pHal, pConfig, &slot);
    const bool bResumable = (((flags & VMXDECK_BL_BEGIN_ERASE_ANYWAY) == 0U) &&
                             (slot.uploadOpen == VMXDECK_SLOT_WORD_SET) &&
                             (memcmp(
                                  &slot.header[VMXDECK_FW_CRC_BEGIN],
                                  &pHeader[VMXDECK_FW_CRC_BEGIN],
                                  VMXDECK_FW_HEADER_SIZE - VMXDECK_FW_CRC_BEGIN
                              ) == 0) &&
                             (!pSession->bNeedsConsent ||
                              (slot.consented == VMXDECK_SLOT_WORD_SET))) != 0;

    uint8_t resumed = 0U;
    if (bResumable && vmxDeckBlSlotProgramWord(
                          pHal, pConfig, VMXDECK_SLOT_OFF_UPLOAD_OPEN,
                          VMXDECK_SLOT_SET_UPLOAD_OPEN
                      ))
    {
        resumed = 1U;
        sessionEnterReceiving(pSession);
        if (slot.bMagic)
        {
            pSession->state        = VMXDECK_BL_STATE_FINISHED;
            pSession->uploadStatus = (uint8_t)VMXDECK_BL_UPLOAD_FINISHED;
            pSession->appStatus    = (uint8_t)VMXDECK_BL_APP_UNCONFIRMED;
        }
    }
    else if (pSession->bNeedsConsent)
    {
        pSession->state          = VMXDECK_BL_STATE_CONSENT;
        pSession->consentStartMs = pHal->nowMs(pHal->pCtx);
        pSession->bButtonWasDown = pHal->buttonDown(pHal->pCtx);
        sessionShow(pSession);
    }
    else
    {
        sessionStartErase(pSession);
    }
    sessionReply(pSession, pFrame, VMXDECK_BL_OK, &resumed, 1U);
}

static void
sessionHandleWrite
(
    vmxDeckBlSession_t     *pSession,
    const vmxDeckBlFrame_t *pFrame
)
{
    const vmxDeckBlHal_t    *pHal        = pSession->pHal;
    const vmxDeckBlConfig_t *pConfig     = pSession->pConfig;
    uint8_t                  accepted[4] = {0};

    if ((pSession->state != VMXDECK_BL_STATE_RECEIVING) &&
        (pSession->state != VMXDECK_BL_STATE_FINISHED))
    {
        sessionReply(pSession, pFrame, VMXDECK_BL_ERR_BAD_STATE, accepted, 4U);
        return;
    }
    if (pFrame->payloadLen < VMXDECK_BL_WRITE_HEADER_SIZE)
    {
        sessionReply(pSession, pFrame, VMXDECK_BL_ERR_BAD_FRAME, accepted, 4U);
        return;
    }
    const uint32_t offset = vmxDeckFwReadU32(pFrame->pPayload);
    const uint32_t dataLen =
        (uint32_t)pFrame->payloadLen - VMXDECK_BL_WRITE_HEADER_SIZE;
    const uint8_t *pData    = &pFrame->pPayload[VMXDECK_BL_WRITE_HEADER_SIZE];
    const uint32_t bodySize = sessionBodySize(pSession);
    if ((dataLen == 0U) || ((dataLen % 4U) != 0U) || ((offset % 4U) != 0U) ||
        (offset > bodySize) || (dataLen > (bodySize - offset)))
    {
        sessionReply(
            pSession, pFrame, VMXDECK_BL_ERR_OUT_OF_RANGE, accepted, 4U
        );
        return;
    }
    if (!sessionPowerSafe(pSession))
    {
        sessionReply(
            pSession, pFrame, VMXDECK_BL_ERR_UNSAFE_POWER, accepted, 4U
        );
        return;
    }

    const uint32_t base = vmxDeckBlBodyAddress(pConfig) + offset;
    for (uint32_t i = 0U; i < dataLen; i += 4U)
    {
        const uint32_t value = vmxDeckFwReadU32(&pData[i]);
        uint8_t        oldBytes[4];
        pHal->flashRead(pHal->pCtx, base + i, oldBytes, sizeof oldBytes);
        const uint32_t    old    = vmxDeckFwReadU32(oldBytes);
        vmxDeckBlStatus_t status = VMXDECK_BL_OK;
        if ((old & value) != value)
        {
            status = VMXDECK_BL_ERR_NOT_ERASED;
        }
        /* Program even when it already reads right: a cut program can leave
         * a bit that reads correctly by chance; programming again settles it. */
        else if ((value != VMXDECK_SLOT_WORD_ERASED) &&
                 !pHal->flashProgramWord(pHal->pCtx, base + i, value))
        {
            status = VMXDECK_BL_ERR_FLASH;
        }
        else
        {
            pHal->flashRead(pHal->pCtx, base + i, oldBytes, sizeof oldBytes);
            if (vmxDeckFwReadU32(oldBytes) != value)
            {
                status = VMXDECK_BL_ERR_FLASH;
            }
        }
        if (status != VMXDECK_BL_OK)
        {
            vmxDeckFwWriteU32(accepted, i);
            sessionReply(pSession, pFrame, status, accepted, 4U);
            return;
        }
    }
    pHal->watchdogKick(pHal->pCtx);
    if ((offset + dataLen) > pSession->progressDone)
    {
        pSession->progressDone = offset + dataLen;
    }
    sessionShow(pSession);
    vmxDeckFwWriteU32(accepted, dataLen);
    sessionReply(pSession, pFrame, VMXDECK_BL_OK, accepted, 4U);
}

static vmxDeckBlStatus_t
sessionVerifyBody
(
    vmxDeckBlSession_t *pSession,
    const uint8_t       header[VMXDECK_FW_HEADER_SIZE]
)
{
    const vmxDeckBlHal_t    *pHal    = pSession->pHal;
    const vmxDeckBlConfig_t *pConfig = pSession->pConfig;
    const uint32_t           bodySize =
        vmxDeckFwReadU32(&header[VMXDECK_FW_OFF_BODY_SIZE]);

    if (!vmxDeckBlSlotBodyCrcMatches(pHal, pConfig, header))
    {
        return VMXDECK_BL_ERR_HASH_MISMATCH;
    }
    vmxDeckFwHash_t hash;
    vmxDeckFwHashInit(&hash);
    uint8_t chunk[SessionReadChunk];
    for (uint32_t pos = 0U; pos < bodySize; pos += SessionReadChunk)
    {
        const uint32_t n = ((bodySize - pos) < SessionReadChunk)
                               ? (bodySize - pos)
                               : SessionReadChunk;
        pHal->flashRead(
            pHal->pCtx, vmxDeckBlBodyAddress(pConfig) + pos, chunk, n
        );
        vmxDeckFwHashUpdate(&hash, chunk, n);
        if ((pos % 16384U) == 0U)
        {
            pHal->watchdogKick(pHal->pCtx);
        }
    }
    uint8_t digest[VMXDECK_FW_BODY_HASH_SIZE];
    vmxDeckFwHashFinal(&hash, digest);
    if (memcmp(digest, &header[VMXDECK_FW_OFF_BODY_HASH], sizeof digest) != 0)
    {
        return VMXDECK_BL_ERR_HASH_MISMATCH;
    }
    return VMXDECK_BL_OK;
}

static void
sessionHandleFinish
(
    vmxDeckBlSession_t     *pSession,
    const vmxDeckBlFrame_t *pFrame
)
{
    const vmxDeckBlHal_t    *pHal    = pSession->pHal;
    const vmxDeckBlConfig_t *pConfig = pSession->pConfig;

    if ((pSession->state != VMXDECK_BL_STATE_RECEIVING) &&
        (pSession->state != VMXDECK_BL_STATE_FINISHED))
    {
        sessionReply(pSession, pFrame, VMXDECK_BL_ERR_BAD_STATE, NULL, 0U);
        return;
    }
    if (!sessionPowerSafe(pSession))
    {
        sessionRefuse(pSession, pFrame, VMXDECK_BL_ERR_UNSAFE_POWER);
        return;
    }

    /* Everything is checked again from flash, not from what BEGIN received. */
    vmxDeckBlSlot_t slot;
    vmxDeckBlSlotRead(pHal, pConfig, &slot);
    if (memcmp(
            &slot.header[VMXDECK_FW_CRC_BEGIN],
            &pSession->header[VMXDECK_FW_CRC_BEGIN],
            VMXDECK_FW_HEADER_SIZE - VMXDECK_FW_CRC_BEGIN
        ) != 0)
    {
        sessionRefuse(pSession, pFrame, VMXDECK_BL_ERR_FLASH);
        return;
    }
    const vmxDeckBlStatus_t verdict = sessionVerdictStatus(slot.verdict);
    if (verdict != VMXDECK_BL_OK)
    {
        sessionRefuse(pSession, pFrame, verdict);
        return;
    }
    const int policy = vmxDeckBlSignaturePolicy(pConfig, slot.header);
    if (policy < 0)
    {
        sessionRefuse(pSession, pFrame, VMXDECK_BL_ERR_BAD_SIGNATURE);
        return;
    }
    if ((policy > 0) && (slot.consented != VMXDECK_SLOT_WORD_SET))
    {
        sessionRefuse(pSession, pFrame, VMXDECK_BL_ERR_CONSENT_DENIED);
        return;
    }
    const vmxDeckBlStatus_t body = sessionVerifyBody(pSession, slot.header);
    if (body != VMXDECK_BL_OK)
    {
        sessionRefuse(pSession, pFrame, body);
        return;
    }
    /* The magic goes last, and is programmed again if a cut left it weak. */
    if (!vmxDeckBlSlotProgramWord(
            pHal, pConfig, VMXDECK_FW_OFF_MAGIC, VMXDECK_FW_MAGIC
        ))
    {
        sessionRefuse(pSession, pFrame, VMXDECK_BL_ERR_FLASH);
        return;
    }

    pSession->state               = VMXDECK_BL_STATE_FINISHED;
    pSession->uploadStatus        = (uint8_t)VMXDECK_BL_UPLOAD_FINISHED;
    pSession->appStatus           = (uint8_t)VMXDECK_BL_APP_UNCONFIRMED;
    pSession->pMailbox->requests |= VMXDECK_MAILBOX_REQ_FIRST_BOOT_AFTER_UPDATE;
    pSession->pMailbox->crashCount = 0U;
    vmxDeckMailboxSeal(pSession->pMailbox);
    sessionShow(pSession);

    const uint8_t policyByte = (policy > 0)
                                   ? (uint8_t)VMXDECK_BL_POLICY_CONSENTED
                                   : (uint8_t)VMXDECK_BL_POLICY_SIGNED;
    sessionReply(pSession, pFrame, VMXDECK_BL_OK, &policyByte, 1U);
}

static void
sessionHandleStatus
(
    vmxDeckBlSession_t     *pSession,
    const vmxDeckBlFrame_t *pFrame
)
{
    uint8_t extra[VMXDECK_BL_STATUS_RESPONSE_SIZE - 1U];
    extra[0] = (uint8_t)pSession->state;
    extra[1] = (uint8_t)VMXDECK_BL_OP_NONE;
    if (pSession->state == VMXDECK_BL_STATE_ERASING)
    {
        extra[1] = (uint8_t)VMXDECK_BL_OP_ERASE;
    }
    else if (pSession->state == VMXDECK_BL_STATE_CONSENT)
    {
        extra[1] = (uint8_t)VMXDECK_BL_OP_CONSENT;
    }
    vmxDeckFwWriteU32(&extra[2], pSession->progressDone);
    vmxDeckFwWriteU32(&extra[6], pSession->progressTotal);
    extra[10] = pSession->lastError;
    sessionReply(pSession, pFrame, VMXDECK_BL_OK, extra, sizeof extra);
}

static void
sessionHandleAbort
(
    vmxDeckBlSession_t     *pSession,
    const vmxDeckBlFrame_t *pFrame
)
{
    if (pSession->state == VMXDECK_BL_STATE_ERASING)
    {
        pSession->bAbortPending = true;
    }
    else if (pSession->state == VMXDECK_BL_STATE_CONSENT)
    {
        /* The computer stopped waiting for the knob: not accepted. */
        sessionFail(pSession, VMXDECK_BL_ERR_CONSENT_DENIED);
    }
    else
    {
        pSession->state = VMXDECK_BL_STATE_IDLE;
        sessionShow(pSession);
    }
    sessionReply(pSession, pFrame, VMXDECK_BL_OK, NULL, 0U);
}

static void
sessionHandleReboot
(
    vmxDeckBlSession_t     *pSession,
    const vmxDeckBlFrame_t *pFrame
)
{
    if (pSession->state == VMXDECK_BL_STATE_ERASING)
    {
        sessionReply(pSession, pFrame, VMXDECK_BL_ERR_BAD_STATE, NULL, 0U);
        return;
    }
    if (pFrame->payloadLen < VMXDECK_BL_REBOOT_REQUEST_SIZE)
    {
        sessionReply(pSession, pFrame, VMXDECK_BL_ERR_BAD_FRAME, NULL, 0U);
        return;
    }
    if (pFrame->pPayload[0] == VMXDECK_BL_REBOOT_STAY)
    {
        pSession->pMailbox->requests |= VMXDECK_MAILBOX_REQ_ENTER_BOOTLOADER;
    }
    else
    {
        /* The host chose to run the app: give it a fresh crash budget. */
        pSession->pMailbox->requests   &= ~VMXDECK_MAILBOX_REQ_ENTER_BOOTLOADER;
        pSession->pMailbox->crashCount  = 0U;
    }
    vmxDeckMailboxSeal(pSession->pMailbox);
    pSession->pendingAction = VMXDECK_BL_SESSION_RESET;
    sessionReply(pSession, pFrame, VMXDECK_BL_OK, NULL, 0U);
}

static void
sessionOnFrame
(
    const vmxDeckBlFrame_t *pFrame,
    void                   *pUserData
)
{
    vmxDeckBlSession_t *pSession = (vmxDeckBlSession_t *)pUserData;
    if (((pFrame->type & VMXDECK_BL_RESPONSE_BIT) != 0U) ||
        (pSession->pendingAction != VMXDECK_BL_SESSION_CONTINUE))
    {
        return;
    }
    switch (pFrame->type)
    {
        case VMXDECK_BL_CMD_GET_INFO:
            sessionHandleInfo(pSession, pFrame);
            break;
        case VMXDECK_BL_CMD_BEGIN: sessionHandleBegin(pSession, pFrame); break;
        case VMXDECK_BL_CMD_WRITE: sessionHandleWrite(pSession, pFrame); break;
        case VMXDECK_BL_CMD_FINISH:
            sessionHandleFinish(pSession, pFrame);
            break;
        case VMXDECK_BL_CMD_STATUS:
            sessionHandleStatus(pSession, pFrame);
            break;
        case VMXDECK_BL_CMD_ABORT: sessionHandleAbort(pSession, pFrame); break;
        case VMXDECK_BL_CMD_REBOOT:
            sessionHandleReboot(pSession, pFrame);
            break;
        default:
            sessionReply(
                pSession, pFrame, VMXDECK_BL_ERR_UNSUPPORTED, NULL, 0U
            );
            break;
    }
}

/* ==== Public Function Implementations ===================================== */

void
vmxDeckBlSessionInit
(
    vmxDeckBlSession_t          *pSession,
    const vmxDeckBlHal_t        *pHal,
    const vmxDeckBlConfig_t     *pConfig,
    vmxDeckMailbox_t            *pMailbox,
    const vmxDeckBlBootResult_t *pBoot
)
{
    (void)memset(pSession, 0, sizeof *pSession);
    pSession->pHal     = pHal;
    pSession->pConfig  = pConfig;
    pSession->pMailbox = pMailbox;
    vmxDeckBlDecoderInit(&pSession->decoder);
    pSession->state     = VMXDECK_BL_STATE_IDLE;
    pSession->reason    = pBoot->reason;
    pSession->appStatus = pBoot->appStatus;
    pSession->uploadStatus =
        (pBoot->appStatus == (uint8_t)VMXDECK_BL_APP_UNFINISHED)
            ? (uint8_t)VMXDECK_BL_UPLOAD_OPEN
            : 0U;
    pSession->bAppConfirmedAtBoot =
        ((pBoot->bAppValid && pBoot->bAppConfirmed) != 0);
    pSession->pendingAction = VMXDECK_BL_SESSION_CONTINUE;
    pSession->enteredMs     = pHal->nowMs(pHal->pCtx);
    pSession->view.state    = 0xFFU;
    sessionShow(pSession);
}

void
vmxDeckBlSessionFeed
(
    vmxDeckBlSession_t *pSession,
    const uint8_t      *pData,
    size_t              len
)
{
    vmxDeckBlDecoderFeed(
        &pSession->decoder, pData, len, sessionOnFrame, pSession
    );
}

vmxDeckBlSessionAction_t
vmxDeckBlSessionPoll
(
    vmxDeckBlSession_t *pSession
)
{
    const vmxDeckBlHal_t *pHal = pSession->pHal;
    pHal->watchdogKick(pHal->pCtx);

    if (pSession->pendingAction != VMXDECK_BL_SESSION_CONTINUE)
    {
        return pSession->pendingAction;
    }

    const uint32_t now = pHal->nowMs(pHal->pCtx);
    switch (pSession->state)
    {
        case VMXDECK_BL_STATE_ERASING: sessionEraseStep(pSession); break;

        case VMXDECK_BL_STATE_CONSENT:
        {
            const bool bDown = pHal->buttonDown(pHal->pCtx);
            if (bDown && !pSession->bButtonWasDown)
            {
                sessionStartErase(pSession);
            }
            else if ((now - pSession->consentStartMs) >=
                     pSession->pConfig->consentTimeoutMs)
            {
                sessionFail(pSession, VMXDECK_BL_ERR_CONSENT_DENIED);
            }
            pSession->bButtonWasDown = bDown;
            break;
        }

        default: break;
    }

    const bool bIdleEntry =
        ((pSession->reason == VMXDECK_BL_REASON_REQUESTED) ||
         (pSession->reason == VMXDECK_BL_REASON_BUTTON)) != 0;
    if (bIdleEntry && pSession->bAppConfirmedAtBoot && !pSession->bBeginSeen &&
        ((now - pSession->enteredMs) >= pSession->pConfig->idleTimeoutMs))
    {
        pSession->pMailbox->requests &= ~VMXDECK_MAILBOX_REQ_ENTER_BOOTLOADER;
        vmxDeckMailboxSeal(pSession->pMailbox);
        pSession->pendingAction = VMXDECK_BL_SESSION_RESET;
    }
    return pSession->pendingAction;
}
