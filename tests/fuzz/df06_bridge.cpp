/**
 * @file df06_bridge.cpp
 * @brief DF-06 fuzzer: `VmxBridge` mixer events vs `buildSnapshot()`,
 *        `executeCommand()`, and `drainPeakBatches()`.
 */

/* ==== Application Includes ================================================ */
#include "MixerFuzzSupport.h"
#include "WireFuzzSupport.h"

/* ==== Library Includes ==================================================== */
#include <fuzzer/FuzzedDataProvider.h>
#include <vmx/mock/FakeVolumeMixer.h>
#include <vmxdeck/server/VmxBridge.h>
#include <vmxdeck/wire_protocol/codec.h>
#include <vmxdeck/wire_protocol/vmx_serial_if.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace
{

using namespace std::chrono_literals;
using vmx::mock::FakeAudioDevice;
using vmx::mock::FakeAudioSession;
using vmx::mock::FakeVolumeMixer;
using vmxdeck::fuzz::DispatcherFence;
using vmxdeck::server::VmxBridge;

struct ModelDevice
{
    uint16_t       handle     = VMXDECK_INVALID_HANDLE;
    uint8_t        state      = 0U;
    uint8_t        bIsDefault = 0U;
    vmxDeckUq115_t volume     = 0U;
    uint8_t        bIsMuted   = 0U;
    std::string    name;

    bool operator==(const ModelDevice &) const = default;
};

struct ModelSession
{
    uint16_t       handle            = VMXDECK_INVALID_HANDLE;
    uint16_t       deviceHandle      = VMXDECK_INVALID_HANDLE;
    uint32_t       processId         = 0U;
    uint8_t        state             = 0U;
    uint8_t        controlCapability = 0U;
    uint8_t        bIsSystemSounds   = 0U;
    vmxDeckUq115_t volume            = 0U;
    uint8_t        bIsMuted          = 0U;
    std::string    name;

    bool operator==(const ModelSession &) const = default;
};

struct BridgeModel
{
    std::map<uint16_t, ModelDevice>  devices;
    std::map<uint16_t, ModelSession> sessions;

    void checkUniqueHandles() const
    {
        std::set<uint16_t> seen;
        for (const auto &[h, d] : devices)
        {
            if ((h == VMXDECK_INVALID_HANDLE) || !seen.insert(h).second)
            {
                std::abort();
            }
        }
        for (const auto &[h, s] : sessions)
        {
            if ((h == VMXDECK_INVALID_HANDLE) || !seen.insert(h).second ||
                !devices.contains(s.deviceHandle))
            {
                std::abort();
            }
        }
    }

    bool operator==(const BridgeModel &) const = default;
};

BridgeModel
modelFromSnapshot
(
    const std::vector<vmxDeckMessage_t> &snap,
    uint32_t                             expectedId
)
{
    if ((snap.size() < 2U) ||
        (snap.front().header.msgType != VMXDECK_MSG_SNAPSHOT_BEGIN) ||
        (snap.front().body.snapshotBegin.snapshotId != expectedId) ||
        (snap.back().header.msgType != VMXDECK_MSG_SNAPSHOT_END) ||
        (snap.back().body.snapshotEnd.snapshotId != expectedId))
    {
        std::abort();
    }

    BridgeModel model;
    for (size_t i = 1U; i + 1U < snap.size(); ++i)
    {
        const auto &m = snap[i];
        if (m.header.msgType == VMXDECK_MSG_DEVICE_ADDED)
        {
            const auto &d = m.body.deviceAdded;
            vmxdeck::fuzz::checkNameInvariants(d.name, d.nameLen);
            if ((d.deviceHandle == VMXDECK_INVALID_HANDLE) ||
                (d.volume > VMXDECK_UQ1_15_ONE) ||
                model.devices.contains(d.deviceHandle) ||
                model.sessions.contains(d.deviceHandle))
            {
                std::abort();
            }
            model.devices.emplace(
                d.deviceHandle, ModelDevice{
                                    .handle     = d.deviceHandle,
                                    .state      = d.state,
                                    .bIsDefault = d.bIsDefault,
                                    .volume     = d.volume,
                                    .bIsMuted   = d.bIsMuted,
                                    .name = std::string(d.name, d.nameLen),
                                }
            );
        }
        else if (m.header.msgType == VMXDECK_MSG_SESSION_ADDED)
        {
            const auto &s = m.body.sessionAdded;
            vmxdeck::fuzz::checkNameInvariants(s.name, s.nameLen);
            if ((s.sessionHandle == VMXDECK_INVALID_HANDLE) ||
                (s.volume > VMXDECK_UQ1_15_ONE) ||
                model.devices.contains(s.sessionHandle) ||
                model.sessions.contains(s.sessionHandle))
            {
                std::abort();
            }
            model.sessions.emplace(
                s.sessionHandle, ModelSession{
                                     .handle            = s.sessionHandle,
                                     .deviceHandle      = s.deviceHandle,
                                     .processId         = s.processId,
                                     .state             = s.state,
                                     .controlCapability = s.controlCapability,
                                     .bIsSystemSounds   = s.bIsSystemSounds,
                                     .volume            = s.volume,
                                     .bIsMuted          = s.bIsMuted,
                                     .name = std::string(s.name, s.nameLen),
                                 }
            );
        }
        else
        {
            std::abort();
        }
    }

    if ((model.devices.size() != snap.front().body.snapshotBegin.deviceCount) ||
        (model.sessions.size() != snap.front().body.snapshotBegin.sessionCount))
    {
        std::abort();
    }
    model.checkUniqueHandles();
    return model;
}

void
applyDeviceUpdated
(
    BridgeModel            &model,
    const vmxDeckMessage_t &m
)
{
    const auto &u  = m.body.deviceUpdated;
    const auto  it = model.devices.find(u.deviceHandle);
    if ((it == model.devices.end()) || (u.fieldMask == 0U))
    {
        std::abort();
    }
    if ((u.fieldMask & VMXDECK_DEV_FIELD_NAME) != 0U)
    {
        vmxdeck::fuzz::checkNameInvariants(u.name, u.nameLen);
        it->second.name.assign(u.name, u.nameLen);
    }
    if ((u.fieldMask & VMXDECK_DEV_FIELD_STATE) != 0U)
    {
        it->second.state = u.state;
    }
    if ((u.fieldMask & VMXDECK_DEV_FIELD_DEFAULT) != 0U)
    {
        it->second.bIsDefault = u.bIsDefault;
    }
    if ((u.fieldMask & VMXDECK_DEV_FIELD_VOLUME) != 0U)
    {
        if (u.volume > VMXDECK_UQ1_15_ONE)
        {
            std::abort();
        }
        it->second.volume = u.volume;
    }
    if ((u.fieldMask & VMXDECK_DEV_FIELD_MUTE) != 0U)
    {
        it->second.bIsMuted = u.bIsMuted;
    }
}

void
applySessionUpdated
(
    BridgeModel            &model,
    const vmxDeckMessage_t &m
)
{
    const auto &u  = m.body.sessionUpdated;
    const auto  it = model.sessions.find(u.sessionHandle);
    if ((it == model.sessions.end()) || (u.fieldMask == 0U))
    {
        std::abort();
    }
    if ((u.fieldMask & VMXDECK_SESS_FIELD_NAME) != 0U)
    {
        vmxdeck::fuzz::checkNameInvariants(u.name, u.nameLen);
        it->second.name.assign(u.name, u.nameLen);
    }
    if ((u.fieldMask & VMXDECK_SESS_FIELD_STATE) != 0U)
    {
        it->second.state = u.state;
    }
    if ((u.fieldMask & VMXDECK_SESS_FIELD_CONTROL_CAPABILITY) != 0U)
    {
        it->second.controlCapability = u.controlCapability;
    }
    if ((u.fieldMask & VMXDECK_SESS_FIELD_VOLUME) != 0U)
    {
        if (u.volume > VMXDECK_UQ1_15_ONE)
        {
            std::abort();
        }
        it->second.volume = u.volume;
    }
    if ((u.fieldMask & VMXDECK_SESS_FIELD_MUTE) != 0U)
    {
        it->second.bIsMuted = u.bIsMuted;
    }
}

void
applyEvent
(
    BridgeModel            &model,
    const vmxDeckMessage_t &m
)
{
    switch (m.header.msgType)
    {
        case VMXDECK_MSG_DEVICE_ADDED:
        {
            const auto &d = m.body.deviceAdded;
            vmxdeck::fuzz::checkNameInvariants(d.name, d.nameLen);
            if ((d.deviceHandle == VMXDECK_INVALID_HANDLE) ||
                (d.volume > VMXDECK_UQ1_15_ONE) ||
                model.devices.contains(d.deviceHandle) ||
                model.sessions.contains(d.deviceHandle))
            {
                std::abort();
            }
            model.devices.emplace(
                d.deviceHandle, ModelDevice{
                                    .handle     = d.deviceHandle,
                                    .state      = d.state,
                                    .bIsDefault = d.bIsDefault,
                                    .volume     = d.volume,
                                    .bIsMuted   = d.bIsMuted,
                                    .name = std::string(d.name, d.nameLen),
                                }
            );
            break;
        }
        case VMXDECK_MSG_DEVICE_REMOVED:
        {
            const uint16_t h = m.body.deviceRemoved.deviceHandle;
            if (!model.devices.contains(h))
            {
                std::abort();
            }
            for (const auto &[sh, s] : model.sessions)
            {
                if (s.deviceHandle == h)
                {
                    std::abort();
                }
            }
            model.devices.erase(h);
            break;
        }
        case VMXDECK_MSG_DEVICE_UPDATED: applyDeviceUpdated(model, m); break;
        case VMXDECK_MSG_SESSION_ADDED:
        {
            const auto &s = m.body.sessionAdded;
            vmxdeck::fuzz::checkNameInvariants(s.name, s.nameLen);
            if ((s.sessionHandle == VMXDECK_INVALID_HANDLE) ||
                (s.volume > VMXDECK_UQ1_15_ONE) ||
                !model.devices.contains(s.deviceHandle) ||
                model.devices.contains(s.sessionHandle) ||
                model.sessions.contains(s.sessionHandle))
            {
                std::abort();
            }
            model.sessions.emplace(
                s.sessionHandle, ModelSession{
                                     .handle            = s.sessionHandle,
                                     .deviceHandle      = s.deviceHandle,
                                     .processId         = s.processId,
                                     .state             = s.state,
                                     .controlCapability = s.controlCapability,
                                     .bIsSystemSounds   = s.bIsSystemSounds,
                                     .volume            = s.volume,
                                     .bIsMuted          = s.bIsMuted,
                                     .name = std::string(s.name, s.nameLen),
                                 }
            );
            break;
        }
        case VMXDECK_MSG_SESSION_REMOVED:
            if (!model.sessions.contains(m.body.sessionRemoved.sessionHandle))
            {
                std::abort();
            }
            model.sessions.erase(m.body.sessionRemoved.sessionHandle);
            break;
        case VMXDECK_MSG_SESSION_UPDATED: applySessionUpdated(model, m); break;
        default: std::abort();
    }
    model.checkUniqueHandles();
}

float
fuzzedFloat
(
    FuzzedDataProvider &fdp
)
{
    switch (fdp.ConsumeIntegralInRange<uint8_t>(0U, 5U))
    {
        case 0U: return std::numeric_limits<float>::quiet_NaN();
        case 1U: return -std::numeric_limits<float>::infinity();
        case 2U: return std::numeric_limits<float>::infinity();
        case 3U: return -0.5F;
        case 4U: return 1.75F;
        default:
            return static_cast<float>(
                       fdp.ConsumeIntegralInRange<uint16_t>(0U, 100U)
                   ) /
                   100.0F;
    }
}

std::string
fuzzedName
(
    FuzzedDataProvider &fdp
)
{
    auto s = fdp.ConsumeRandomLengthString(80U);
    // Keep out of raw NUL bytes so FakeAudioDevice string matches C strings.
    std::ranges::replace(s, '\0', '_');
    return s;
}

struct BridgeEnv
{
    std::shared_ptr<FakeVolumeMixer>                         pMixer;
    VmxBridge                                                bridge;
    BridgeModel                                              model;
    std::map<std::string, std::shared_ptr<FakeAudioDevice>>  devs;
    std::map<std::string, std::shared_ptr<FakeAudioSession>> sess;
    std::map<std::string, std::string>                       sessOwner;
    uint32_t                                                 nextId   = 0U;
    bool                                                     bCrowded = false;
};

void
removeDeviceAndChildren
(
    BridgeEnv &env,
    size_t     idx
)
{
    const auto it =
        std::next(env.devs.begin(), static_cast<std::ptrdiff_t>(idx));
    const std::string devId = it->first;
    for (auto sit = env.sessOwner.begin(); sit != env.sessOwner.end();)
    {
        if (sit->second == devId)
        {
            env.sess.erase(sit->first);
            sit = env.sessOwner.erase(sit);
        }
        else
        {
            ++sit;
        }
    }
    env.pMixer->removeFakeDevice(devId);
    env.devs.erase(it);
}

void
drainAndCheckPeaks
(
    VmxBridge &bridge
)
{
    const auto batches = bridge.drainPeakBatches();
    for (const auto &b : batches)
    {
        if ((b.body.peakBatch.count == 0U) ||
            (static_cast<size_t>(b.body.peakBatch.count) >
             VMXDECK_MAX_PEAK_BATCH_ENTRIES))
        {
            std::abort();
        }
        for (uint8_t i = 0U; i < b.body.peakBatch.count; ++i)
        {
            const auto &e = b.body.peakBatch.entries[i];
            if ((e.handle == VMXDECK_INVALID_HANDLE) ||
                (e.peak > VMXDECK_UQ1_15_ONE))
            {
                std::abort();
            }
        }
    }
}

/** @brief When every device and session makes a sound, one drain must report
 *         each of them once, at its level. Needs a model that is up to date. */
void
checkEveryPeakArrives
(
    BridgeEnv       &env,
    DispatcherFence &fence
)
{
    constexpr float kPeak = 0.5F;
    // VMX doesn't repeat a level it has delivered, until peaks start again.
    env.bridge.setActivePeakSamplingPeriod(0ms);
    env.bridge.setActivePeakSamplingPeriod(25ms);
    fence.flush();
    (void)env.bridge.drainPeakBatches();
    for (const auto &[id, pDev] : env.devs)
    {
        pDev->emitPeak(kPeak);
    }
    for (const auto &[id, pSess] : env.sess)
    {
        pSess->emitPeak(kPeak);
    }
    fence.flush();

    std::set<std::pair<uint8_t, uint16_t>> missing;
    for (const auto &[handle, dev] : env.model.devices)
    {
        missing.emplace(
            static_cast<uint8_t>(VMXDECK_PEAK_TARGET_DEVICE), handle
        );
    }
    for (const auto &[handle, sess] : env.model.sessions)
    {
        missing.emplace(
            static_cast<uint8_t>(VMXDECK_PEAK_TARGET_SESSION), handle
        );
    }
    for (const auto &b : env.bridge.drainPeakBatches())
    {
        for (uint8_t i = 0U; i < b.body.peakBatch.count; ++i)
        {
            const auto &e = b.body.peakBatch.entries[i];
            if ((missing.erase({e.kind, e.handle}) != 1U) ||
                (e.peak != vmxDeckUq115FromFloat(kPeak)))
            {
                std::abort();
            }
        }
    }
    if (!missing.empty())
    {
        std::abort();
    }
}

void
stepBridgeOp
(
    FuzzedDataProvider &fdp,
    BridgeEnv          &env
)
{
    const auto op = fdp.ConsumeIntegralInRange<uint8_t>(0U, 8U);
    if ((op == 0U) && (env.devs.size() < 6U))
    {
        const std::string id   = "d" + std::to_string(++env.nextId);
        const auto        pDev = std::make_shared<FakeAudioDevice>(
            fuzzedName(fdp), fdp.ConsumeBool(), fuzzedFloat(fdp),
            fdp.ConsumeBool()
        );
        env.devs[id] = pDev;
        env.pMixer->addFakeDevice(id, pDev);
    }
    else if ((op == 1U) && !env.devs.empty())
    {
        removeDeviceAndChildren(
            env, fdp.ConsumeIntegralInRange<size_t>(0U, env.devs.size() - 1U)
        );
    }
    else if ((op == 2U) && !env.devs.empty() && (env.sess.size() < 8U))
    {
        const auto idx =
            fdp.ConsumeIntegralInRange<size_t>(0U, env.devs.size() - 1U);
        const auto it =
            std::next(env.devs.begin(), static_cast<std::ptrdiff_t>(idx));
        const std::string sid = "s" + std::to_string(++env.nextId);
        const auto        cap =
            fdp.ConsumeBool()
                ? vmx::AudioSession::ControlCapability::Full
                : vmx::AudioSession::ControlCapability::Unsupported;
        const auto pSess = std::make_shared<FakeAudioSession>(
            fuzzedName(fdp), env.nextId, fuzzedFloat(fdp), fdp.ConsumeBool(),
            cap
        );
        env.sess[sid]      = pSess;
        env.sessOwner[sid] = it->first;
        it->second->addFakeSession(sid, pSess);
    }
    else if ((op == 3U) && !env.sess.empty())
    {
        const auto idx =
            fdp.ConsumeIntegralInRange<size_t>(0U, env.sess.size() - 1U);
        const auto it =
            std::next(env.sess.begin(), static_cast<std::ptrdiff_t>(idx));
        const std::string sid = it->first;
        env.devs.at(env.sessOwner.at(sid))->removeFakeSession(sid);
        env.sessOwner.erase(sid);
        env.sess.erase(it);
    }
    else if ((op == 4U) && !env.devs.empty())
    {
        const auto idx =
            fdp.ConsumeIntegralInRange<size_t>(0U, env.devs.size() - 1U);
        const auto it =
            std::next(env.devs.begin(), static_cast<std::ptrdiff_t>(idx));
        it->second->emitName(fuzzedName(fdp));
        it->second->emitVolume(fuzzedFloat(fdp));
        it->second->emitMute(fdp.ConsumeBool());
        it->second->emitDefault(fdp.ConsumeBool());
        it->second->emitPeak(fuzzedFloat(fdp));
    }
    else if ((op == 5U) && !env.sess.empty())
    {
        const auto idx =
            fdp.ConsumeIntegralInRange<size_t>(0U, env.sess.size() - 1U);
        const auto it =
            std::next(env.sess.begin(), static_cast<std::ptrdiff_t>(idx));
        it->second->emitName(fuzzedName(fdp));
        it->second->emitVolume(fuzzedFloat(fdp));
        it->second->emitMute(fdp.ConsumeBool());
        it->second->emitPeak(fuzzedFloat(fdp));
    }
    else if (op == 6U)
    {
        vmxDeckMessage_t              cmd{};
        const std::array<uint8_t, 5U> cmds = {
            VMXDECK_MSG_SET_DEVICE_VOLUME,  VMXDECK_MSG_SET_DEVICE_MUTE,
            VMXDECK_MSG_SET_SESSION_VOLUME, VMXDECK_MSG_SET_SESSION_MUTE,
            VMXDECK_MSG_SET_PEAK_PERIOD,
        };
        cmd.header.msgType = cmds[fdp.ConsumeIntegralInRange<size_t>(0U, 4U)];
        auto h             = fdp.ConsumeIntegral<uint16_t>();
        if (!env.model.devices.empty() && fdp.ConsumeBool())
        {
            h = env.model.devices.begin()->first;
        }
        else if (!env.model.sessions.empty() && fdp.ConsumeBool())
        {
            h = env.model.sessions.begin()->first;
        }
        cmd.body.setVolume.handle = h;
        cmd.body.setVolume.volume =
            fdp.ConsumeIntegralInRange<uint16_t>(0U, VMXDECK_UQ1_15_ONE);
        (void)env.bridge.executeCommand(cmd);
    }
    else if ((op == 7U) && !env.devs.empty() && !env.bCrowded)
    {
        // Enough sessions to fill more than one batch of peaks.
        env.bCrowded = true;
        for (size_t i = 0U; i <= VMXDECK_MAX_PEAK_BATCH_ENTRIES; ++i)
        {
            const std::string sid   = "s" + std::to_string(++env.nextId);
            const auto        pSess = std::make_shared<FakeAudioSession>(
                sid, env.nextId, 0.5F, false,
                vmx::AudioSession::ControlCapability::Full
            );
            env.sess[sid]      = pSess;
            env.sessOwner[sid] = env.devs.begin()->first;
            env.devs.begin()->second->addFakeSession(sid, pSess);
        }
    }
    else
    {
        drainAndCheckPeaks(env.bridge);
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput // NOLINT(readability-identifier-naming)
    (
        const uint8_t *pData,
        size_t         size
    )
{
    FuzzedDataProvider fdp(pData, size);
    DispatcherFence    fence;

    const auto pMixer = std::make_shared<FakeVolumeMixer>();
    BridgeEnv  env{
        .pMixer = pMixer,
        .bridge = VmxBridge(pMixer),
        .model  = {},
    };

    std::mutex                    evMutex;
    std::vector<vmxDeckMessage_t> events;
    env.bridge.setEventCallback(
        [&evMutex, &events](const vmxDeckMessage_t &msg)
        {
            const std::scoped_lock lock(evMutex);
            events.push_back(msg);
        }
    );
    env.bridge.start();
    env.bridge.setActivePeakSamplingPeriod(25ms);

    uint32_t snapId = 1U;
    env.model = modelFromSnapshot(env.bridge.buildSnapshot(snapId), snapId);

    const auto rounds = fdp.ConsumeIntegralInRange<size_t>(1U, 12U);
    for (size_t r = 0U; (r < rounds) && (fdp.remaining_bytes() > 0U); ++r)
    {
        const auto batchOps = fdp.ConsumeIntegralInRange<size_t>(1U, 5U);
        for (size_t j = 0U; (j < batchOps) && (fdp.remaining_bytes() > 0U); ++j)
        {
            stepBridgeOp(fdp, env);
        }

        fence.flush();
        std::vector<vmxDeckMessage_t> drained;
        {
            const std::scoped_lock lock(evMutex);
            drained.swap(events);
        }
        for (const auto &ev : drained)
        {
            applyEvent(env.model, ev);
        }
        ++snapId;
        const BridgeModel nextModel =
            modelFromSnapshot(env.bridge.buildSnapshot(snapId), snapId);
        if (!(env.model == nextModel))
        {
            std::abort();
        }
        checkEveryPeakArrives(env, fence);
    }

    env.bridge.setEventCallback(nullptr);
    env.bridge.stop();
    return 0;
}
