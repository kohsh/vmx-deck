/**
 * @file ShutdownSignal_windows.h
 * @ingroup vmxdeck_server
 * @brief The Windows console control handler behind `ShutdownSignal.h`,
 *        declared so tests can call it.
 */
#pragma once

/* ==== System Includes ===================================================== */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace vmxdeck::server
{

/**
 * @brief The handler `installShutdownHandlers()` registers with
 *        `SetConsoleCtrlHandler()`.
 *
 * Raises the shutdown flag for Ctrl+C, Ctrl+Break, close, logoff and shutdown
 * events, and ignores any other.
 *
 * @param ctrlType Console control event (`CTRL_*_EVENT`).
 * @return `TRUE` when the event was handled, `FALSE` otherwise.
 */
BOOL WINAPI handleConsoleCtrl(DWORD ctrlType);

} // namespace vmxdeck::server
