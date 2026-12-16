/**
 * @file DeviceAdapter.h
 * @ingroup vmxdeck_mixer_model
 * @brief Forwards one `vmx::AudioDevice`'s changes to
 *        `vmxdeck::mixer_model::MixerModelState`.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmx/AudioDevice.h>

/* ==== Standard Library Includes =========================================== */
#include <memory>
#include <string>

namespace vmxdeck::mixer_model
{

class MixerModelState;

/** @brief vmx device observer reporting into a weakly held state. */
class DeviceAdapter final : public vmx::AudioDevice::Observer
{
  public:
    DeviceAdapter(std::weak_ptr<MixerModelState> pState, std::string deviceId);

    void onNameChange(std::string name) override;
    void onIconPathChange(std::string iconPath) override;
    void onStateChange(vmx::AudioDevice::State state) override;
    void onDefaultChange(bool bIsDefaultDevice) override;
    void onVolumeChange(float volume) override;
    void onMuteChange(bool bMuted) override;
    void onPeakSample(float peak) override;
    void onAudioSessionAdded(
        const std::string               &audioSessionId,
        std::weak_ptr<vmx::AudioSession> pAudioSession
    ) override;
    void onAudioSessionRemoved(const std::string &audioSessionId) override;

  private:
    std::weak_ptr<MixerModelState> m_pState;
    std::string                    m_deviceId;
};

} // namespace vmxdeck::mixer_model
