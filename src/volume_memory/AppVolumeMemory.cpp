/**
 * @file AppVolumeMemory.cpp
 * @ingroup vmxdeck_volume_memory
 * @brief Remembers each app's volume and restores it when the app plays again.
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/local_mixer/LocalMixerObserver.h>
#include <vmxdeck/volume_memory/AppVolumeKey.h>
#include <vmxdeck/volume_memory/AppVolumeMemory.h>
#include <vmxdeck/volume_memory/AppVolumeStore.h>

/* ==== Standard Library Includes =========================================== */
#include <cmath>
#include <condition_variable>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

namespace vmxdeck::volume_memory
{

/* ==== Forward Declarations ================================================ */

namespace
{
using Clock      = std::chrono::steady_clock;
using SessionKey = std::pair<std::string, std::string>; /**< (device, id) */

/** @brief Volumes this close are the same (the deck's steps are 1%). */
constexpr float kSameVolume = 0.002F;

/**
 * @brief How long a session's updates may still show its volume from before
 *        a restore.
 */
constexpr std::chrono::milliseconds kRestoreSettle{2000};

bool sameVolume(float a, float b);
} // namespace

/* ==== Internal Types ====================================================== */

/** @brief One running memory: its observer, its store and its thread. */
struct AppVolumeMemory::Impl
{
    /** @brief What is known about one session. */
    struct Tracked
    {
        bool                 bRestored = false; /**< Restore was considered. */
        std::optional<float> expected; /**< Volume a restore set, until seen. */
        Clock::time_point    expectedUntil;
        float lastVolume = 0.0F; /**< Only a change from this is remembered. */
    };

    vmxdeck::local_mixer::LocalMixerObserver observer;
    AppVolumeStore                           store;
    std::filesystem::path                    file;
    std::chrono::milliseconds                saveDelay;

    mutable std::mutex      mutex; /**< Guards the members below. */
    std::condition_variable cv;
    bool                    bWoken    = false;
    bool                    bStopping = false;
    std::string             lastError;

    // Used by the worker thread only.
    std::map<SessionKey, Tracked>    tracked;
    std::optional<Clock::time_point> saveAt;
    bool                             bDirty = false; /**< Unsaved changes. */

    std::thread worker;

    Impl(
        const std::shared_ptr<vmxdeck::mixer_host::MixerHost> &pHost,
        const std::filesystem::path                           &path,
        std::chrono::milliseconds                              delay
    )
    : observer(pHost), store(path), file(path), saveDelay(delay),
      lastError(store.loadError())
    {
        observer.setWakeCallback([this] { wake(); });
        observer.start();
        worker = std::thread([this] { run(); });
    }

    ~Impl()
    {
        try
        {
            {
                const std::scoped_lock lock(mutex);
                bStopping = true;
            }
            cv.notify_all();
            if (worker.joinable())
            {
                worker.join();
            }
            drain(); // Changes already delivered.
            observer.setWakeCallback(nullptr);
            observer.stop();
            save();
        }
        catch (...) // NOLINT(bugprone-empty-catch): nothing to report to.
        {
        }
    }

    Impl(const Impl &)            = delete;
    Impl &operator=(const Impl &) = delete;
    Impl(Impl &&)                 = delete;
    Impl &operator=(Impl &&)      = delete;

    /** @brief Called by the observer when it has news. */
    void wake()
    {
        {
            const std::scoped_lock lock(mutex);
            bWoken = true;
        }
        cv.notify_all();
    }

    /** @brief The worker: drains events and saves when due, until stopped. */
    void run()
    {
        drain(); // Sessions announced before the wake callback was set.
        while (true)
        {
            {
                std::unique_lock<std::mutex> lock(mutex);
                const auto                   bReady = [this]
                {
                    return bWoken || bStopping;
                };
                if (saveAt)
                {
                    cv.wait_until(lock, *saveAt, bReady);
                }
                else
                {
                    cv.wait(lock, bReady);
                }
                if (bStopping)
                {
                    return;
                }
                bWoken = false;
            }
            drain();
            if (saveAt && Clock::now() >= *saveAt)
            {
                save();
            }
        }
    }

    /** @brief Handles every event the observer has queued. */
    void drain()
    {
        (void)
            observer.takePeaks(); // Not wanted; drained so they don't pile up.
        for (const auto &event : observer.takeEvents())
        {
            using Kind = vmxdeck::local_mixer::LocalMixerEventKind;
            switch (event.kind)
            {
                case Kind::SessionAdded:
                case Kind::SessionUpdated: onSession(event.session); break;
                case Kind::SessionRemoved:
                    tracked.erase({event.session.deviceId, event.session.id});
                    break;
                case Kind::Resync: resync(); break;
                case Kind::DeviceAdded:
                case Kind::DeviceUpdated:
                case Kind::DeviceRemoved: break;
            }
        }
    }

    /** @brief After dropped events: forget gone sessions, then see them all. */
    void resync()
    {
        const auto           snap = observer.snapshot();
        std::set<SessionKey> present;
        for (const auto &session : snap.sessions)
        {
            present.emplace(session.deviceId, session.id);
        }
        std::erase_if(
            tracked, [&present](const auto &entry)
            { return present.count(entry.first) == 0U; }
        );
        for (const auto &session : snap.sessions)
        {
            onSession(session);
        }
    }

    /** @brief Restores or remembers one session's volume. */
    void onSession(
        const vmxdeck::local_mixer::LocalSession &session
    )
    {
        using vmxdeck::local_mixer::LocalControlCapability;
        const std::string key = appVolumeKey(session);
        if (key.empty() ||
            session.controlCapability != LocalControlCapability::Full)
        {
            return;
        }
        Tracked &entry = tracked[{session.deviceId, session.id}];
        if (!entry.bRestored)
        {
            entry.bRestored  = true;
            entry.lastVolume = session.volume;
            restore(session, key, entry);
            return;
        }
        if (entry.expected)
        {
            if (sameVolume(session.volume, *entry.expected))
            {
                entry.lastVolume = *entry.expected;
                entry.expected.reset();
                return;
            }
            if (Clock::now() < entry.expectedUntil)
            {
                return; // An update from before the restore took effect.
            }
            entry.expected.reset();
        }
        if (sameVolume(session.volume, entry.lastVolume))
        {
            return; // Some other property changed.
        }
        entry.lastVolume = session.volume;
        if (store.remember(key, session.volume))
        {
            bDirty = true;
            if (!saveAt)
            {
                saveAt = Clock::now() + saveDelay;
            }
        }
    }

    /** @brief Sets a newly seen session to its app's remembered volume. */
    void restore(
        const vmxdeck::local_mixer::LocalSession &session,
        const std::string                        &key,
        Tracked                                  &entry
    )
    {
        const auto remembered = store.find(key);
        if (!remembered || sameVolume(*remembered, session.volume))
        {
            return;
        }
        const auto status = observer.setSessionVolume(
            session.deviceId, session.id, *remembered
        );
        if (status == vmxdeck::local_mixer::LocalCommandStatus::Ok)
        {
            entry.expected      = remembered;
            entry.expectedUntil = Clock::now() + kRestoreSettle;
        }
    }

    /**
     * @brief Writes the file if anything changed, keeping any error for
     *        `lastError()`.
     */
    void save()
    {
        saveAt.reset();
        if (!bDirty)
        {
            return;
        }
        bDirty = false;
        std::string error;
        if (!store.save(error))
        {
            const std::scoped_lock lock(mutex);
            lastError = std::move(error);
        }
    }
};

/* ==== Public Function Implementations ===================================== */

AppVolumeMemory::AppVolumeMemory
(
    std::shared_ptr<vmxdeck::mixer_host::MixerHost> pHost
)
: m_pHost(std::move(pHost))
{
    if (!m_pHost)
    {
        throw std::invalid_argument("AppVolumeMemory needs a mixer host");
    }
}

AppVolumeMemory::~AppVolumeMemory()
{
    stop();
}

void
AppVolumeMemory::start
(
    const std::filesystem::path &file,
    std::chrono::milliseconds    saveDelay
)
{
    stop();
    m_pImpl = std::make_unique<Impl>(m_pHost, file, saveDelay);
}

void
AppVolumeMemory::stop()
{
    m_pImpl.reset();
}

bool
AppVolumeMemory::isRunning() const
{
    return m_pImpl != nullptr;
}

std::filesystem::path
AppVolumeMemory::file() const
{
    return m_pImpl ? m_pImpl->file : std::filesystem::path{};
}

std::string
AppVolumeMemory::lastError() const
{
    if (!m_pImpl)
    {
        return {};
    }
    const std::scoped_lock lock(m_pImpl->mutex);
    return m_pImpl->lastError;
}

/* ==== Private Function Implementations ==================================== */

namespace
{

/** @brief True if @p a and @p b are the same volume. */
bool
sameVolume
(
    float a,
    float b
)
{
    return std::fabs(a - b) <= kSameVolume;
}

} // namespace

} // namespace vmxdeck::volume_memory
