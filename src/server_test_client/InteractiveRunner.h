/**
 * @file InteractiveRunner.h
 * @ingroup vmxdeck_server_test_client
 * @brief Interactive FTXUI terminal front-end
 *        (`vmxdeck::server_test_client::runInteractive()`) for
 *        `server_test_client/main.cpp`.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/link/transport/TcpClientTransport.h>
#include <vmxdeck/server_test_client/ClientModel.h>

/* ==== Standard Library Includes =========================================== */
#include <memory>

namespace vmxdeck::server_test_client
{

/* ==== Forward Declarations ================================================ */

/**
 * @brief Runs `server_test_client/main.cpp` in interactive FTXUI fullscreen
 *        terminal mode.
 *
 * Displays live connection/wire telemetry (`ClientStats`), a navigable audio
 * device/session mixer (`DeviceInfo` / `SessionInfo`) with `vmxDeckUq115_t`
 * volumes and live peak meters, and a scrollable color-coded serial protocol
 * event feed (`ProtocolEvent`).
 *
 * @param model         `ClientModel` state machine started once the FTXUI event
 *                      loop is installed.
 * @param pTcpTransport Optional `embr::link::TcpClientTransport`
 *                      handle enabling the interactive
 *                      `embr::link::TcpClientTransport::disconnect()`
 *                      /
 *                      `embr::link::TcpClientTransport::reconnect()`
 *                      toggle (nullptr in serial mode).
 * @return Process exit status (`0` on success, non-zero on startup failure).
 */
int runInteractive(
    ClientModel                                           &model,
    const std::shared_ptr<embr::link::TcpClientTransport> &pTcpTransport
);

} // namespace vmxdeck::server_test_client
