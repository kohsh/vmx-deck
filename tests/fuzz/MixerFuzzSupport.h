/**
 * @file MixerFuzzSupport.h
 * @brief Shared synchronization helper for `vmx::mock::FakeVolumeMixer` fuzzers.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmx/mock/FakeAudioDevice.h>

/* ==== Standard Library Includes =========================================== */
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

namespace vmxdeck::fuzz
{

/** @brief Synchronizes with VMX's shared FIFO NotificationDispatcher. */
class DispatcherFence
{
  public:
    DispatcherFence()
    : m_pDev(std::make_shared<vmx::mock::FakeAudioDevice>("__fence__")),
      m_pObs(std::make_shared<Obs>(this))
    {
        m_pDev->addObserver(m_pObs, false);
    }

    /** @brief Blocks until all previously enqueued VMX notifications complete. */
    void flush()
    {
        const std::string tag = std::to_string(++m_seq);
        m_pDev->emitName(tag);
        std::unique_lock<std::mutex> lock(m_mutex);
        m_cv.wait(lock, [this, &tag] { return m_lastSeen == tag; });
    }

  private:
    class Obs final : public vmx::AudioDevice::Observer
    {
      public:
        explicit Obs(
            DispatcherFence *pOwner
        )
        : m_pOwner(pOwner)
        {
        }

        void onNameChange(
            std::string name
        ) override
        {
            // Signals with the lock held: once it is free, flush() may return
            // and the fence be gone.
            const std::scoped_lock lock(m_pOwner->m_mutex);
            m_pOwner->m_lastSeen = std::move(name);
            m_pOwner->m_cv.notify_all();
        }

        void onIconPathChange(
            std::string /*iconPath*/
        ) override
        {
        }
        void onStateChange(
            vmx::AudioDevice::State /*state*/
        ) override
        {
        }
        void onDefaultChange(
            bool /*bIsDefaultDevice*/
        ) override
        {
        }
        void onVolumeChange(
            float /*volume*/
        ) override
        {
        }
        void onMuteChange(
            bool /*bMuted*/
        ) override
        {
        }
        void onAudioSessionAdded(
            const std::string & /*audioSessionId*/,
            std::weak_ptr<vmx::AudioSession> /*pAudioSession*/
        ) override
        {
        }
        void onAudioSessionRemoved(
            const std::string & /*audioSessionId*/
        ) override
        {
        }

      private:
        DispatcherFence *m_pOwner;
    };

    std::shared_ptr<vmx::mock::FakeAudioDevice> m_pDev;
    std::shared_ptr<Obs>                        m_pObs;
    uint64_t                                    m_seq = 0U;
    std::mutex                                  m_mutex;
    std::condition_variable                     m_cv;
    std::string                                 m_lastSeen;
};

} // namespace vmxdeck::fuzz
