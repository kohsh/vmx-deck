/**
 * @file MixerModelTypes.h
 * @ingroup vmxdeck_mixer_model
 * @brief Plain value types of the local (UI-grade) mixer model.
 *
 * Deliberately simple for the native app bindings (Swift C++ interop,
 * C++/CLI or C++/WinRT): aggregates of `std::string`, numbers, `bool` and
 * enums, no inheritance or templates.
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <cstdint>
#include <string>
#include <vector>

namespace vmxdeck::mixer_model
{

/** @brief Availability of an output device. */
enum class DeviceState : uint8_t
{
    Active,     /**< Connected and available. */
    Disabled,   /**< Disabled in OS settings. */
    NotPresent, /**< No longer present. */
    Unplugged,  /**< Jack unplugged. */
    Unknown,    /**< Could not be determined. */
};

/** @brief Activity of an app's audio session. */
enum class SessionState : uint8_t
{
    Active,   /**< Playing audio. */
    Inactive, /**< Exists but silent. */
    Expired,  /**< Ended, pending removal. */
    Unknown,  /**< Could not be determined. */
};

/** @brief Whether an app's volume, mute and peaks can be used. */
enum class ControlCapability : uint8_t
{
    Full,                 /**< Volume, mute and peaks work. */
    PendingAuthorization, /**< Waiting for OS permission (macOS System Audio
                               Recording). */
    Unsupported,          /**< Not supported on this OS or for this app. */
};

/** @brief One output device. */
struct Device
{
    std::string id;       /**< Stable vmx device id. */
    std::string name;     /**< Full display name. */
    std::string iconPath; /**< Icon path, if the OS provides one. */
    DeviceState state      = DeviceState::Unknown;
    bool        bIsDefault = false; /**< The default output device. */
    float       volume     = 0.0F;  /**< 0.0 to 1.0. */
    bool        bIsMuted   = false;
};

/** @brief One app's audio session on a device. */
struct Session
{
    std::string       deviceId; /**< The device it plays on. */
    std::string       id;       /**< vmx session id, unique on its device. */
    uint32_t          processId = 0U;
    std::string       name;     /**< Full display name. */
    std::string       iconPath; /**< App icon path, if the OS provides one. */
    SessionState      state             = SessionState::Unknown;
    ControlCapability controlCapability = ControlCapability::Unsupported;
    bool  bIsSystemSounds = false; /**< The OS system sounds session. */
    float volume          = 0.0F;  /**< 0.0 to 1.0. */
    bool  bIsMuted        = false;
};

/** @brief Every known device and session, sorted by id. */
struct Snapshot
{
    std::vector<Device>  devices;
    std::vector<Session> sessions; /**< Sorted by device id, then id. */
};

/** @brief What a `Event` reports. */
enum class EventKind : uint8_t
{
    DeviceAdded,    /**< `Event::device` is the new device. */
    DeviceUpdated,  /**< `Event::device` is the full new record. */
    DeviceRemoved,  /**< Only `Event::device`'s id is set. */
    SessionAdded,   /**< `Event::session` is the new session. */
    SessionUpdated, /**< `Event::session` is the full new record. */
    SessionRemoved, /**< Only `Event::session`'s ids are set. */
    Resync, /**< Events were dropped because nobody drained them: discard the
               local model and rebuild it from `snapshot()`. */
};

/** @brief One ordered change to the model. */
struct Event
{
    EventKind kind = EventKind::Resync;
    Device    device;  /**< Set for device events. */
    Session   session; /**< Set for session events. */
};

/** @brief Whether a `Peak` is a device's or a session's. */
enum class PeakTarget : uint8_t
{
    Device,
    Session,
};

/** @brief The latest peak level of one device or session. */
struct Peak
{
    PeakTarget  target = PeakTarget::Device;
    std::string deviceId;
    std::string sessionId;    /**< Empty for a device peak. */
    float       level = 0.0F; /**< 0.0 to 1.0. */
};

/** @brief Result of a volume or mute command. */
enum class CommandStatus : uint8_t
{
    Ok,              /**< Applied. */
    UnknownTarget,   /**< No such device or session (any more). */
    NotControllable, /**< The session's control capability is not `Full`. */
    InvalidValue,    /**< The volume is not a number. */
    BackendFailed,   /**< The OS refused the change. */
};

} // namespace vmxdeck::mixer_model
