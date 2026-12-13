/**
 * @file bl_session.c
 * @brief Update mode: request handling, the BEGIN erase sequence, writes,
 *        the FINISH check, and timeouts.
 */

/* ==== Application Includes ================================================ */

#include <embr/boot/core/bl_session.h>
#include <embr/boot/core/bl_slot.h>

/* ==== Library Includes ==================================================== */

#include <embr/boot/image/image_crypto.h>
#include <embr/boot/protocol/bl_info.h>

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
    embrBootSession_t *pSession,
    uint8_t            type,
    uint8_t            seq,
    const uint8_t     *pPayload,
    uint16_t           payloadLen
)
{
    size_t len = 0U;
    if (embrBootFrameEncode(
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
    embrBootSession_t     *pSession,
    const embrBootFrame_t *pFrame,
    embrBootStatus_t       status,
    const uint8_t         *pExtra,
    uint16_t               extraLen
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
        pSession, (uint8_t)(pFrame->type | EMBR_BOOT_RESPONSE_BIT), pFrame->seq,
        payload, (uint16_t)(1U + extraLen)
    );
}

static void
sessionShow
(
    embrBootSession_t *pSession
)
{
    embrBootView_t view = {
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
    embrBootSession_t *pSession,
    embrBootStatus_t   status
)
{
    pSession->state         = EMBR_BOOT_STATE_IDLE;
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
    embrBootSession_t     *pSession,
    const embrBootFrame_t *pFrame,
    embrBootStatus_t       status
)
{
    pSession->lastError = (uint8_t)status;
    sessionReply(pSession, pFrame, status, NULL, 0U);
    sessionShow(pSession);
}

static bool
sessionPowerSafe
(
    const embrBootSession_t *pSession
)
{
    if (!pSession->pConfig->bRequireBor)
    {
        return true;
    }
    const uint32_t bor = (pSession->pHal->optionBytes(pSession->pHal->pCtx) >>
                          EMBR_BOOT_OPT_BOR_SHIFT) &
                         EMBR_BOOT_OPT_BOR_MASK;
    /* BOR_LEV 0b00 is level 3 (about 2.7 V), the level the one-time install sets. */
    return bor == 0U;
}

static embrBootStatus_t
sessionVerdictStatus
(
    embrBootImageHeaderVerdict_t verdict
)
{
    switch (verdict)
    {
        case EMBR_BOOT_IMAGE_HEADER_OK: return EMBR_BOOT_OK;
        case EMBR_BOOT_IMAGE_HEADER_WRONG_BOARD:
            return EMBR_BOOT_ERR_WRONG_BOARD;
        case EMBR_BOOT_IMAGE_HEADER_BODY_TOO_LARGE:
            return EMBR_BOOT_ERR_TOO_LARGE;
        case EMBR_BOOT_IMAGE_HEADER_NEEDS_NEWER_BOOTLOADER:
            return EMBR_BOOT_ERR_NEEDS_NEWER_BOOTLOADER;
        default: return EMBR_BOOT_ERR_BAD_HEADER;
    }
}

static uint32_t
sessionBodySize
(
    const embrBootSession_t *pSession
)
{
    return embrBootImageReadU32(
        &pSession->header[EMBR_BOOT_IMAGE_OFF_BODY_SIZE]
    );
}

/** @brief Plans the erase of every sector the body touches. */
static void
sessionStartErase
(
    embrBootSession_t *pSession
)
{
    const embrBootLayout_t *pLayout = pSession->pConfig->pLayout;
    const uint32_t          end =
        embrBootBodyAddress(pSession->pConfig) + sessionBodySize(pSession);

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
    pSession->eraseStep    = EMBR_BOOT_STEP_ZERO_MAGIC;
    pSession->state        = EMBR_BOOT_STATE_ERASING;
    pSession->appStatus    = (uint8_t)EMBR_BOOT_APP_NONE;
    pSession->uploadStatus = (uint8_t)EMBR_BOOT_UPLOAD_NONE;
    sessionShow(pSession);
}

static void
sessionEnterReceiving
(
    embrBootSession_t *pSession
)
{
    pSession->state         = EMBR_BOOT_STATE_RECEIVING;
    pSession->uploadStatus  = (uint8_t)EMBR_BOOT_UPLOAD_OPEN;
    pSession->appStatus     = (uint8_t)EMBR_BOOT_APP_UNFINISHED;
    pSession->progressDone  = 0U;
    pSession->progressTotal = sessionBodySize(pSession);
    sessionShow(pSession);
}

/** @brief Blank-checks the next stretch of the erased sectors. */
static void
sessionBlankCheckStep
(
    embrBootSession_t *pSession
)
{
    const embrBootHal_t    *pHal    = pSession->pHal;
    const embrBootLayout_t *pLayout = pSession->pConfig->pLayout;

    if (pSession->bAbortPending)
    {
        sessionFail(pSession, EMBR_BOOT_OK);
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
                sessionFail(pSession, EMBR_BOOT_ERR_FLASH);
                return;
            }
        }
        pSession->blankCursor += SessionReadChunk;
    }
    pHal->watchdogKick(pHal->pCtx);
    if (pSession->blankCursor >= end)
    {
        pSession->eraseStep = EMBR_BOOT_STEP_WRITE_HEADER;
    }
}

/** @brief Programs the header (all but the magic) and, if needed, CONSENTED. */
static void
sessionWriteHeader
(
    embrBootSession_t *pSession
)
{
    const embrBootHal_t    *pHal    = pSession->pHal;
    const embrBootConfig_t *pConfig = pSession->pConfig;

    /* Every header byte but the magic, which FINISH writes last. */
    for (uint32_t offset = EMBR_BOOT_IMAGE_CRC_BEGIN;
         offset < EMBR_BOOT_IMAGE_HEADER_SIZE; offset += 4U)
    {
        const uint32_t value = embrBootImageReadU32(&pSession->header[offset]);
        if ((value != EMBR_BOOT_SLOT_WORD_ERASED) &&
            !embrBootSlotProgramWord(
                pHal, pConfig, EMBR_BOOT_SLOT_OFF_HEADER + offset, value
            ))
        {
            sessionFail(pSession, EMBR_BOOT_ERR_FLASH);
            return;
        }
    }
    if (pSession->bNeedsConsent &&
        !embrBootSlotProgramWord(
            pHal, pConfig, EMBR_BOOT_SLOT_OFF_CONSENTED,
            EMBR_BOOT_SLOT_SET_CONSENTED
        ))
    {
        sessionFail(pSession, EMBR_BOOT_ERR_FLASH);
        return;
    }
    pSession->eraseStep = EMBR_BOOT_STEP_MARK_OPEN;
}

/** @brief One step of BEGIN's sequence: zero the magic, erase, blank-check, header, marks. */
static void
sessionEraseStep
(
    embrBootSession_t *pSession
)
{
    const embrBootHal_t    *pHal    = pSession->pHal;
    const embrBootConfig_t *pConfig = pSession->pConfig;
    const embrBootLayout_t *pLayout = pConfig->pLayout;

    switch (pSession->eraseStep)
    {
        case EMBR_BOOT_STEP_ZERO_MAGIC:
            if ((embrBootSlotReadWord(
                     pHal, pConfig, EMBR_BOOT_IMAGE_OFF_MAGIC
                 ) != 0U) &&
                !embrBootSlotProgramWord(
                    pHal, pConfig, EMBR_BOOT_IMAGE_OFF_MAGIC, 0U
                ))
            {
                sessionFail(pSession, EMBR_BOOT_ERR_FLASH);
                return;
            }
            pSession->eraseStep = EMBR_BOOT_STEP_ERASE_START;
            break;

        case EMBR_BOOT_STEP_ERASE_START:
            if (pSession->bAbortPending)
            {
                sessionFail(pSession, EMBR_BOOT_OK);
                return;
            }
            if (!pHal->flashEraseStart(
                    pHal->pCtx, pLayout->pSectors[pSession->eraseSector].index
                ))
            {
                sessionFail(pSession, EMBR_BOOT_ERR_FLASH);
                return;
            }
            pSession->eraseStep = EMBR_BOOT_STEP_ERASE_WAIT;
            break;

        case EMBR_BOOT_STEP_ERASE_WAIT:
        {
            const embrBootEraseState_t erase = pHal->flashErasePoll(pHal->pCtx);
            if (erase == EMBR_BOOT_ERASE_BUSY)
            {
                return;
            }
            if (erase == EMBR_BOOT_ERASE_ERROR)
            {
                sessionFail(pSession, EMBR_BOOT_ERR_FLASH);
                return;
            }
            pSession->progressDone +=
                pLayout->pSectors[pSession->eraseSector].size;
            pSession->eraseSector++;
            if (pSession->eraseSector < pSession->eraseSectorEnd)
            {
                pSession->eraseStep = EMBR_BOOT_STEP_ERASE_START;
            }
            else
            {
                pSession->blankCursor = pLayout->slotAddress;
                pSession->eraseStep   = EMBR_BOOT_STEP_BLANK_CHECK;
            }
            sessionShow(pSession);
            break;
        }

        case EMBR_BOOT_STEP_BLANK_CHECK: sessionBlankCheckStep(pSession); break;

        case EMBR_BOOT_STEP_WRITE_HEADER: sessionWriteHeader(pSession); break;

        case EMBR_BOOT_STEP_MARK_OPEN:
            if (!embrBootSlotProgramWord(
                    pHal, pConfig, EMBR_BOOT_SLOT_OFF_UPLOAD_OPEN,
                    EMBR_BOOT_SLOT_SET_UPLOAD_OPEN
                ))
            {
                sessionFail(pSession, EMBR_BOOT_ERR_FLASH);
                return;
            }
            if (pSession->bAbortPending)
            {
                pSession->uploadStatus = (uint8_t)EMBR_BOOT_UPLOAD_OPEN;
                pSession->appStatus    = (uint8_t)EMBR_BOOT_APP_UNFINISHED;
                sessionFail(pSession, EMBR_BOOT_OK);
                return;
            }
            sessionEnterReceiving(pSession);
            break;

        default: sessionFail(pSession, EMBR_BOOT_ERR_FLASH); break;
    }
}

static void
sessionHandleInfo
(
    embrBootSession_t     *pSession,
    const embrBootFrame_t *pFrame
)
{
    const embrBootHal_t    *pHal    = pSession->pHal;
    const embrBootConfig_t *pConfig = pSession->pConfig;

    uint8_t header[EMBR_BOOT_IMAGE_HEADER_SIZE];
    pHal->flashRead(
        pHal->pCtx, pConfig->pLayout->slotAddress, header, sizeof header
    );
    const bool bMagic =
        embrBootImageReadU32(&header[EMBR_BOOT_IMAGE_OFF_MAGIC]) ==
        EMBR_BOOT_IMAGE_MAGIC;

    embrBootInfo_t info    = {0};
    info.protocolMajor     = EMBR_BOOT_PROTOCOL_MAJOR;
    info.protocolMinor     = EMBR_BOOT_PROTOCOL_MINOR;
    info.maxPayload        = EMBR_BOOT_MAX_PAYLOAD;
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
        bMagic ? embrBootImageReadU32(&header[EMBR_BOOT_IMAGE_OFF_VERSION])
               : 0U;
    info.appHashPrefix =
        bMagic ? embrBootImageReadU32(&header[EMBR_BOOT_IMAGE_OFF_BODY_HASH])
               : 0U;
    info.optionBytes = pHal->optionBytes(pHal->pCtx);

    uint8_t payload[SessionInfoCapacity];
    payload[0] = (uint8_t)EMBR_BOOT_OK;
    embrBootInfoEncodePrefix(&info, &payload[1]);
    size_t len = EMBR_BOOT_INFO_PREFIX_SIZE;

    uint8_t     *pBody = &payload[1];
    const size_t cap   = sizeof payload - 1U;
    uint8_t      word[5];
    (void)embrBootInfoAppendTlv(
        pBody, cap, &len, EMBR_BOOT_TLV_GIT_SHA, pConfig->gitSha,
        sizeof pConfig->gitSha
    );
    embrBootImageWriteU32(word, pSession->pMailbox->resetCause);
    (void)embrBootInfoAppendTlv(
        pBody, cap, &len, EMBR_BOOT_TLV_RESET_FLAGS, word, 4U
    );
    word[0] = (uint8_t)((pSession->pMailbox->crashCount > 255U)
                            ? 255U
                            : pSession->pMailbox->crashCount);
    embrBootImageWriteU32(&word[1], pSession->pMailbox->lastFault);
    (void)embrBootInfoAppendTlv(
        pBody, cap, &len, EMBR_BOOT_TLV_CRASH, word, 5U
    );
    (void)embrBootInfoAppendTlv(
        pBody, cap, &len, EMBR_BOOT_TLV_KEY_IDS, pConfig->keyIds,
        pConfig->keyCount
    );
    (void)embrBootInfoAppendTlv(
        pBody, cap, &len, EMBR_BOOT_TLV_SLOT_HEADER_LO, header, 128U
    );
    (void)embrBootInfoAppendTlv(
        pBody, cap, &len, EMBR_BOOT_TLV_SLOT_HEADER_HI, &header[128], 128U
    );

    sessionSend(
        pSession, (uint8_t)(pFrame->type | EMBR_BOOT_RESPONSE_BIT), pFrame->seq,
        payload, (uint16_t)(1U + len)
    );
}

static void
sessionHandleBegin
(
    embrBootSession_t     *pSession,
    const embrBootFrame_t *pFrame
)
{
    const embrBootHal_t    *pHal    = pSession->pHal;
    const embrBootConfig_t *pConfig = pSession->pConfig;

    if ((pSession->state == EMBR_BOOT_STATE_CONSENT) ||
        (pSession->state == EMBR_BOOT_STATE_ERASING))
    {
        sessionReply(pSession, pFrame, EMBR_BOOT_ERR_BAD_STATE, NULL, 0U);
        return;
    }
    if (pFrame->payloadLen < EMBR_BOOT_BEGIN_REQUEST_SIZE)
    {
        sessionReply(pSession, pFrame, EMBR_BOOT_ERR_BAD_FRAME, NULL, 0U);
        return;
    }
    const uint8_t *pHeader = pFrame->pPayload;
    const uint8_t  flags   = pFrame->pPayload[EMBR_BOOT_IMAGE_HEADER_SIZE];
    const embrBootImageLimits_t limits = embrBootLimits(pConfig);
    const embrBootStatus_t      verdict =
        sessionVerdictStatus(embrBootImageHeaderCheck(pHeader, &limits, true));
    embrBootStatus_t refusal = verdict;
    const int        policy  = (refusal == EMBR_BOOT_OK)
                                   ? embrBootSignaturePolicy(pConfig, pHeader)
                                   : 0;
    if (policy < 0)
    {
        refusal = EMBR_BOOT_ERR_BAD_SIGNATURE;
    }
    else if ((refusal == EMBR_BOOT_OK) && !sessionPowerSafe(pSession))
    {
        refusal = EMBR_BOOT_ERR_UNSAFE_POWER;
    }
    if (refusal != EMBR_BOOT_OK)
    {
        sessionRefuse(pSession, pFrame, refusal);
        return;
    }

    (void)memcpy(pSession->header, pHeader, EMBR_BOOT_IMAGE_HEADER_SIZE);
    pSession->bNeedsConsent = policy > 0;
    pSession->bBeginSeen    = true;
    pSession->bAbortPending = false;
    pSession->lastError     = 0U;

    embrBootSlot_t slot;
    embrBootSlotRead(pHal, pConfig, &slot);
    const bool bResumable =
        (((flags & EMBR_BOOT_BEGIN_ERASE_ANYWAY) == 0U) &&
         (slot.uploadOpen == EMBR_BOOT_SLOT_WORD_SET) &&
         (memcmp(
              &slot.header[EMBR_BOOT_IMAGE_CRC_BEGIN],
              &pHeader[EMBR_BOOT_IMAGE_CRC_BEGIN],
              EMBR_BOOT_IMAGE_HEADER_SIZE - EMBR_BOOT_IMAGE_CRC_BEGIN
          ) == 0) &&
         (!pSession->bNeedsConsent ||
          (slot.consented == EMBR_BOOT_SLOT_WORD_SET))) != 0;

    uint8_t resumed = 0U;
    if (bResumable && embrBootSlotProgramWord(
                          pHal, pConfig, EMBR_BOOT_SLOT_OFF_UPLOAD_OPEN,
                          EMBR_BOOT_SLOT_SET_UPLOAD_OPEN
                      ))
    {
        resumed = 1U;
        sessionEnterReceiving(pSession);
        if (slot.bMagic)
        {
            pSession->state        = EMBR_BOOT_STATE_FINISHED;
            pSession->uploadStatus = (uint8_t)EMBR_BOOT_UPLOAD_FINISHED;
            pSession->appStatus    = (uint8_t)EMBR_BOOT_APP_UNCONFIRMED;
        }
    }
    else if (pSession->bNeedsConsent)
    {
        pSession->state          = EMBR_BOOT_STATE_CONSENT;
        pSession->consentStartMs = pHal->nowMs(pHal->pCtx);
        pSession->bButtonWasDown = pHal->buttonDown(pHal->pCtx);
        sessionShow(pSession);
    }
    else
    {
        sessionStartErase(pSession);
    }
    sessionReply(pSession, pFrame, EMBR_BOOT_OK, &resumed, 1U);
}

static void
sessionHandleWrite
(
    embrBootSession_t     *pSession,
    const embrBootFrame_t *pFrame
)
{
    const embrBootHal_t    *pHal        = pSession->pHal;
    const embrBootConfig_t *pConfig     = pSession->pConfig;
    uint8_t                 accepted[4] = {0};

    if ((pSession->state != EMBR_BOOT_STATE_RECEIVING) &&
        (pSession->state != EMBR_BOOT_STATE_FINISHED))
    {
        sessionReply(pSession, pFrame, EMBR_BOOT_ERR_BAD_STATE, accepted, 4U);
        return;
    }
    if (pFrame->payloadLen < EMBR_BOOT_WRITE_HEADER_SIZE)
    {
        sessionReply(pSession, pFrame, EMBR_BOOT_ERR_BAD_FRAME, accepted, 4U);
        return;
    }
    const uint32_t offset = embrBootImageReadU32(pFrame->pPayload);
    const uint32_t dataLen =
        (uint32_t)pFrame->payloadLen - EMBR_BOOT_WRITE_HEADER_SIZE;
    const uint8_t *pData    = &pFrame->pPayload[EMBR_BOOT_WRITE_HEADER_SIZE];
    const uint32_t bodySize = sessionBodySize(pSession);
    if ((dataLen == 0U) || ((dataLen % 4U) != 0U) || ((offset % 4U) != 0U) ||
        (offset > bodySize) || (dataLen > (bodySize - offset)))
    {
        sessionReply(
            pSession, pFrame, EMBR_BOOT_ERR_OUT_OF_RANGE, accepted, 4U
        );
        return;
    }
    if (!sessionPowerSafe(pSession))
    {
        sessionReply(
            pSession, pFrame, EMBR_BOOT_ERR_UNSAFE_POWER, accepted, 4U
        );
        return;
    }

    const uint32_t base = embrBootBodyAddress(pConfig) + offset;
    for (uint32_t i = 0U; i < dataLen; i += 4U)
    {
        const uint32_t value = embrBootImageReadU32(&pData[i]);
        uint8_t        oldBytes[4];
        pHal->flashRead(pHal->pCtx, base + i, oldBytes, sizeof oldBytes);
        const uint32_t   old    = embrBootImageReadU32(oldBytes);
        embrBootStatus_t status = EMBR_BOOT_OK;
        if ((old & value) != value)
        {
            status = EMBR_BOOT_ERR_NOT_ERASED;
        }
        /* Program even when it already reads right: a cut program can leave
         * a bit that reads correctly by chance; programming again settles it. */
        else if ((value != EMBR_BOOT_SLOT_WORD_ERASED) &&
                 !pHal->flashProgramWord(pHal->pCtx, base + i, value))
        {
            status = EMBR_BOOT_ERR_FLASH;
        }
        else
        {
            pHal->flashRead(pHal->pCtx, base + i, oldBytes, sizeof oldBytes);
            if (embrBootImageReadU32(oldBytes) != value)
            {
                status = EMBR_BOOT_ERR_FLASH;
            }
        }
        if (status != EMBR_BOOT_OK)
        {
            embrBootImageWriteU32(accepted, i);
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
    embrBootImageWriteU32(accepted, dataLen);
    sessionReply(pSession, pFrame, EMBR_BOOT_OK, accepted, 4U);
}

static embrBootStatus_t
sessionVerifyBody
(
    embrBootSession_t *pSession,
    const uint8_t      header[EMBR_BOOT_IMAGE_HEADER_SIZE]
)
{
    const embrBootHal_t    *pHal    = pSession->pHal;
    const embrBootConfig_t *pConfig = pSession->pConfig;
    const uint32_t          bodySize =
        embrBootImageReadU32(&header[EMBR_BOOT_IMAGE_OFF_BODY_SIZE]);

    if (!embrBootSlotBodyCrcMatches(pHal, pConfig, header))
    {
        return EMBR_BOOT_ERR_HASH_MISMATCH;
    }
    embrBootImageHash_t hash;
    embrBootImageHashInit(&hash);
    uint8_t chunk[SessionReadChunk];
    for (uint32_t pos = 0U; pos < bodySize; pos += SessionReadChunk)
    {
        const uint32_t n = ((bodySize - pos) < SessionReadChunk)
                               ? (bodySize - pos)
                               : SessionReadChunk;
        pHal->flashRead(
            pHal->pCtx, embrBootBodyAddress(pConfig) + pos, chunk, n
        );
        embrBootImageHashUpdate(&hash, chunk, n);
        if ((pos % 16384U) == 0U)
        {
            pHal->watchdogKick(pHal->pCtx);
        }
    }
    uint8_t digest[EMBR_BOOT_IMAGE_BODY_HASH_SIZE];
    embrBootImageHashFinal(&hash, digest);
    if (memcmp(digest, &header[EMBR_BOOT_IMAGE_OFF_BODY_HASH], sizeof digest) !=
        0)
    {
        return EMBR_BOOT_ERR_HASH_MISMATCH;
    }
    return EMBR_BOOT_OK;
}

static void
sessionHandleFinish
(
    embrBootSession_t     *pSession,
    const embrBootFrame_t *pFrame
)
{
    const embrBootHal_t    *pHal    = pSession->pHal;
    const embrBootConfig_t *pConfig = pSession->pConfig;

    if ((pSession->state != EMBR_BOOT_STATE_RECEIVING) &&
        (pSession->state != EMBR_BOOT_STATE_FINISHED))
    {
        sessionReply(pSession, pFrame, EMBR_BOOT_ERR_BAD_STATE, NULL, 0U);
        return;
    }
    if (!sessionPowerSafe(pSession))
    {
        sessionRefuse(pSession, pFrame, EMBR_BOOT_ERR_UNSAFE_POWER);
        return;
    }

    /* Everything is checked again from flash, not from what BEGIN received. */
    embrBootSlot_t slot;
    embrBootSlotRead(pHal, pConfig, &slot);
    if (memcmp(
            &slot.header[EMBR_BOOT_IMAGE_CRC_BEGIN],
            &pSession->header[EMBR_BOOT_IMAGE_CRC_BEGIN],
            EMBR_BOOT_IMAGE_HEADER_SIZE - EMBR_BOOT_IMAGE_CRC_BEGIN
        ) != 0)
    {
        sessionRefuse(pSession, pFrame, EMBR_BOOT_ERR_FLASH);
        return;
    }
    const embrBootStatus_t verdict = sessionVerdictStatus(slot.verdict);
    if (verdict != EMBR_BOOT_OK)
    {
        sessionRefuse(pSession, pFrame, verdict);
        return;
    }
    const int policy = embrBootSignaturePolicy(pConfig, slot.header);
    if (policy < 0)
    {
        sessionRefuse(pSession, pFrame, EMBR_BOOT_ERR_BAD_SIGNATURE);
        return;
    }
    if ((policy > 0) && (slot.consented != EMBR_BOOT_SLOT_WORD_SET))
    {
        sessionRefuse(pSession, pFrame, EMBR_BOOT_ERR_CONSENT_DENIED);
        return;
    }
    const embrBootStatus_t body = sessionVerifyBody(pSession, slot.header);
    if (body != EMBR_BOOT_OK)
    {
        sessionRefuse(pSession, pFrame, body);
        return;
    }
    /* The magic goes last, and is programmed again if a cut left it weak. */
    if (!embrBootSlotProgramWord(
            pHal, pConfig, EMBR_BOOT_IMAGE_OFF_MAGIC, EMBR_BOOT_IMAGE_MAGIC
        ))
    {
        sessionRefuse(pSession, pFrame, EMBR_BOOT_ERR_FLASH);
        return;
    }

    pSession->state        = EMBR_BOOT_STATE_FINISHED;
    pSession->uploadStatus = (uint8_t)EMBR_BOOT_UPLOAD_FINISHED;
    pSession->appStatus    = (uint8_t)EMBR_BOOT_APP_UNCONFIRMED;
    pSession->pMailbox->requests |=
        EMBR_BOOT_MAILBOX_REQ_FIRST_BOOT_AFTER_UPDATE;
    pSession->pMailbox->crashCount = 0U;
    embrBootMailboxSeal(pSession->pMailbox);
    sessionShow(pSession);

    const uint8_t policyByte = (policy > 0)
                                   ? (uint8_t)EMBR_BOOT_POLICY_CONSENTED
                                   : (uint8_t)EMBR_BOOT_POLICY_SIGNED;
    sessionReply(pSession, pFrame, EMBR_BOOT_OK, &policyByte, 1U);
}

static void
sessionHandleStatus
(
    embrBootSession_t     *pSession,
    const embrBootFrame_t *pFrame
)
{
    uint8_t extra[EMBR_BOOT_STATUS_RESPONSE_SIZE - 1U];
    extra[0] = (uint8_t)pSession->state;
    extra[1] = (uint8_t)EMBR_BOOT_OP_NONE;
    if (pSession->state == EMBR_BOOT_STATE_ERASING)
    {
        extra[1] = (uint8_t)EMBR_BOOT_OP_ERASE;
    }
    else if (pSession->state == EMBR_BOOT_STATE_CONSENT)
    {
        extra[1] = (uint8_t)EMBR_BOOT_OP_CONSENT;
    }
    embrBootImageWriteU32(&extra[2], pSession->progressDone);
    embrBootImageWriteU32(&extra[6], pSession->progressTotal);
    extra[10] = pSession->lastError;
    sessionReply(pSession, pFrame, EMBR_BOOT_OK, extra, sizeof extra);
}

static void
sessionHandleAbort
(
    embrBootSession_t     *pSession,
    const embrBootFrame_t *pFrame
)
{
    if (pSession->state == EMBR_BOOT_STATE_ERASING)
    {
        pSession->bAbortPending = true;
    }
    else if (pSession->state == EMBR_BOOT_STATE_CONSENT)
    {
        /* The computer stopped waiting for the update button: not accepted. */
        sessionFail(pSession, EMBR_BOOT_ERR_CONSENT_DENIED);
    }
    else
    {
        pSession->state = EMBR_BOOT_STATE_IDLE;
        sessionShow(pSession);
    }
    sessionReply(pSession, pFrame, EMBR_BOOT_OK, NULL, 0U);
}

static void
sessionHandleReboot
(
    embrBootSession_t     *pSession,
    const embrBootFrame_t *pFrame
)
{
    if (pSession->state == EMBR_BOOT_STATE_ERASING)
    {
        sessionReply(pSession, pFrame, EMBR_BOOT_ERR_BAD_STATE, NULL, 0U);
        return;
    }
    if (pFrame->payloadLen < EMBR_BOOT_REBOOT_REQUEST_SIZE)
    {
        sessionReply(pSession, pFrame, EMBR_BOOT_ERR_BAD_FRAME, NULL, 0U);
        return;
    }
    if (pFrame->pPayload[0] == EMBR_BOOT_REBOOT_STAY)
    {
        pSession->pMailbox->requests |= EMBR_BOOT_MAILBOX_REQ_ENTER_BOOTLOADER;
    }
    else
    {
        /* The host chose to run the app: give it a fresh crash budget. */
        pSession->pMailbox->requests &= ~EMBR_BOOT_MAILBOX_REQ_ENTER_BOOTLOADER;
        pSession->pMailbox->crashCount = 0U;
    }
    embrBootMailboxSeal(pSession->pMailbox);
    pSession->pendingAction = EMBR_BOOT_SESSION_RESET;
    sessionReply(pSession, pFrame, EMBR_BOOT_OK, NULL, 0U);
}

static void
sessionOnFrame
(
    const embrBootFrame_t *pFrame,
    void                  *pUserData
)
{
    embrBootSession_t *pSession = (embrBootSession_t *)pUserData;
    if (((pFrame->type & EMBR_BOOT_RESPONSE_BIT) != 0U) ||
        (pSession->pendingAction != EMBR_BOOT_SESSION_CONTINUE))
    {
        return;
    }
    switch (pFrame->type)
    {
        case EMBR_BOOT_CMD_GET_INFO: sessionHandleInfo(pSession, pFrame); break;
        case EMBR_BOOT_CMD_BEGIN: sessionHandleBegin(pSession, pFrame); break;
        case EMBR_BOOT_CMD_WRITE: sessionHandleWrite(pSession, pFrame); break;
        case EMBR_BOOT_CMD_FINISH: sessionHandleFinish(pSession, pFrame); break;
        case EMBR_BOOT_CMD_STATUS: sessionHandleStatus(pSession, pFrame); break;
        case EMBR_BOOT_CMD_ABORT: sessionHandleAbort(pSession, pFrame); break;
        case EMBR_BOOT_CMD_REBOOT: sessionHandleReboot(pSession, pFrame); break;
        default:
            sessionReply(pSession, pFrame, EMBR_BOOT_ERR_UNSUPPORTED, NULL, 0U);
            break;
    }
}

/* ==== Public Function Implementations ===================================== */

void
embrBootSessionInit
(
    embrBootSession_t          *pSession,
    const embrBootHal_t        *pHal,
    const embrBootConfig_t     *pConfig,
    embrBootMailbox_t          *pMailbox,
    const embrBootBootResult_t *pBoot
)
{
    (void)memset(pSession, 0, sizeof *pSession);
    pSession->pHal     = pHal;
    pSession->pConfig  = pConfig;
    pSession->pMailbox = pMailbox;
    embrBootDecoderInit(&pSession->decoder);
    pSession->state     = EMBR_BOOT_STATE_IDLE;
    pSession->reason    = pBoot->reason;
    pSession->appStatus = pBoot->appStatus;
    pSession->uploadStatus =
        (pBoot->appStatus == (uint8_t)EMBR_BOOT_APP_UNFINISHED)
            ? (uint8_t)EMBR_BOOT_UPLOAD_OPEN
            : 0U;
    pSession->bAppConfirmedAtBoot =
        ((pBoot->bAppValid && pBoot->bAppConfirmed) != 0);
    pSession->pendingAction = EMBR_BOOT_SESSION_CONTINUE;
    pSession->enteredMs     = pHal->nowMs(pHal->pCtx);
    pSession->view.state    = 0xFFU;
    sessionShow(pSession);
}

void
embrBootSessionFeed
(
    embrBootSession_t *pSession,
    const uint8_t     *pData,
    size_t             len
)
{
    embrBootDecoderFeed(
        &pSession->decoder, pData, len, sessionOnFrame, pSession
    );
}

embrBootSessionAction_t
embrBootSessionPoll
(
    embrBootSession_t *pSession
)
{
    const embrBootHal_t *pHal = pSession->pHal;
    pHal->watchdogKick(pHal->pCtx);

    if (pSession->pendingAction != EMBR_BOOT_SESSION_CONTINUE)
    {
        return pSession->pendingAction;
    }

    const uint32_t now = pHal->nowMs(pHal->pCtx);
    switch (pSession->state)
    {
        case EMBR_BOOT_STATE_ERASING: sessionEraseStep(pSession); break;

        case EMBR_BOOT_STATE_CONSENT:
        {
            const bool bDown = pHal->buttonDown(pHal->pCtx);
            if (bDown && !pSession->bButtonWasDown)
            {
                sessionStartErase(pSession);
            }
            else if ((now - pSession->consentStartMs) >=
                     pSession->pConfig->consentTimeoutMs)
            {
                sessionFail(pSession, EMBR_BOOT_ERR_CONSENT_DENIED);
            }
            pSession->bButtonWasDown = bDown;
            break;
        }

        default: break;
    }

    const bool bIdleEntry =
        ((pSession->reason == EMBR_BOOT_REASON_REQUESTED) ||
         (pSession->reason == EMBR_BOOT_REASON_BUTTON)) != 0;
    if (bIdleEntry && pSession->bAppConfirmedAtBoot && !pSession->bBeginSeen &&
        ((now - pSession->enteredMs) >= pSession->pConfig->idleTimeoutMs))
    {
        pSession->pMailbox->requests &= ~EMBR_BOOT_MAILBOX_REQ_ENTER_BOOTLOADER;
        embrBootMailboxSeal(pSession->pMailbox);
        pSession->pendingAction = EMBR_BOOT_SESSION_RESET;
    }
    return pSession->pendingAction;
}
