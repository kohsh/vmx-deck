/**
 * @file InstallCommand.h
 * @ingroup vmxdeck_server
 * @brief `server --install` and `server --uninstall`.
 *
 * CMake compiles exactly one implementation: `InstallCommand_linux.cpp`, or
 * `InstallCommand_other.cpp`, which says to use the desktop app instead.
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <string>
#include <vector>

namespace vmxdeck::server
{

/**
 * @brief Sets the server up to start when the user logs in, and offers to let
 *        them open decks on USB.
 *
 * Copies the program to `~/.local/share/vmxdeck`, links it from `~/.local/bin`
 * as `vmxdeck-server`, and starts a systemd user service. Doing it again
 * updates all of these.
 *
 * @param arguments The command line without the program's name; its other
 *                  options become the service's.
 * @return The process's exit code.
 */
int runInstall(const std::vector<std::string> &arguments);

/** @brief Undoes runInstall(), paired devices included. */
int runUninstall();

} // namespace vmxdeck::server
