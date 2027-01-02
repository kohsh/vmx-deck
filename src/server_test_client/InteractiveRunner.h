/**
 * @file InteractiveRunner.h
 * @ingroup vmxdeck_server_test_client
 * @brief Interactive FTXUI terminal front-end
 *        (`vmxdeck::server_test_client::runInteractive()`) and offscreen
 *        snapshot/runner helpers for `server_test_client/main.cpp`.
 */
#pragma once

/* ==== Application Includes ================================================ */
#include "InteractiveState.h"

/* ==== Library Includes ==================================================== */
#include <embr/link/transport/TcpClientTransport.h>
#include <vmxdeck/server_test_client/ClientModel.h>

/* ==== Standard Library Includes =========================================== */
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace vmxdeck::server_test_client
{

/* ==== Types =============================================================== */

/** @brief Input event kinds mapped to `ftxui::Event` for offscreen tests. */
enum class InteractiveKey : uint8_t
{
    ArrowUp,
    ArrowDown,
    ArrowLeft,
    ArrowRight,
    Escape,
    CtrlC,
    Custom,
    Resize,
    Character,
};

/** @brief FTXUI-header-free input event for offscreen input and runner tests.
 */
struct InteractiveEvent
{
    InteractiveKey key = InteractiveKey::Character;
    char           ch  = '\0';

    static InteractiveEvent arrowUp()
    {
        return {.key = InteractiveKey::ArrowUp, .ch = '\0'};
    }
    static InteractiveEvent arrowDown()
    {
        return {.key = InteractiveKey::ArrowDown, .ch = '\0'};
    }
    static InteractiveEvent arrowLeft()
    {
        return {.key = InteractiveKey::ArrowLeft, .ch = '\0'};
    }
    static InteractiveEvent arrowRight()
    {
        return {.key = InteractiveKey::ArrowRight, .ch = '\0'};
    }
    static InteractiveEvent escape()
    {
        return {.key = InteractiveKey::Escape, .ch = '\0'};
    }
    static InteractiveEvent ctrlC()
    {
        return {.key = InteractiveKey::CtrlC, .ch = '\0'};
    }
    static InteractiveEvent custom()
    {
        return {.key = InteractiveKey::Custom, .ch = '\0'};
    }
    static InteractiveEvent resize()
    {
        return {.key = InteractiveKey::Resize, .ch = '\0'};
    }
    static InteractiveEvent character(
        char c
    )
    {
        return {.key = InteractiveKey::Character, .ch = c};
    }
};

/** @brief Operations exposed to a scripted driver in `runInteractiveOffscreen()`. */
struct InteractiveOffscreenDriver
{
    /** @brief Renders one frame at @p width x @p height and returns plain UTF-8
     *         text. */
    std::function<std::string(int width, int height)> renderFrame;
    /** @brief Dispatches @p event into the FTXUI component tree. */
    std::function<bool(const InteractiveEvent &event)> sendEvent;
    /** @brief Waits up to @p timeout for the next model callback notification. */
    std::function<bool(std::chrono::milliseconds timeout)> waitForUpdate;
    /** @brief True once the component requested exit (quit key or start failure).
     */
    std::function<bool()> exited;
    /** @brief Copy of the current `InteractiveState`. */
    std::function<InteractiveState()> state;
};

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

/**
 * @brief Renders one interactive frame from @p snap and @p ui at
 *        @p width x @p height into an offscreen FTXUI screen and returns plain
 *        UTF-8 text (without requiring callers to include FTXUI headers).
 */
std::string renderInteractiveText(
    const ClientSnapshot &snap,
    InteractiveState     &ui,
    bool                  bHasTcpTransport,
    int                   width,
    int                   height
);

/**
 * @brief Translates @p event to an `ftxui::Event` and feeds it to
 *        `handleNavigationEvent()` then `handleCommandEvent()`.
 * @return True when @p event was consumed.
 */
bool dispatchInteractiveInput(
    const InteractiveEvent                                &event,
    ClientModel                                           &model,
    const std::shared_ptr<embr::link::TcpClientTransport> &pTcpTransport,
    InteractiveState                                      &ui
);

/**
 * @brief Runs the interactive FTXUI component and `ClientModel` lifecycle
 *        offscreen without touching a terminal, letting @p drive render frames
 *        and inject input events.
 * @return Process exit status (`EXIT_SUCCESS` or `EXIT_FAILURE`).
 */
int runInteractiveOffscreen(
    ClientModel                                           &model,
    const std::shared_ptr<embr::link::TcpClientTransport> &pTcpTransport,
    const std::function<void(const InteractiveOffscreenDriver &)> &drive
);

} // namespace vmxdeck::server_test_client
