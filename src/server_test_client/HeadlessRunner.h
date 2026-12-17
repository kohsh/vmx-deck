/**
 * @file HeadlessRunner.h
 * @ingroup vmxdeck_server_test_client
 * @brief Scripted stdin/stdout runner (`vmxdeck::server_test_client::runHeadless()`)
 *        for `server_test_client/main.cpp`.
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
 * @brief Runs `server_test_client/main.cpp` in headless/scripted mode.
 *
 * Emits structured `EVENT` lines on stdout and processes line-based commands
 * on stdin until EOF or quit.
 *
 * @param model         `ClientModel` state machine to start and drive.
 * @param pTcpTransport Optional `embr::link::TcpClientTransport`
 *                      handle enabling
 *                      `embr::link::TcpClientTransport::disconnect()`
 *                      and
 *                      `embr::link::TcpClientTransport::reconnect()`
 *                      commands (nullptr in serial mode).
 * @return Process exit status (`0` on success, non-zero on startup failure).
 */
int runHeadless(
    ClientModel                                           &model,
    const std::shared_ptr<embr::link::TcpClientTransport> &pTcpTransport
);

} // namespace vmxdeck::server_test_client
