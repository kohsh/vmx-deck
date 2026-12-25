/**
 * @file df11_client_state.cpp
 * @brief DF-11 fuzzer: `vmxDeckClientStateApplyMessage()`, `TickPeaks()`, and
 *        `MoveSelection()` compared against a simple reference model.
 */

/* ==== Application Includes ================================================ */
#include "WireFuzzSupport.h"

/* ==== Library Includes ==================================================== */
#include <fuzzer/FuzzedDataProvider.h>
#include <vmxdeck/client_core/client_state.h>
#include <vmxdeck/wire_protocol/codec.h>
#include <vmxdeck/wire_protocol/vmx_serial_if.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace
{

struct ModelDevice
{
    uint16_t       handle     = 0U;
    uint8_t        state      = 0U;
    uint8_t        bIsDefault = 0U;
    vmxDeckUq115_t volume     = 0U;
    uint8_t        bIsMuted   = 0U;
    vmxDeckUq115_t peak       = 0U;
    vmxDeckUq115_t peakHold   = 0U;
    uint16_t       holdAgeMs  = 0U;
    std::string    name;
};

struct ModelSession
{
    uint16_t       handle            = 0U;
    uint16_t       deviceHandle      = 0U;
    uint32_t       processId         = 0U;
    uint8_t        state             = 0U;
    uint8_t        controlCapability = 0U;
    uint8_t        bIsSystemSounds   = 0U;
    vmxDeckUq115_t volume            = 0U;
    uint8_t        bIsMuted          = 0U;
    vmxDeckUq115_t peak              = 0U;
    vmxDeckUq115_t peakHold          = 0U;
    uint16_t       holdAgeMs         = 0U;
    std::string    name;
};

struct ModelItem
{
    bool     bIsDevice = true;
    uint8_t  slot      = 0U;
    uint16_t handle    = 0U;
};

std::string
copyWireName
(
    const char *pSrc,
    uint8_t     len
)
{
    std::array<char, VMXDECK_MAX_NAME_LEN + 1U> buf{};
    uint8_t                                     outLen = 0U;
    vmxDeckCopyName(buf.data(), &outLen, pSrc, len);
    return {buf.data(), outLen};
}

class StateModel
{
  public:
    std::vector<ModelDevice>  devs;
    std::vector<ModelSession> sess;
    std::vector<ModelItem>    items;
    bool                      bHasSelection     = false;
    bool                      bSelectedIsDevice = false;
    uint16_t                  selectedHandle    = 0U;
    uint8_t                   selectedIndex     = 0U;
    bool                      bSnapshotActive   = false;
    uint32_t                  activeSnapshotId  = 0U;
    uint32_t                  completedSnaps    = 0U;
    uint32_t                  revision          = 0U;

    void clear()
    {
        ++revision;
        devs.clear();
        sess.clear();
        items.clear();
        bHasSelection     = false;
        bSelectedIsDevice = false;
        selectedHandle    = 0U;
        selectedIndex     = 0U;
        bSnapshotActive   = false;
        activeSnapshotId  = 0U;
    }

    bool applyMessage(
        const vmxDeckMessage_t &msg
    )
    {
        switch (msg.header.msgType)
        {
            case VMXDECK_MSG_SNAPSHOT_BEGIN:
                devs.clear();
                sess.clear();
                items.clear();
                bSnapshotActive  = true;
                activeSnapshotId = msg.body.snapshotBegin.snapshotId;
                ++revision;
                return true;

            case VMXDECK_MSG_SNAPSHOT_END:
                if (bSnapshotActive &&
                    (msg.body.snapshotEnd.snapshotId == activeSnapshotId))
                {
                    bSnapshotActive = false;
                    ++completedSnaps;
                    rebuildItems();
                    ++revision;
                    return true;
                }
                return false;

            case VMXDECK_MSG_DEVICE_ADDED:
                insertOrUpdateDevice(msg.body.deviceAdded);
                if (!bSnapshotActive)
                {
                    rebuildItems();
                }
                ++revision;
                return true;

            case VMXDECK_MSG_DEVICE_REMOVED:
                removeDevice(msg.body.deviceRemoved.deviceHandle);
                rebuildItems();
                ++revision;
                return true;

            case VMXDECK_MSG_DEVICE_UPDATED:
                return applyDeviceUpdated(msg.body.deviceUpdated);

            case VMXDECK_MSG_SESSION_ADDED:
                insertOrUpdateSession(msg.body.sessionAdded);
                if (!bSnapshotActive)
                {
                    rebuildItems();
                }
                ++revision;
                return true;

            case VMXDECK_MSG_SESSION_REMOVED:
                removeSession(msg.body.sessionRemoved.sessionHandle);
                rebuildItems();
                ++revision;
                return true;

            case VMXDECK_MSG_SESSION_UPDATED:
                return applySessionUpdated(msg.body.sessionUpdated);

            case VMXDECK_MSG_PEAK_BATCH:
                return applyPeakBatch(msg.body.peakBatch);

            default: return false;
        }
    }

    bool tickPeaks(
        uint32_t dtMs
    )
    {
        if (dtMs == 0U)
        {
            return false;
        }
        bool bChanged = false;
        for (auto &d : devs)
        {
            bChanged =
                decayHold(d.peak, d.peakHold, d.holdAgeMs, dtMs) || bChanged;
        }
        for (auto &s : sess)
        {
            bChanged =
                decayHold(s.peak, s.peakHold, s.holdAgeMs, dtMs) || bChanged;
        }
        return bChanged;
    }

    bool moveSelection(
        int32_t delta
    )
    {
        if (items.empty() || (delta == 0))
        {
            return false;
        }
        int64_t next = static_cast<int64_t>(selectedIndex) + delta;
        next         = std::clamp<int64_t>(
            next, 0, static_cast<int64_t>(items.size()) - 1
        );
        const auto nextIdx = static_cast<uint8_t>(next);
        if (bHasSelection && (nextIdx == selectedIndex))
        {
            return false;
        }
        bHasSelection     = true;
        selectedIndex     = nextIdx;
        bSelectedIsDevice = items[nextIdx].bIsDevice;
        selectedHandle    = items[nextIdx].handle;
        return true;
    }

  private:
    static bool decayHold(
        vmxDeckUq115_t  peak,
        vmxDeckUq115_t &hold,
        uint16_t       &ageMs,
        uint32_t        dtMs
    )
    {
        if (hold <= peak)
        {
            if (hold < peak)
            {
                hold  = peak;
                ageMs = 0U;
                return true;
            }
            return false;
        }
        const uint32_t age = static_cast<uint32_t>(ageMs) + dtMs;
        if (age < VMXDECK_CLIENT_PEAK_HOLD_MS)
        {
            ageMs = static_cast<uint16_t>(age);
            return false;
        }
        ageMs         = VMXDECK_CLIENT_PEAK_HOLD_MS;
        uint32_t drop = dtMs * 24U;
        if (drop == 0U)
        {
            drop = 1U;
        }
        vmxDeckUq115_t next = (hold > drop)
                                  ? static_cast<vmxDeckUq115_t>(
                                        static_cast<uint32_t>(hold) - drop
                                    )
                                  : 0U;
        next                = std::max(next, peak);
        if (next != hold)
        {
            hold = next;
            return true;
        }
        return false;
    }

    ModelDevice *findDevice(
        uint16_t handle
    )
    {
        if (handle == VMXDECK_INVALID_HANDLE)
        {
            return nullptr;
        }
        for (auto &d : devs)
        {
            if (d.handle == handle)
            {
                return &d;
            }
        }
        return nullptr;
    }

    ModelSession *findSession(
        uint16_t handle
    )
    {
        if (handle == VMXDECK_INVALID_HANDLE)
        {
            return nullptr;
        }
        for (auto &s : sess)
        {
            if (s.handle == handle)
            {
                return &s;
            }
        }
        return nullptr;
    }

    void insertOrUpdateDevice(
        const vmxDeckDeviceAdded_t &m
    )
    {
        ModelDevice *pDev = findDevice(m.deviceHandle);
        if (pDev == nullptr)
        {
            if (devs.size() >= VMXDECK_CLIENT_MAX_DEVICES)
            {
                return;
            }
            devs.emplace_back();
            pDev = &devs.back();
        }
        pDev->handle     = m.deviceHandle;
        pDev->state      = m.state;
        pDev->bIsDefault = m.bIsDefault;
        pDev->volume     = vmxDeckUq115Clamp(m.volume);
        pDev->bIsMuted   = m.bIsMuted;
        pDev->name       = copyWireName(m.name, m.nameLen);
    }

    void removeDevice(
        uint16_t handle
    )
    {
        std::erase_if(
            devs, [handle](const ModelDevice &d) { return d.handle == handle; }
        );
        std::erase_if(
            sess,
            [handle](const ModelSession &s) { return s.deviceHandle == handle; }
        );
    }

    void insertOrUpdateSession(
        const vmxDeckSessionAdded_t &m
    )
    {
        ModelSession *pSess = findSession(m.sessionHandle);
        if (pSess == nullptr)
        {
            if (sess.size() >= VMXDECK_CLIENT_MAX_SESSIONS)
            {
                return;
            }
            sess.emplace_back();
            pSess = &sess.back();
        }
        pSess->handle            = m.sessionHandle;
        pSess->deviceHandle      = m.deviceHandle;
        pSess->processId         = m.processId;
        pSess->state             = m.state;
        pSess->controlCapability = m.controlCapability;
        pSess->bIsSystemSounds   = m.bIsSystemSounds;
        pSess->volume            = vmxDeckUq115Clamp(m.volume);
        pSess->bIsMuted          = m.bIsMuted;
        pSess->name              = copyWireName(m.name, m.nameLen);
    }

    void removeSession(
        uint16_t handle
    )
    {
        std::erase_if(
            sess, [handle](const ModelSession &s) { return s.handle == handle; }
        );
    }

    bool applyDeviceUpdated(
        const vmxDeckDeviceUpdated_t &u
    )
    {
        ModelDevice *pDev = findDevice(u.deviceHandle);
        if (pDev == nullptr)
        {
            return false;
        }
        bool bReorder = false;
        if ((u.fieldMask & VMXDECK_DEV_FIELD_NAME) != 0U)
        {
            pDev->name = copyWireName(u.name, u.nameLen);
        }
        if ((u.fieldMask & VMXDECK_DEV_FIELD_STATE) != 0U)
        {
            pDev->state = u.state;
        }
        if (((u.fieldMask & VMXDECK_DEV_FIELD_DEFAULT) != 0U) &&
            (pDev->bIsDefault != u.bIsDefault))
        {
            pDev->bIsDefault = u.bIsDefault;
            bReorder         = true;
        }
        if ((u.fieldMask & VMXDECK_DEV_FIELD_VOLUME) != 0U)
        {
            pDev->volume = vmxDeckUq115Clamp(u.volume);
        }
        if ((u.fieldMask & VMXDECK_DEV_FIELD_MUTE) != 0U)
        {
            pDev->bIsMuted = u.bIsMuted;
        }
        if (bReorder)
        {
            rebuildItems();
        }
        ++revision;
        return true;
    }

    bool applySessionUpdated(
        const vmxDeckSessionUpdated_t &u
    )
    {
        ModelSession *pSess = findSession(u.sessionHandle);
        if (pSess == nullptr)
        {
            return false;
        }
        if ((u.fieldMask & VMXDECK_SESS_FIELD_NAME) != 0U)
        {
            pSess->name = copyWireName(u.name, u.nameLen);
        }
        if ((u.fieldMask & VMXDECK_SESS_FIELD_STATE) != 0U)
        {
            pSess->state = u.state;
        }
        if ((u.fieldMask & VMXDECK_SESS_FIELD_CONTROL_CAPABILITY) != 0U)
        {
            pSess->controlCapability = u.controlCapability;
        }
        if ((u.fieldMask & VMXDECK_SESS_FIELD_VOLUME) != 0U)
        {
            pSess->volume = vmxDeckUq115Clamp(u.volume);
        }
        if ((u.fieldMask & VMXDECK_SESS_FIELD_MUTE) != 0U)
        {
            pSess->bIsMuted = u.bIsMuted;
        }
        ++revision;
        return true;
    }

    bool applyPeakBatch(
        const vmxDeckPeakBatch_t &b
    )
    {
        bool bChanged = false;
        for (uint8_t i = 0U; i < b.count; ++i)
        {
            const auto          &e       = b.entries[i];
            const vmxDeckUq115_t clamped = vmxDeckUq115Clamp(e.peak);
            if (e.kind == VMXDECK_PEAK_TARGET_DEVICE)
            {
                if (ModelDevice *pDev = findDevice(e.handle))
                {
                    pDev->peak = clamped;
                    if (clamped >= pDev->peakHold)
                    {
                        pDev->peakHold  = clamped;
                        pDev->holdAgeMs = 0U;
                    }
                    bChanged = true;
                }
            }
            else if (e.kind == VMXDECK_PEAK_TARGET_SESSION)
            {
                if (ModelSession *pSess = findSession(e.handle))
                {
                    pSess->peak = clamped;
                    if (clamped >= pSess->peakHold)
                    {
                        pSess->peakHold  = clamped;
                        pSess->holdAgeMs = 0U;
                    }
                    bChanged = true;
                }
            }
        }
        return bChanged;
    }

    void rebuildItems()
    {
        items.clear();
        std::vector<bool> devAdded(devs.size(), false);
        std::vector<bool> sessAdded(sess.size(), false);

        for (int pass = 0; pass < 2; ++pass)
        {
            for (size_t d = 0U; d < devs.size(); ++d)
            {
                const bool bIsDef = (devs[d].bIsDefault != 0U);
                if (devAdded[d] || ((pass == 0) && !bIsDef) ||
                    ((pass == 1) && bIsDef))
                {
                    continue;
                }
                if (items.size() < VMXDECK_CLIENT_MAX_ITEMS)
                {
                    items.push_back(
                        {
                            .bIsDevice = true,
                            .slot      = static_cast<uint8_t>(d),
                            .handle    = devs[d].handle,
                        }
                    );
                }
                devAdded[d] = true;
                for (size_t s = 0U; s < sess.size(); ++s)
                {
                    if (!sessAdded[s] &&
                        (sess[s].deviceHandle == devs[d].handle))
                    {
                        if (items.size() < VMXDECK_CLIENT_MAX_ITEMS)
                        {
                            items.push_back(
                                {
                                    .bIsDevice = false,
                                    .slot      = static_cast<uint8_t>(s),
                                    .handle    = sess[s].handle,
                                }
                            );
                        }
                        sessAdded[s] = true;
                    }
                }
            }
        }
        for (size_t s = 0U; s < sess.size(); ++s)
        {
            if (!sessAdded[s] && (items.size() < VMXDECK_CLIENT_MAX_ITEMS))
            {
                items.push_back(
                    {
                        .bIsDevice = false,
                        .slot      = static_cast<uint8_t>(s),
                        .handle    = sess[s].handle,
                    }
                );
            }
        }
        reconcileSelection();
    }

    void reconcileSelection()
    {
        if (items.empty())
        {
            bHasSelection     = false;
            selectedIndex     = 0U;
            selectedHandle    = VMXDECK_INVALID_HANDLE;
            bSelectedIsDevice = true;
            return;
        }
        if (bHasSelection)
        {
            for (size_t i = 0U; i < items.size(); ++i)
            {
                if ((items[i].bIsDevice == bSelectedIsDevice) &&
                    (items[i].handle == selectedHandle))
                {
                    selectedIndex = static_cast<uint8_t>(i);
                    return;
                }
            }
        }
        uint8_t idx = selectedIndex;
        if (idx >= items.size())
        {
            idx = static_cast<uint8_t>(items.size() - 1U);
        }
        bHasSelection     = true;
        selectedIndex     = idx;
        bSelectedIsDevice = items[idx].bIsDevice;
        selectedHandle    = items[idx].handle;
    }
};

void
assertMatchesModel
(
    const vmxDeckClientState_t &state,
    const StateModel           &model
)
{
    if ((state.deviceCount != model.devs.size()) ||
        (state.sessionCount != model.sess.size()) ||
        (state.itemCount != model.items.size()) ||
        (state.bHasSelection != model.bHasSelection) ||
        (state.bSelectedIsDevice != model.bSelectedIsDevice) ||
        (state.selectedHandle != model.selectedHandle) ||
        (state.selectedIndex != model.selectedIndex) ||
        (state.bSnapshotInProgress != model.bSnapshotActive) ||
        (state.activeSnapshotId != model.activeSnapshotId) ||
        (state.completedSnapshots != model.completedSnaps) ||
        (state.revision != model.revision))
    {
        std::abort();
    }

    for (uint8_t i = 0U; i < state.deviceCount; ++i)
    {
        const auto &a = state.devices[i];
        const auto &b = model.devs[i];
        if ((a.handle != b.handle) || (a.state != b.state) ||
            (a.bIsDefault != b.bIsDefault) || (a.volume != b.volume) ||
            (a.bIsMuted != b.bIsMuted) || (a.peak != b.peak) ||
            (a.peakHold != b.peakHold) || (a.peakHoldAgeMs != b.holdAgeMs) ||
            (std::string(a.name, a.nameLen) != b.name))
        {
            std::abort();
        }
    }

    for (uint8_t i = 0U; i < state.sessionCount; ++i)
    {
        const auto &a = state.sessions[i];
        const auto &b = model.sess[i];
        if ((a.handle != b.handle) || (a.deviceHandle != b.deviceHandle) ||
            (a.processId != b.processId) || (a.state != b.state) ||
            (a.controlCapability != b.controlCapability) ||
            (a.bIsSystemSounds != b.bIsSystemSounds) ||
            (a.volume != b.volume) || (a.bIsMuted != b.bIsMuted) ||
            (a.peak != b.peak) || (a.peakHold != b.peakHold) ||
            (a.peakHoldAgeMs != b.holdAgeMs) ||
            (std::string(a.name, a.nameLen) != b.name))
        {
            std::abort();
        }
    }

    for (uint8_t i = 0U; i < state.itemCount; ++i)
    {
        if ((state.items[i].bIsDevice != model.items[i].bIsDevice) ||
            (state.items[i].slot != model.items[i].slot) ||
            (state.items[i].handle != model.items[i].handle))
        {
            std::abort();
        }
    }

    vmxDeckClientItemRef_t got{};
    const bool             bGot = vmxDeckClientStateGetSelected(&state, &got);
    const bool             bExpected =
        model.bHasSelection && (model.selectedIndex < model.items.size());
    if ((bGot != bExpected) ||
        (bGot && ((got.bIsDevice != model.bSelectedIsDevice) ||
                  (got.handle != model.selectedHandle))))
    {
        std::abort();
    }
}

uint16_t
pickHandle
(
    FuzzedDataProvider &fdp,
    const StateModel   &model,
    bool                bPreferDev,
    bool                bAllowUnknown
)
{
    if (bAllowUnknown && fdp.ConsumeBool())
    {
        return fdp.ConsumeBool()
                   ? 0U
                   : fdp.ConsumeIntegralInRange<uint16_t>(1000U, 65535U);
    }
    if (bPreferDev && !model.devs.empty() && fdp.ConsumeBool())
    {
        const auto idx =
            fdp.ConsumeIntegralInRange<size_t>(0U, model.devs.size() - 1U);
        return model.devs[idx].handle;
    }
    if (!bPreferDev && !model.sess.empty() && fdp.ConsumeBool())
    {
        const auto idx =
            fdp.ConsumeIntegralInRange<size_t>(0U, model.sess.size() - 1U);
        return model.sess[idx].handle;
    }
    return fdp.ConsumeIntegralInRange<uint16_t>(1U, 32U);
}

vmxDeckMessage_t
buildStateMessage
(
    FuzzedDataProvider &fdp,
    const StateModel   &model
)
{
    constexpr std::array<uint8_t, 9U> kStateMsgs = {
        VMXDECK_MSG_SNAPSHOT_BEGIN,  VMXDECK_MSG_SNAPSHOT_END,
        VMXDECK_MSG_DEVICE_ADDED,    VMXDECK_MSG_DEVICE_REMOVED,
        VMXDECK_MSG_DEVICE_UPDATED,  VMXDECK_MSG_SESSION_ADDED,
        VMXDECK_MSG_SESSION_REMOVED, VMXDECK_MSG_SESSION_UPDATED,
        VMXDECK_MSG_PEAK_BATCH,
    };
    vmxDeckMessage_t msg{};
    msg.header.version = VMXDECK_PROTOCOL_VERSION;
    msg.header.msgType = kStateMsgs[fdp.ConsumeIntegralInRange<size_t>(
        0U, kStateMsgs.size() - 1U
    )];
    vmxdeck::fuzz::populateStateAndCommandBody(fdp, msg, true);

    switch (msg.header.msgType)
    {
        case VMXDECK_MSG_SNAPSHOT_END:
            if (model.bSnapshotActive && fdp.ConsumeBool())
            {
                msg.body.snapshotEnd.snapshotId = model.activeSnapshotId;
            }
            break;
        case VMXDECK_MSG_DEVICE_ADDED:
            msg.body.deviceAdded.deviceHandle =
                fdp.ConsumeIntegralInRange<uint16_t>(1U, 12U);
            break;
        case VMXDECK_MSG_DEVICE_REMOVED:
            msg.body.deviceRemoved.deviceHandle =
                pickHandle(fdp, model, true, true);
            break;
        case VMXDECK_MSG_DEVICE_UPDATED:
            msg.body.deviceUpdated.deviceHandle =
                pickHandle(fdp, model, true, true);
            break;
        case VMXDECK_MSG_SESSION_ADDED:
            msg.body.sessionAdded.sessionHandle =
                fdp.ConsumeIntegralInRange<uint16_t>(100U, 132U);
            msg.body.sessionAdded.deviceHandle =
                pickHandle(fdp, model, true, true);
            break;
        case VMXDECK_MSG_SESSION_REMOVED:
            msg.body.sessionRemoved.sessionHandle =
                pickHandle(fdp, model, false, true);
            break;
        case VMXDECK_MSG_SESSION_UPDATED:
            msg.body.sessionUpdated.sessionHandle =
                pickHandle(fdp, model, false, true);
            break;
        case VMXDECK_MSG_PEAK_BATCH:
            for (uint8_t i = 0U; i < msg.body.peakBatch.count; ++i)
            {
                const bool bDev =
                    msg.body.peakBatch.entries[i].kind ==
                    static_cast<uint8_t>(VMXDECK_PEAK_TARGET_DEVICE);
                msg.body.peakBatch.entries[i].handle =
                    pickHandle(fdp, model, bDev, true);
            }
            break;
        default: break;
    }
    return msg;
}

void
verifyUnknownUpdatesAreNoOps
(
    vmxDeckClientState_t &state,
    const StateModel     &model
)
{
    const uint32_t revBefore = state.revision;

    vmxDeckMessage_t devUpd{};
    devUpd.header.version                  = VMXDECK_PROTOCOL_VERSION;
    devUpd.header.msgType                  = VMXDECK_MSG_DEVICE_UPDATED;
    devUpd.body.deviceUpdated.deviceHandle = 0xFFFEU;
    devUpd.body.deviceUpdated.fieldMask    = VMXDECK_DEV_FIELD_VOLUME;
    devUpd.body.deviceUpdated.volume       = 1234U;
    if (vmxDeckClientStateApplyMessage(&state, &devUpd) ||
        (state.revision != revBefore))
    {
        std::abort();
    }

    vmxDeckMessage_t sessUpd{};
    sessUpd.header.version                    = VMXDECK_PROTOCOL_VERSION;
    sessUpd.header.msgType                    = VMXDECK_MSG_SESSION_UPDATED;
    sessUpd.body.sessionUpdated.sessionHandle = 0xFFFEU;
    sessUpd.body.sessionUpdated.fieldMask     = VMXDECK_SESS_FIELD_MUTE;
    sessUpd.body.sessionUpdated.bIsMuted      = 1U;
    if (vmxDeckClientStateApplyMessage(&state, &sessUpd) ||
        (state.revision != revBefore))
    {
        std::abort();
    }

    vmxDeckMessage_t peaks{};
    peaks.header.version            = VMXDECK_PROTOCOL_VERSION;
    peaks.header.msgType            = VMXDECK_MSG_PEAK_BATCH;
    peaks.body.peakBatch.count      = 2U;
    peaks.body.peakBatch.entries[0] = {
        .kind   = VMXDECK_PEAK_TARGET_DEVICE,
        .handle = 0xFFFEU,
        .peak   = 5000U,
    };
    peaks.body.peakBatch.entries[1] = {
        .kind   = VMXDECK_PEAK_TARGET_SESSION,
        .handle = 0xFFFEU,
        .peak   = 5000U,
    };
    if (vmxDeckClientStateApplyMessage(&state, &peaks) ||
        (state.revision != revBefore))
    {
        std::abort();
    }
    assertMatchesModel(state, model);
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput // NOLINT(readability-identifier-naming)
    (
        const uint8_t *pData,
        size_t         size
    )
{
    FuzzedDataProvider fdp(pData, size);

    vmxDeckClientState_t state{};
    vmxDeckClientStateInit(&state);
    StateModel model;

    const auto ops = fdp.ConsumeIntegralInRange<size_t>(1U, 80U);
    for (size_t i = 0U; (i < ops) && (fdp.remaining_bytes() > 0U); ++i)
    {
        const auto op = fdp.ConsumeIntegralInRange<uint8_t>(0U, 5U);
        if (op <= 2U)
        {
            const vmxDeckMessage_t msg = buildStateMessage(fdp, model);
            const bool bActual   = vmxDeckClientStateApplyMessage(&state, &msg);
            const bool bExpected = model.applyMessage(msg);
            if (bActual != bExpected)
            {
                std::abort();
            }
        }
        else if (op == 3U)
        {
            const auto dt = fdp.ConsumeIntegralInRange<uint32_t>(0U, 1500U);
            const bool bActual   = vmxDeckClientStateTickPeaks(&state, dt);
            const bool bExpected = model.tickPeaks(dt);
            if (bActual != bExpected)
            {
                std::abort();
            }
        }
        else if (op == 4U)
        {
            const auto delta   = fdp.ConsumeIntegralInRange<int32_t>(-40, 40);
            const bool bActual = vmxDeckClientStateMoveSelection(&state, delta);
            const bool bExpected = model.moveSelection(delta);
            if (bActual != bExpected)
            {
                std::abort();
            }
        }
        else
        {
            vmxDeckClientStateClear(&state);
            model.clear();
        }
        assertMatchesModel(state, model);
    }

    verifyUnknownUpdatesAreNoOps(state, model);
    return 0;
}
