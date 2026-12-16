/**
 * @file MixerAdapter.h
 * @ingroup vmxdeck_mixer_model
 * @brief Forwards `vmx::VolumeMixer` device arrivals and removals, and the
 *        peaks of every device and session, to
 *        `vmxdeck::mixer_model::MixerModelState`.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmx/VolumeMixer.h>

/* ==== Standard Library Includes =========================================== */
#include <memory>
#include <string>

namespace vmxdeck::mixer_model
{

class MixerModelState;

/** @brief vmx mixer observer reporting into a weakly held state. */
class MixerAdapter final : public vmx::VolumeMixer::Observer
{
  public:
    explicit MixerAdapter(std::weak_ptr<MixerModelState> pState);

    void onAudioDeviceAdded(
        const std::string              &audioDeviceId,
        std::weak_ptr<vmx::AudioDevice> pAudioDevice
    ) override;
    void onAudioDeviceRemoved(const std::string &audioDeviceId) override;
    void onPeakSample(
        const std::string &audioDeviceId,
        const std::string &audioSessionId,
        float              peak
    ) override;

  private:
    std::weak_ptr<MixerModelState> m_pState;
};

} // namespace vmxdeck::mixer_model
