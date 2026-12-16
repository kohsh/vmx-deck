/**
 * @file MixerModelState.h
 * @ingroup vmxdeck_mixer_model
 * @brief Model, event queue and vmx bookkeeping behind
 *        `vmxdeck::mixer_model::MixerModel`.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmx/AudioDevice.h>
#include <vmx/AudioSession.h>
#include <vmx/VolumeMixer.h>
#include <vmxdeck/mixer_model/MixerModelTypes.h>

/* ==== Standard Library Includes =========================================== */
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace vmxdeck::mixer_model
{

class DeviceAdapter;
class MixerAdapter;
class SessionAdapter;

/**
 * @brief Shared state the vmx adapters report into.
 *
 * The adapters hold it weakly, so a vmx callback still in flight after
 * `stop()` or after the owning observer is gone finds nothing to update.
 * vmx is never called while `m_mutex` is held.
 */
class MixerModelState : public std::enable_shared_from_this<MixerModelState>
{
  public:
    /** @brief Key of a session: device id, then session id. */
    using SessionKey = std::pair<std::string, std::string>;

    MixerModelState(std::shared_ptr<vmx::VolumeMixer> pMixer, size_t maxEvents);

    /** @brief Observes the mixer, asking for peaks at @p peakRate. */
    void start(vmx::PeakRate peakRate);
    void stop();

    /** @brief Changes the peak rate asked for (applies while running). */
    void setPeakRate(vmx::PeakRate peakRate);

    void                   setWakeCallback(std::function<void()> callback);
    [[nodiscard]] Snapshot snapshot() const;
    [[nodiscard]] std::vector<Event> takeEvents();
    [[nodiscard]] std::vector<Peak>  takePeaks();

    /** @brief The live vmx device, or null if unknown or gone. */
    [[nodiscard]] std::shared_ptr<vmx::AudioDevice>
    lockDevice(const std::string &deviceId) const;

    /** @brief The live vmx session and its capability, or null. */
    [[nodiscard]] std::
        pair<std::shared_ptr<vmx::AudioSession>, ControlCapability>
        lockSession(const SessionKey &key) const;

    /* ---- Reported by the adapters ---------------------------------------- */

    void onDeviceAdded(
        const std::string                     &deviceId,
        const std::weak_ptr<vmx::AudioDevice> &pWeakDevice
    );
    void onDeviceRemoved(const std::string &deviceId);
    void updateDevice(
        const std::string                   &deviceId,
        const std::function<void(Device &)> &apply
    );
    void onDevicePeak(const std::string &deviceId, float peak);

    void onSessionAdded(
        const SessionKey                       &key,
        const std::weak_ptr<vmx::AudioSession> &pWeakSession
    );
    void onSessionRemoved(const SessionKey &key);
    void updateSession(
        const SessionKey                     &key,
        const std::function<void(Session &)> &apply
    );
    void onSessionPeak(const SessionKey &key, float peak);

  private:
    struct DeviceEntry
    {
        Device                          record;
        std::weak_ptr<vmx::AudioDevice> pWeakDevice;
        std::shared_ptr<DeviceAdapter>  pAdapter;
        bool bAnnounced = false; /**< DeviceAdded has been queued. */
    };

    struct SessionEntry
    {
        Session                          record;
        std::weak_ptr<vmx::AudioSession> pWeakSession;
        std::shared_ptr<SessionAdapter>  pAdapter;
        bool bAnnounced = false; /**< SessionAdded has been queued. */
    };

    /** @brief Queues an event; returns true if the UI should be woken. */
    bool pushEventLocked(Event event);
    /** @brief Returns true (once per batch) if the UI should be woken. */
    bool armWakeLocked();
    void wake();

    std::shared_ptr<vmx::VolumeMixer> m_pMixer;
    size_t                            m_maxEvents;

    mutable std::mutex                 m_mutex;
    bool                               m_bRunning = false;
    std::shared_ptr<MixerAdapter>      m_pMixerAdapter;
    std::map<std::string, DeviceEntry> m_devices;
    std::map<SessionKey, SessionEntry> m_sessions;
    std::deque<Event>                  m_events;
    bool                               m_bResyncPending = false;
    std::map<SessionKey, Peak>         m_peaks; /**< Device peaks use an
                                                        empty session id. */
    bool                               m_bWakeArmed = true;

    std::mutex              m_wakeMutex;
    std::condition_variable m_wakeIdleCv;
    std::function<void()>   m_wakeCallback;
    size_t                  m_wakeInFlight = 0U;
};

} // namespace vmxdeck::mixer_model
