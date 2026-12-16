/**
 * @file MixerModel.cpp
 * @ingroup vmxdeck_mixer_model
 * @brief The desktop apps' model of the mixer: their UI state.
 */

/* ==== Application Includes ================================================ */
#include "MixerModelState.h"
#include <vmxdeck/mixer_model/MixerModel.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace vmxdeck::mixer_model
{

/* ==== Forward Declarations ================================================ */

namespace
{
bool clampVolume(float &volume);
} // namespace

/* ==== Public Function Implementations ===================================== */

MixerModel::MixerModel
(
    std::shared_ptr<vmxdeck::mixer_host::MixerHost> pHost
)
: m_pHost(std::move(pHost))
{
    if (!m_pHost)
    {
        throw std::invalid_argument("MixerModel needs a mixer host");
    }
    m_pState =
        std::make_shared<MixerModelState>(m_pHost->mixer(), kMaxQueuedEvents);
}

MixerModel::~MixerModel()
{
    try
    {
        setWakeCallback(nullptr);
        stop();
    }
    catch (...) // NOLINT(bugprone-empty-catch)
    {
        // Destructor must never propagate exceptions.
    }
}

void
MixerModel::start()
{
    {
        const std::scoped_lock lock(m_controlMutex);
        if (m_bRunning)
        {
            return;
        }
        m_bRunning    = true;
        m_peakRequest = m_pHost->requestPeakPeriod(m_peakPeriod);
    }
    m_pState->start();
}

void
MixerModel::stop()
{
    {
        const std::scoped_lock lock(m_controlMutex);
        if (!m_bRunning)
        {
            return;
        }
        m_bRunning = false;
        m_peakRequest.reset();
    }
    m_pState->stop();
}

bool
MixerModel::isRunning() const
{
    const std::scoped_lock lock(m_controlMutex);
    return m_bRunning;
}

void
MixerModel::setWakeCallback
(
    WakeCallback callback
)
{
    m_pState->setWakeCallback(std::move(callback));
}

Snapshot
MixerModel::snapshot() const
{
    return m_pState->snapshot();
}

std::vector<Event>
MixerModel::takeEvents()
{
    return m_pState->takeEvents();
}

std::vector<Peak>
MixerModel::takePeaks()
{
    return m_pState->takePeaks();
}

void
MixerModel::setPeakPeriod
(
    std::chrono::milliseconds period
)
{
    const std::scoped_lock lock(m_controlMutex);
    m_peakPeriod = std::max(period, std::chrono::milliseconds(0));
    m_peakRequest.update(m_peakPeriod); // no-op while stopped
}

CommandStatus
MixerModel::setDeviceVolume
(
    const std::string &deviceId,
    float              volume
)
{
    if (!clampVolume(volume))
    {
        return CommandStatus::InvalidValue;
    }
    const auto pDevice = m_pState->lockDevice(deviceId);
    if (!pDevice)
    {
        return CommandStatus::UnknownTarget;
    }
    return pDevice->changeVolume(volume) ? CommandStatus::Ok
                                         : CommandStatus::BackendFailed;
}

CommandStatus
MixerModel::setDeviceMute
(
    const std::string &deviceId,
    bool               bMuted
)
{
    const auto pDevice = m_pState->lockDevice(deviceId);
    if (!pDevice)
    {
        return CommandStatus::UnknownTarget;
    }
    return pDevice->changeMute(bMuted) ? CommandStatus::Ok
                                       : CommandStatus::BackendFailed;
}

CommandStatus
MixerModel::setSessionVolume
(
    const std::string &deviceId,
    const std::string &sessionId,
    float              volume
)
{
    if (!clampVolume(volume))
    {
        return CommandStatus::InvalidValue;
    }
    const auto [pSession, capability] =
        m_pState->lockSession({deviceId, sessionId});
    if (!pSession)
    {
        return CommandStatus::UnknownTarget;
    }
    if (capability != ControlCapability::Full)
    {
        return CommandStatus::NotControllable;
    }
    return pSession->changeVolume(volume) ? CommandStatus::Ok
                                          : CommandStatus::BackendFailed;
}

CommandStatus
MixerModel::setSessionMute
(
    const std::string &deviceId,
    const std::string &sessionId,
    bool               bMuted
)
{
    const auto [pSession, capability] =
        m_pState->lockSession({deviceId, sessionId});
    if (!pSession)
    {
        return CommandStatus::UnknownTarget;
    }
    if (capability != ControlCapability::Full)
    {
        return CommandStatus::NotControllable;
    }
    return pSession->changeMute(bMuted) ? CommandStatus::Ok
                                        : CommandStatus::BackendFailed;
}

/* ==== Static Function Implementations ===================================== */

namespace
{

/** @brief Clamps to 0.0 to 1.0; false for NaN. */
bool
clampVolume
(
    float &volume
)
{
    if (std::isnan(volume))
    {
        return false;
    }
    volume = std::clamp(volume, 0.0F, 1.0F);
    return true;
}

} // namespace

} // namespace vmxdeck::mixer_model
