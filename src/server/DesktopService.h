/**
 * @file DesktopService.h
 * @ingroup vmxdeck_server
 * @brief What `server --install` writes: the systemd user service and the udev
 *        rules, as text.
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace vmxdeck::server
{

/**
 * @brief The service's arguments, from those `server --install` was given.
 *
 * The user's own options are kept. Where they are silent, the service finds
 * decks on USB, serves the web mixer to this computer only, keeps its pairings
 * and host key in @p stateDir, and logs only problems.
 *
 * @param given    The command line without the program's name.
 * @param stateDir Folder for `--pairing-file` and `--host-key-file`.
 */
std::vector<std::string> desktopServiceArguments(
    const std::vector<std::string> &given,
    const std::filesystem::path    &stateDir
);

/**
 * @brief Quotes @p argument for a systemd `ExecStart=` line: `%` and `$` stand
 *        for themselves, and blanks don't split it.
 */
std::string quoteForSystemd(std::string_view argument);

/** @brief The unit file of the user service running @p program. */
std::string desktopServiceUnit(
    const std::filesystem::path    &program,
    const std::vector<std::string> &arguments
);

/**
 * @brief The udev rules that let the logged-in user open decks.
 *
 * They match the names decks report (`usb_identity.h`), since their USB numbers
 * are the chip maker's and shared by many devices.
 */
std::string deckAccessRules();

} // namespace vmxdeck::server
