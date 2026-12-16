/**
 * @file SessionAdapter.cpp
 * @ingroup vmxdeck_mixer_model
 * @brief vmx session observer for `vmxdeck::mixer_model::MixerModelState`.
 */

/* ==== Application Includes ================================================ */
#include "SessionAdapter.h"

#include "MixerModelConversions.h"
#include "MixerModelState.h"

namespace vmxdeck::mixer_model
{

/* ==== Public Function Implementations ===================================== */

SessionAdapter::SessionAdapter
(
    std::weak_ptr<MixerModelState>      pState,
    std::pair<std::string, std::string> key
)
: m_pState(std::move(pState)), m_key(std::move(key))
{
}

void
SessionAdapter::onNameChange
(
    std::string name
)
{
    if (const auto pState = m_pState.lock())
    {
        pState->updateSession(
            m_key, [&name](Session &s) { s.name = std::move(name); }
        );
    }
}

void
SessionAdapter::onIconPathChange
(
    std::string iconPath
)
{
    if (const auto pState = m_pState.lock())
    {
        pState->updateSession(
            m_key, [&iconPath](Session &s) { s.iconPath = std::move(iconPath); }
        );
    }
}

void
SessionAdapter::onStateChange
(
    vmx::AudioSession::State state
)
{
    if (const auto pState = m_pState.lock())
    {
        pState->updateSession(
            m_key, [state](Session &s) { s.state = toLocalSessionState(state); }
        );
    }
}

void
SessionAdapter::onVolumeChange
(
    float volume
)
{
    if (const auto pState = m_pState.lock())
    {
        pState->updateSession(
            m_key, [volume](Session &s) { s.volume = volume; }
        );
    }
}

void
SessionAdapter::onMuteChange
(
    bool bMuted
)
{
    if (const auto pState = m_pState.lock())
    {
        pState->updateSession(
            m_key, [bMuted](Session &s) { s.bIsMuted = bMuted; }
        );
    }
}

void
SessionAdapter::onPeakSample
(
    float peak
)
{
    if (const auto pState = m_pState.lock())
    {
        pState->onSessionPeak(m_key, peak);
    }
}

void
SessionAdapter::onControlCapabilityChange
(
    vmx::AudioSession::ControlCapability capability
)
{
    if (const auto pState = m_pState.lock())
    {
        pState->updateSession(
            m_key, [capability](Session &s)
            { s.controlCapability = toLocalControlCapability(capability); }
        );
    }
}

} // namespace vmxdeck::mixer_model
