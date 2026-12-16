/**
 * @file SessionAdapter.h
 * @ingroup vmxdeck_mixer_model
 * @brief Forwards one `vmx::AudioSession`'s changes to
 *        `vmxdeck::mixer_model::MixerModelState`.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmx/AudioSession.h>

/* ==== Standard Library Includes =========================================== */
#include <memory>
#include <string>
#include <utility>

namespace vmxdeck::mixer_model
{

class MixerModelState;

/** @brief vmx session observer reporting into a weakly held state. */
class SessionAdapter final : public vmx::AudioSession::Observer
{
  public:
    SessionAdapter(
        std::weak_ptr<MixerModelState>      pState,
        std::pair<std::string, std::string> key
    );

    void onNameChange(std::string name) override;
    void onIconPathChange(std::string iconPath) override;
    void onStateChange(vmx::AudioSession::State state) override;
    void onVolumeChange(float volume) override;
    void onMuteChange(bool bMuted) override;
    void onPeakSample(float peak) override;
    void onControlCapabilityChange(
        vmx::AudioSession::ControlCapability capability
    ) override;

  private:
    std::weak_ptr<MixerModelState>      m_pState;
    std::pair<std::string, std::string> m_key; /**< Device id, session id. */
};

} // namespace vmxdeck::mixer_model
