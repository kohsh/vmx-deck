/**
 * @file AppVolumeKey.h
 * @ingroup vmxdeck_volume_memory
 * @brief The name an app's remembered volume is kept under.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmxdeck/local_mixer/LocalMixerTypes.h>

/* ==== Standard Library Includes =========================================== */
#include <string>

namespace vmxdeck::volume_memory
{

/**
 * @brief The key an app's volume is remembered under, the same each time the
 *        app runs.
 *
 * The OS system sounds session is `system-sounds`. Otherwise it is the app's
 * icon path (its bundle on macOS, its executable on Windows) when the OS gives
 * one, else its display name. Control characters are replaced with spaces, so
 * a key is always one line.
 *
 * @param session The session, as `vmxdeck::local_mixer::LocalMixerObserver`
 *                reports it.
 * @return The key, or an empty string for a session with neither an icon path
 *         nor a name (it is not remembered).
 */
[[nodiscard]] std::string
appVolumeKey(const vmxdeck::local_mixer::LocalSession &session);

} // namespace vmxdeck::volume_memory
