/**
 * @file MixerAdapter.cpp
 * @ingroup vmxdeck_mixer_model
 * @brief vmx mixer observer for `vmxdeck::mixer_model::MixerModelState`.
 */

/* ==== Application Includes ================================================ */
#include "MixerAdapter.h"

#include "MixerModelState.h"

/* ==== Standard Library Includes =========================================== */
#include <utility>

namespace vmxdeck::mixer_model
{

/* ==== Public Function Implementations ===================================== */

MixerAdapter::MixerAdapter
(
    std::weak_ptr<MixerModelState> pState
)
: m_pState(std::move(pState))
{
}

void
MixerAdapter::onAudioDeviceAdded
(
    const std::string              &audioDeviceId,
    std::weak_ptr<vmx::AudioDevice> pAudioDevice
)
{
    if (const auto pState = m_pState.lock())
    {
        pState->onDeviceAdded(audioDeviceId, pAudioDevice);
    }
}

void
MixerAdapter::onAudioDeviceRemoved
(
    const std::string &audioDeviceId
)
{
    if (const auto pState = m_pState.lock())
    {
        pState->onDeviceRemoved(audioDeviceId);
    }
}

void
MixerAdapter::onPeakSample
(
    const std::string &audioDeviceId,
    const std::string &audioSessionId,
    float              peak
)
{
    const auto pState = m_pState.lock();
    if (!pState)
    {
        return;
    }
    if (audioSessionId.empty())
    {
        pState->onDevicePeak(audioDeviceId, peak);
    }
    else
    {
        pState->onSessionPeak({audioDeviceId, audioSessionId}, peak);
    }
}

} // namespace vmxdeck::mixer_model
