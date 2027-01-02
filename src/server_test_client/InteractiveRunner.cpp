/**
 * @file InteractiveRunner.cpp
 * @brief Implementation of `vmxdeck::server_test_client::runInteractive()`
 *        and offscreen test entry points rendering live
 *        `vmxdeck::server_test_client::ClientSnapshot` state.
 */

/* ==== Application Includes ================================================ */
#include "InteractiveRunner.h"

#include "InteractiveInput.h"
#include "InteractiveState.h"
#include "InteractiveView.h"
#include "MixerRows.h"

/* ==== Library Includes ==================================================== */
#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/dom/node.hpp>
#include <ftxui/screen/screen.hpp>

/* ==== Standard Library Includes =========================================== */
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

namespace vmxdeck::server_test_client
{

/* ==== Forward Declarations ================================================ */

namespace
{

ftxui::Event toFtxuiEvent(const InteractiveEvent &event);
void         installInteractiveCallbacks(
    ClientModel                 &model,
    const std::function<void()> &notifyUi
);
ftxui::Component makeInteractiveApp(
    ClientModel                                           &model,
    const std::shared_ptr<embr::link::TcpClientTransport> &pTcpTransport,
    InteractiveState                                      &ui,
    std::atomic<bool>                                     &bUiAlive,
    const std::function<void()>                           &requestExit
);

} // namespace

/* ==== Public Function Implementations ===================================== */

int
runInteractive
(
    ClientModel                                           &model,
    const std::shared_ptr<embr::link::TcpClientTransport> &pTcpTransport
)
{
    auto screen = ftxui::ScreenInteractive::Fullscreen();
    screen.ForceHandleCtrlC(false);

    std::atomic<bool> bUiAlive{false};
    installInteractiveCallbacks(
        model,
        [&screen, &bUiAlive]
        {
            if (bUiAlive.load(std::memory_order_acquire))
            {
                screen.PostEvent(ftxui::Event::Custom);
            }
        }
    );

    InteractiveState            ui;
    const std::function<void()> requestExit = [&]
    {
        bUiAlive.store(false, std::memory_order_release);
        model.setCallbacks({});
        screen.Exit();
    };

    const auto app =
        makeInteractiveApp(model, pTcpTransport, ui, bUiAlive, requestExit);
    screen.Loop(app);

    bUiAlive.store(false, std::memory_order_release);
    model.setCallbacks({});
    model.stop();
    return ui.bStartFailed ? EXIT_FAILURE : EXIT_SUCCESS;
}

std::string
renderInteractiveText
(
    const ClientSnapshot &snap,
    InteractiveState     &ui,
    bool                  bHasTcpTransport,
    int                   width,
    int                   height
)
{
    return renderInteractiveScreenText(
        snap, ui, bHasTcpTransport, width, height
    );
}

bool
dispatchInteractiveInput
(
    const InteractiveEvent                                &event,
    ClientModel                                           &model,
    const std::shared_ptr<embr::link::TcpClientTransport> &pTcpTransport,
    InteractiveState                                      &ui
)
{
    const ftxui::Event ftxEvent = toFtxuiEvent(event);
    if (handleNavigationEvent(ftxEvent, model, ui))
    {
        return true;
    }
    return handleCommandEvent(ftxEvent, model, pTcpTransport, ui);
}

int
runInteractiveOffscreen
(
    ClientModel                                           &model,
    const std::shared_ptr<embr::link::TcpClientTransport> &pTcpTransport,
    const std::function<void(const InteractiveOffscreenDriver &)> &drive
)
{
    std::atomic<bool>       bUiAlive{false};
    std::mutex              notifyMutex;
    std::condition_variable notifyCv;
    uint64_t                updateCount = 0U;
    uint64_t                seenUpdates = 0U;

    installInteractiveCallbacks(
        model,
        [&]
        {
            if (bUiAlive.load(std::memory_order_acquire))
            {
                {
                    const std::scoped_lock lock(notifyMutex);
                    ++updateCount;
                }
                notifyCv.notify_all();
            }
        }
    );

    InteractiveState            ui;
    bool                        bExited     = false;
    const std::function<void()> requestExit = [&]
    {
        bUiAlive.store(false, std::memory_order_release);
        model.setCallbacks({});
        bExited = true;
    };

    const auto app =
        makeInteractiveApp(model, pTcpTransport, ui, bUiAlive, requestExit);

    const InteractiveOffscreenDriver driver{
        .renderFrame =
            [&app](int width, int height)
        {
            auto screen = ftxui::Screen::Create(
                ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height)
            );
            ftxui::Render(screen, app->Render());
            return screenToPlainText(screen);
        },
        .sendEvent = [&app](const InteractiveEvent &event)
        { return app->OnEvent(toFtxuiEvent(event)); },
        .waitForUpdate =
            [&](std::chrono::milliseconds timeout)
        {
            std::unique_lock<std::mutex> lock(notifyMutex);
            const bool                   bNotified = notifyCv.wait_for(
                lock, timeout, [&] { return updateCount != seenUpdates; }
            );
            seenUpdates = updateCount;
            return bNotified;
        },
        .exited = [&bExited] { return bExited; },
        .state  = [&ui] { return ui; },
    };

    if (drive)
    {
        drive(driver);
    }

    bUiAlive.store(false, std::memory_order_release);
    model.setCallbacks({});
    model.stop();
    return ui.bStartFailed ? EXIT_FAILURE : EXIT_SUCCESS;
}

/* ==== Static Function Implementations ===================================== */

namespace
{

ftxui::Event
toFtxuiEvent
(
    const InteractiveEvent &event
)
{
    switch (event.key)
    {
        case InteractiveKey::ArrowUp: return ftxui::Event::ArrowUp;
        case InteractiveKey::ArrowDown: return ftxui::Event::ArrowDown;
        case InteractiveKey::ArrowLeft: return ftxui::Event::ArrowLeft;
        case InteractiveKey::ArrowRight: return ftxui::Event::ArrowRight;
        case InteractiveKey::Escape: return ftxui::Event::Escape;
        case InteractiveKey::CtrlC: return ftxui::Event::CtrlC;
        case InteractiveKey::Custom: return ftxui::Event::Custom;
        case InteractiveKey::Resize:
            return ftxui::Event::Special(std::string(1U, '\0'));
        case InteractiveKey::Character:
        default: return ftxui::Event::Character(event.ch);
    }
}

void
installInteractiveCallbacks
(
    ClientModel                 &model,
    const std::function<void()> &notifyUi
)
{
    ClientCallbacks cbs;
    cbs.onStateChanged = [notifyUi](ClientState)
    {
        notifyUi();
    };
    cbs.onModelUpdated = [notifyUi]
    {
        notifyUi();
    };
    cbs.onSnapshotComplete = [notifyUi](uint32_t, size_t, size_t)
    {
        notifyUi();
    };
    cbs.onProtocolEvent = [notifyUi](const ProtocolEvent &)
    {
        notifyUi();
    };
    model.setCallbacks(std::move(cbs));
}

ftxui::Component
makeInteractiveApp
(
    ClientModel                                           &model,
    const std::shared_ptr<embr::link::TcpClientTransport> &pTcpTransport,
    InteractiveState                                      &ui,
    std::atomic<bool>                                     &bUiAlive,
    const std::function<void()>                           &requestExit
)
{
    const auto root = ftxui::Renderer(
        [&model, &pTcpTransport, &ui, &bUiAlive, &requestExit]
        {
            if (!ui.bModelStarted)
            {
                ui.bModelStarted = true;
                bUiAlive.store(true, std::memory_order_release);
                if (!model.start())
                {
                    ui.bStartFailed = true;
                    requestExit();
                }
            }

            ClientSnapshot snap = model.snapshot();
            if (ui.bLogFrozen)
            {
                snap.recentEvents = ui.frozenEvents;
            }
            const auto rows = buildMixerRows(snap);
            ui.selectedIndex =
                resolveSelection(rows, ui.selection, ui.selectedIndex);

            return renderInteractiveFrame(
                snap, rows, ui.selectedIndex, ui, pTcpTransport != nullptr
            );
        }
    );

    return ftxui::CatchEvent(
        root,
        [&model, &pTcpTransport, &ui, &requestExit](const ftxui::Event &event)
        {
            if (event == ftxui::Event::Custom)
            {
                return true;
            }

            if ((event == ftxui::Event::Character('q')) ||
                (event == ftxui::Event::Character('Q')) ||
                (event == ftxui::Event::Escape) ||
                (event == ftxui::Event::CtrlC))
            {
                requestExit();
                return true;
            }

            if (handleNavigationEvent(event, model, ui))
            {
                return true;
            }

            return handleCommandEvent(event, model, pTcpTransport, ui);
        }
    );
}

} // namespace

} // namespace vmxdeck::server_test_client
