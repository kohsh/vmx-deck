/**
 * @file DeckPanelAppTest.cpp
 * @brief In-process event-loop, input-mapping, scripted-step and screenshot
 *        tests for `runDeckPanelApp` on SDL2's headless dummy/software drivers.
 */

/* ==== Application Includes ================================================ */
#include "DeckPanelApp.h"
#include "PanelTestSupport.h"

/* ==== Library Includes ==================================================== */
#include <SDL.h>
#include <embr/sim/panel/KnobController.h>
#include <embr/sim/panel/PanelLayout.h>
#include <embr/sim/panel/PanelProtocol.h>
#include <embr/sim/test_support/TestSocket.h>
#include <gtest/gtest.h>
#include <vmxdeck/client_front_panel_sim/DeckPanelSpec.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <ios>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace
{

using namespace std::chrono_literals;
using embr::sim::KnobWidget;
using embr::sim::kPixelsPerDetent;
using embr::sim::PanelCommand;
using embr::sim::PanelLayout;
using embr::test_support::TestSocket;
using vmxdeck::client_front_panel_sim::kLcdHeight;
using vmxdeck::client_front_panel_sim::kLcdWidth;
using vmxdeck::client_front_panel_sim::kNavKnobId;
using vmxdeck::client_front_panel_sim::kVolKnobId;
using vmxdeck::client_front_panel_sim::makeDeckKnobs;
using vmxdeck::client_front_panel_sim::makeDeckLayout;
using vmxdeck::client_front_panel_sim::detail::runDeckPanelApp;
using vmxdeck::testing::FakeBridge;
using vmxdeck::testing::loadBmpImage;
using vmxdeck::testing::ScratchDir;

/* ==== Constants =========================================================== */

constexpr uint32_t kPressedRingRgb = 0xFACC15U;
constexpr uint32_t kWhiteRgb       = 0xFFFFFFU;
constexpr uint16_t kRgb565Green    = 0x07E0U;
constexpr uint16_t kRgb565Blue     = 0x001FU;

/** @brief Ends a run whose input never came: far above what a busy machine
 *         needs, below CTest's time limit. */
constexpr const char *kBackstopMs = "20000";

/** @brief The longest wait for one step, within @ref kBackstopMs. */
constexpr auto kStepLimit = 15s;

/* ==== Internal Types ====================================================== */

/** @brief Configures SDL2 headless drivers for the lifetime of one test. */
class ScopedSdlDrivers
{
  public:
    explicit ScopedSdlDrivers(
        const char *pVideoDriver = "dummy"
    )
    {
        (void)SDL_setenv("SDL_VIDEODRIVER", pVideoDriver, 1);
        (void)SDL_setenv("SDL_RENDER_DRIVER", "software", 1);
    }

    ~ScopedSdlDrivers()
    {
        (void)SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
        (void)SDL_setenv("SDL_RENDER_DRIVER", "software", 1);
    }

    ScopedSdlDrivers(const ScopedSdlDrivers &)            = delete;
    ScopedSdlDrivers &operator=(const ScopedSdlDrivers &) = delete;
    ScopedSdlDrivers(ScopedSdlDrivers &&)                 = delete;
    ScopedSdlDrivers &operator=(ScopedSdlDrivers &&)      = delete;
};

/** @brief Joins a `std::thread` on every exit path. */
class ScopedThread
{
  public:
    explicit ScopedThread(
        std::thread thread
    )
    : m_thread(std::move(thread))
    {
    }

    ~ScopedThread()
    {
        join();
    }

    ScopedThread(const ScopedThread &)            = delete;
    ScopedThread &operator=(const ScopedThread &) = delete;
    ScopedThread(ScopedThread &&)                 = delete;
    ScopedThread &operator=(ScopedThread &&)      = delete;

    void join()
    {
        if (m_thread.joinable())
        {
            m_thread.join();
        }
    }

  private:
    std::thread m_thread;
};

/* ==== Forward Declarations ================================================ */

int          runApp(const std::vector<std::string> &args);
uint16_t     pickUnusedPort();
PanelCommand encoderCmd(uint8_t id, int8_t detents);
PanelCommand buttonCmd(uint8_t id, bool bPressed);
void         pushQuit();
void         pushKey(SDL_Keycode sym, bool bDown, uint8_t repeat = 0U);
void         pushMouseButton(int x, int y, uint8_t button, bool bDown);
void         pushMouseMotion(int x, int y);
bool
waitUntil(const std::function<bool()> &pred, std::chrono::milliseconds timeout);
bool acceptAndHandshake(FakeBridge &bridge);
bool fileTailHasNonZeroByte(const std::filesystem::path &path);
void expectQuitByTrigger(const std::function<void()> &trigger);

/* ==== Static Function Implementations ===================================== */

int
runApp
(
    const std::vector<std::string> &args
)
{
    std::vector<const char *> argv;
    argv.reserve(args.size());
    for (const std::string &arg : args)
    {
        argv.push_back(arg.c_str());
    }
    return runDeckPanelApp(static_cast<int>(argv.size()), argv.data());
}

uint16_t
pickUnusedPort()
{
    uint16_t port = 0U;
    {
        const TestSocket sock = TestSocket::listenLoopback(port);
        (void)sock;
    }
    return port;
}

PanelCommand
encoderCmd
(
    uint8_t id,
    int8_t  detents
)
{
    return PanelCommand{
        .kind  = PanelCommand::Kind::Encoder,
        .id    = id,
        .value = detents,
    };
}

PanelCommand
buttonCmd
(
    uint8_t id,
    bool    bPressed
)
{
    return PanelCommand{
        .kind  = PanelCommand::Kind::Button,
        .id    = id,
        .value = static_cast<int8_t>(bPressed ? 1 : 0),
    };
}

void
pushQuit()
{
    SDL_Event ev{};
    ev.type = SDL_QUIT;
    (void)SDL_PushEvent(&ev);
}

void
pushKey
(
    SDL_Keycode sym,
    bool        bDown,
    uint8_t     repeat
)
{
    SDL_Event ev{};
    ev.type           = bDown ? SDL_KEYDOWN : SDL_KEYUP;
    ev.key.state      = bDown ? SDL_PRESSED : SDL_RELEASED;
    ev.key.repeat     = repeat;
    ev.key.keysym.sym = sym;
    (void)SDL_PushEvent(&ev);
}

void
pushMouseButton
(
    int     x,
    int     y,
    uint8_t button,
    bool    bDown
)
{
    SDL_Event ev{};
    ev.type          = bDown ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
    ev.button.button = button;
    ev.button.state  = bDown ? SDL_PRESSED : SDL_RELEASED;
    ev.button.clicks = 1U;
    ev.button.x      = x;
    ev.button.y      = y;
    (void)SDL_PushEvent(&ev);
}

void
pushMouseMotion
(
    int x,
    int y
)
{
    SDL_Event ev{};
    ev.type     = SDL_MOUSEMOTION;
    ev.motion.x = x;
    ev.motion.y = y;
    (void)SDL_PushEvent(&ev);
}

bool
waitUntil
(
    const std::function<bool()> &pred,
    std::chrono::milliseconds    timeout
)
{
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline)
    {
        if (pred())
        {
            return true;
        }
        std::this_thread::sleep_for(5ms);
    }
    return pred();
}

bool
acceptAndHandshake
(
    FakeBridge &bridge
)
{
    if (!bridge.accept())
    {
        return false;
    }
    const bool bVideoUp =
        waitUntil([] { return SDL_WasInit(SDL_INIT_VIDEO) != 0U; }, kStepLimit);
    if (!bVideoUp)
    {
        return false;
    }

    // Pump DOWN until the client's socket is published and forwards a packet.
    std::atomic<bool> bGotFirst{false};
    ScopedThread      pumper(
        std::thread(
            [&bGotFirst]
            {
                const auto deadline =
                    std::chrono::steady_clock::now() + kStepLimit;
                while (!bGotFirst.load() &&
                       (std::chrono::steady_clock::now() < deadline))
                {
                    pushKey(SDLK_DOWN, true);
                    pushKey(SDLK_DOWN, false);
                    std::this_thread::sleep_for(20ms);
                }
            }
        )
    );
    const auto first = bridge.receive();
    bGotFirst.store(true);
    pumper.join();
    if (!first.has_value())
    {
        return false;
    }

    // Flush any queued DOWN packets using a single encoder-2 marker.
    pushKey(SDLK_LEFT, true);
    pushKey(SDLK_LEFT, false);
    const PanelCommand marker = encoderCmd(kVolKnobId, -1);
    while (true)
    {
        const auto cmd = bridge.receive();
        if (!cmd.has_value())
        {
            return false;
        }
        if (*cmd == marker)
        {
            return true;
        }
    }
}

bool
fileTailHasNonZeroByte
(
    const std::filesystem::path &path
)
{
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in.is_open())
    {
        return false;
    }
    const auto pos = in.tellg();
    if (pos < std::streamoff{64})
    {
        return false;
    }
    in.seekg(pos - std::streamoff{64});
    std::array<char, 64> tail{};
    in.read(tail.data(), static_cast<std::streamsize>(tail.size()));
    return std::ranges::any_of(tail, [](char byte) { return byte != 0; });
}

void
expectQuitByTrigger
(
    const std::function<void()> &trigger
)
{
    FakeBridge bridge;
    ASSERT_TRUE(bridge.isListening());

    std::atomic<bool> bTriggered{false};
    ScopedThread      driver(
        std::thread(
            [&bridge, &trigger, &bTriggered]
            {
                if (acceptAndHandshake(bridge))
                {
                    bTriggered.store(true);
                    trigger();
                }
            }
        )
    );

    const auto started = std::chrono::steady_clock::now();
    const int  rc      = runApp(
        {
            "client_front_panel_sim",
            "--port",
            std::to_string(bridge.port()),
            "--quit-after",
            kBackstopMs,
        }
    );
    driver.join();
    const auto elapsed = std::chrono::steady_clock::now() - started;

    EXPECT_EQ(rc, 0);
    EXPECT_TRUE(bTriggered.load());
    EXPECT_LT(elapsed, kStepLimit);
}

} // namespace

/* ==== Tests =============================================================== */

TEST(
    DeckPanelAppTest,
    BadOptionValueOrUnknownPressExitsOneWithoutOpeningSdl
)
{
    const ScopedSdlDrivers env("no_such_driver_vmxdeck");

    SDL_ClearError();
    EXPECT_EQ(
        runApp({"client_front_panel_sim", "--quit-after", "notanumber"}), 1
    );
    EXPECT_EQ(SDL_WasInit(SDL_INIT_VIDEO), 0U);
    EXPECT_STREQ(SDL_GetError(), "");

    SDL_ClearError();
    EXPECT_EQ(
        runApp({"client_front_panel_sim", "--snapshot", "missing_at.bmp"}), 1
    );
    EXPECT_EQ(SDL_WasInit(SDL_INIT_VIDEO), 0U);
    EXPECT_STREQ(SDL_GetError(), "");

    SDL_ClearError();
    EXPECT_EQ(
        runApp({"client_front_panel_sim", "--press", "no-such-action@100"}), 1
    );
    EXPECT_EQ(SDL_WasInit(SDL_INIT_VIDEO), 0U);
    EXPECT_STREQ(SDL_GetError(), "");
}

TEST(
    DeckPanelAppTest,
    UnknownVideoDriverExitsOne
)
{
    const ScopedSdlDrivers env("no_such_driver_vmxdeck");
    const uint16_t         unusedPort = pickUnusedPort();

    EXPECT_EQ(
        runApp(
            {
                "client_front_panel_sim",
                "--port",
                std::to_string(unusedPort),
                "--quit-after",
                "500",
            }
        ),
        1
    );
    EXPECT_EQ(SDL_WasInit(SDL_INIT_VIDEO), 0U);
}

TEST(
    DeckPanelAppTest,
    QuitsByQuitAfter
)
{
    const ScopedSdlDrivers env;
    FakeBridge             bridge;
    ASSERT_TRUE(bridge.isListening());

    const int rc = runApp(
        {
            "client_front_panel_sim",
            "--port",
            std::to_string(bridge.port()),
            "--quit-after",
            "100",
        }
    );
    EXPECT_EQ(rc, 0);
}

TEST(
    DeckPanelAppTest,
    QuitsByKeyQEscapeAndSdlQuit
)
{
    const ScopedSdlDrivers env;

    expectQuitByTrigger([] { pushKey(SDLK_q, true); });
    expectQuitByTrigger([] { pushKey(SDLK_ESCAPE, true); });
    expectQuitByTrigger([] { pushQuit(); });
}

TEST(
    DeckPanelAppTest,
    KeyboardControlsSendDocumentedCommands
)
{
    const ScopedSdlDrivers env;
    FakeBridge             bridge;
    ASSERT_TRUE(bridge.isListening());

    ScopedThread driver(
        std::thread(
            [&bridge]
            {
                if (!acceptAndHandshake(bridge))
                {
                    EXPECT_TRUE(false) << "Bridge handshake failed";
                    pushQuit();
                    return;
                }

                struct TurnCase
                {
                    SDL_Keycode  key;
                    PanelCommand expected;
                };
                const std::array<TurnCase, 8> turns = {
                    TurnCase{
                        .key      = SDLK_w,
                        .expected = encoderCmd(kNavKnobId, -1),
                    },
                    TurnCase{
                        .key      = SDLK_s,
                        .expected = encoderCmd(kNavKnobId, 1),
                    },
                    TurnCase{
                        .key      = SDLK_UP,
                        .expected = encoderCmd(kNavKnobId, -1),
                    },
                    TurnCase{
                        .key      = SDLK_DOWN,
                        .expected = encoderCmd(kNavKnobId, 1),
                    },
                    TurnCase{
                        .key      = SDLK_a,
                        .expected = encoderCmd(kVolKnobId, -1),
                    },
                    TurnCase{
                        .key      = SDLK_d,
                        .expected = encoderCmd(kVolKnobId, 1),
                    },
                    TurnCase{
                        .key      = SDLK_LEFT,
                        .expected = encoderCmd(kVolKnobId, -1),
                    },
                    TurnCase{
                        .key      = SDLK_RIGHT,
                        .expected = encoderCmd(kVolKnobId, 1),
                    },
                };
                for (const TurnCase &tc : turns)
                {
                    pushKey(tc.key, true);
                    pushKey(tc.key, false);
                    EXPECT_EQ(
                        bridge.receive(),
                        std::optional<PanelCommand>(tc.expected)
                    );
                }

                struct ButtonCase
                {
                    SDL_Keycode key;
                    uint8_t     id;
                };
                const std::array<ButtonCase, 4> buttons = {
                    ButtonCase{.key = SDLK_m, .id = kVolKnobId},
                    ButtonCase{.key = SDLK_SPACE, .id = kVolKnobId},
                    ButtonCase{.key = SDLK_TAB, .id = kNavKnobId},
                    ButtonCase{.key = SDLK_RETURN, .id = kNavKnobId},
                };
                for (const ButtonCase &bc : buttons)
                {
                    pushKey(bc.key, true);
                    EXPECT_EQ(
                        bridge.receive(),
                        std::optional<PanelCommand>(buttonCmd(bc.id, true))
                    );
                    pushKey(bc.key, false);
                    EXPECT_EQ(
                        bridge.receive(),
                        std::optional<PanelCommand>(buttonCmd(bc.id, false))
                    );
                }

                pushQuit();
            }
        )
    );

    const int rc = runApp(
        {
            "client_front_panel_sim",
            "--port",
            std::to_string(bridge.port()),
            "--quit-after",
            kBackstopMs,
        }
    );
    driver.join();
    EXPECT_EQ(rc, 0);
}

TEST(
    DeckPanelAppTest,
    AutoRepeatIgnoredForButtonsAndAcceptedForArrows
)
{
    const ScopedSdlDrivers env;
    FakeBridge             bridge;
    ASSERT_TRUE(bridge.isListening());

    ScopedThread driver(
        std::thread(
            [&bridge]
            {
                if (!acceptAndHandshake(bridge))
                {
                    EXPECT_TRUE(false) << "Bridge handshake failed";
                    pushQuit();
                    return;
                }

                pushKey(SDLK_m, true, 1U);
                pushKey(SDLK_TAB, true, 1U);
                pushKey(SDLK_l, true, 1U);
                pushKey(SDLK_RIGHT, true, 1U);
                EXPECT_EQ(
                    bridge.receive(),
                    std::optional<PanelCommand>(encoderCmd(kVolKnobId, 1))
                );

                pushKey(SDLK_UP, true, 1U);
                EXPECT_EQ(
                    bridge.receive(),
                    std::optional<PanelCommand>(encoderCmd(kNavKnobId, -1))
                );

                pushQuit();
            }
        )
    );

    const int rc = runApp(
        {
            "client_front_panel_sim",
            "--port",
            std::to_string(bridge.port()),
            "--quit-after",
            kBackstopMs,
        }
    );
    driver.join();
    EXPECT_EQ(rc, 0);
}

TEST(
    DeckPanelAppTest,
    LongPressKeyHoldsNavKnobAndReleasesByItself
)
{
    const ScopedSdlDrivers env;
    FakeBridge             bridge;
    ASSERT_TRUE(bridge.isListening());

    ScopedThread driver(
        std::thread(
            [&bridge]
            {
                if (!acceptAndHandshake(bridge))
                {
                    EXPECT_TRUE(false) << "Bridge handshake failed";
                    pushQuit();
                    return;
                }

                const auto pressedAt = std::chrono::steady_clock::now();
                pushKey(SDLK_l, true);
                pushKey(SDLK_l, false);

                EXPECT_EQ(
                    bridge.receive(),
                    std::optional<PanelCommand>(buttonCmd(kNavKnobId, true))
                );
                EXPECT_EQ(
                    bridge.receive(),
                    std::optional<PanelCommand>(buttonCmd(kNavKnobId, false))
                );
                const auto heldFor =
                    std::chrono::steady_clock::now() - pressedAt;
                EXPECT_GE(heldFor, 700ms);

                pushQuit();
            }
        )
    );

    const int rc = runApp(
        {
            "client_front_panel_sim",
            "--port",
            std::to_string(bridge.port()),
            "--quit-after",
            kBackstopMs,
        }
    );
    driver.join();
    EXPECT_EQ(rc, 0);
}

TEST(
    DeckPanelAppTest,
    MouseClickDragAndRightClickOnKnobs
)
{
    const ScopedSdlDrivers env;
    FakeBridge             bridge;
    ASSERT_TRUE(bridge.isListening());

    const auto knobs = makeDeckKnobs(makeDeckLayout(false));
    ASSERT_EQ(knobs.size(), 2U);
    const KnobWidget &nav = knobs[0];
    const KnobWidget &vol = knobs[1];

    ScopedThread driver(
        std::thread(
            [&bridge, &nav, &vol]
            {
                if (!acceptAndHandshake(bridge))
                {
                    EXPECT_TRUE(false) << "Bridge handshake failed";
                    pushQuit();
                    return;
                }

                // Left click presses and releases each knob.
                pushMouseButton(nav.cx, nav.cy, SDL_BUTTON_LEFT, true);
                EXPECT_EQ(
                    bridge.receive(),
                    std::optional<PanelCommand>(buttonCmd(kNavKnobId, true))
                );
                pushMouseButton(nav.cx, nav.cy, SDL_BUTTON_LEFT, false);
                EXPECT_EQ(
                    bridge.receive(),
                    std::optional<PanelCommand>(buttonCmd(kNavKnobId, false))
                );

                pushMouseButton(vol.cx, vol.cy, SDL_BUTTON_LEFT, true);
                EXPECT_EQ(
                    bridge.receive(),
                    std::optional<PanelCommand>(buttonCmd(kVolKnobId, true))
                );
                pushMouseButton(vol.cx, vol.cy, SDL_BUTTON_LEFT, false);
                EXPECT_EQ(
                    bridge.receive(),
                    std::optional<PanelCommand>(buttonCmd(kVolKnobId, false))
                );

                // Dragging a knob cancels the click press and emits a rotation.
                pushMouseButton(nav.cx, nav.cy, SDL_BUTTON_LEFT, true);
                EXPECT_EQ(
                    bridge.receive(),
                    std::optional<PanelCommand>(buttonCmd(kNavKnobId, true))
                );
                pushMouseMotion(nav.cx, nav.cy + kPixelsPerDetent);
                EXPECT_EQ(
                    bridge.receive(),
                    std::optional<PanelCommand>(buttonCmd(kNavKnobId, false))
                );
                EXPECT_EQ(
                    bridge.receive(),
                    std::optional<PanelCommand>(encoderCmd(kNavKnobId, 1))
                );
                pushMouseButton(
                    nav.cx, nav.cy + kPixelsPerDetent, SDL_BUTTON_LEFT, false
                );

                pushMouseButton(vol.cx, vol.cy, SDL_BUTTON_LEFT, true);
                EXPECT_EQ(
                    bridge.receive(),
                    std::optional<PanelCommand>(buttonCmd(kVolKnobId, true))
                );
                pushMouseMotion(vol.cx, vol.cy + kPixelsPerDetent);
                EXPECT_EQ(
                    bridge.receive(),
                    std::optional<PanelCommand>(buttonCmd(kVolKnobId, false))
                );
                EXPECT_EQ(
                    bridge.receive(),
                    std::optional<PanelCommand>(encoderCmd(kVolKnobId, -1))
                );
                pushMouseButton(
                    vol.cx, vol.cy + kPixelsPerDetent, SDL_BUTTON_LEFT, false
                );

                // Right click on VOL does nothing (next key arrives first).
                pushMouseButton(vol.cx, vol.cy, SDL_BUTTON_RIGHT, true);
                pushMouseButton(vol.cx, vol.cy, SDL_BUTTON_RIGHT, false);
                pushKey(SDLK_d, true);
                EXPECT_EQ(
                    bridge.receive(),
                    std::optional<PanelCommand>(encoderCmd(kVolKnobId, 1))
                );

                // Right click on NAV triggers a timed long press.
                const auto pressedAt = std::chrono::steady_clock::now();
                pushMouseButton(nav.cx, nav.cy, SDL_BUTTON_RIGHT, true);
                pushMouseButton(nav.cx, nav.cy, SDL_BUTTON_RIGHT, false);
                EXPECT_EQ(
                    bridge.receive(),
                    std::optional<PanelCommand>(buttonCmd(kNavKnobId, true))
                );
                EXPECT_EQ(
                    bridge.receive(),
                    std::optional<PanelCommand>(buttonCmd(kNavKnobId, false))
                );
                EXPECT_GE(std::chrono::steady_clock::now() - pressedAt, 700ms);

                pushQuit();
            }
        )
    );

    const int rc = runApp(
        {
            "client_front_panel_sim",
            "--port",
            std::to_string(bridge.port()),
            "--quit-after",
            kBackstopMs,
        }
    );
    driver.join();
    EXPECT_EQ(rc, 0);
}

TEST(
    DeckPanelAppTest,
    ScriptedVolKnobPressPressesAndReleasesVol
)
{
    const ScopedSdlDrivers env;
    FakeBridge             bridge;
    ASSERT_TRUE(bridge.isListening());

    ScopedThread driver(
        std::thread(
            [&bridge]
            {
                if (!bridge.accept())
                {
                    EXPECT_TRUE(false) << "Bridge accept failed";
                    return;
                }
                EXPECT_TRUE(waitUntil(
                    [] { return SDL_WasInit(SDL_INIT_VIDEO) != 0U; }, kStepLimit
                ));
                EXPECT_EQ(
                    bridge.receive(),
                    std::optional<PanelCommand>(buttonCmd(kVolKnobId, true))
                );
                EXPECT_EQ(
                    bridge.receive(),
                    std::optional<PanelCommand>(buttonCmd(kVolKnobId, false))
                );
                pushQuit();
            }
        )
    );

    const int rc = runApp(
        {
            "client_front_panel_sim",
            "--port",
            std::to_string(bridge.port()),
            "--press",
            "vol-knob@1500",
            "--quit-after",
            kBackstopMs,
        }
    );
    driver.join();
    EXPECT_EQ(rc, 0);
}

TEST(
    DeckPanelAppTest,
    ScriptedSnapshotCapturesReceivedFrameColor
)
{
    const ScopedSdlDrivers      env;
    const ScratchDir            scratch;
    FakeBridge                  bridge;
    const std::filesystem::path snapPath = scratch.path() / "panel_snap.bmp";
    ASSERT_FALSE(scratch.path().empty());
    ASSERT_TRUE(bridge.isListening());

    ScopedThread driver(
        std::thread(
            [&bridge, &snapPath]
            {
                if (!bridge.accept())
                {
                    EXPECT_TRUE(false) << "Bridge accept failed";
                    return;
                }
                EXPECT_TRUE(waitUntil(
                    [] { return SDL_WasInit(SDL_INIT_VIDEO) != 0U; }, kStepLimit
                ));
                EXPECT_TRUE(bridge.sendFrame(true, 100U, kRgb565Green));
                EXPECT_TRUE(waitUntil(
                    [&snapPath] { return std::filesystem::exists(snapPath); },
                    kStepLimit
                ));
                pushQuit();
            }
        )
    );

    const int rc = runApp(
        {
            "client_front_panel_sim",
            "--port",
            std::to_string(bridge.port()),
            "--snapshot",
            snapPath.string() + "@1500",
            "--quit-after",
            kBackstopMs,
        }
    );
    driver.join();
    EXPECT_EQ(rc, 0);

    const auto img = loadBmpImage(snapPath);
    ASSERT_TRUE(img.has_value());
    const PanelLayout layout = makeDeckLayout(false);
    EXPECT_EQ(img->width, layout.windowW);
    EXPECT_EQ(img->height, layout.windowH);
    const int lcdMidX = layout.lcd.x + (layout.lcd.w / 2);
    const int lcdMidY = layout.lcd.y + (layout.lcd.h / 2);
    EXPECT_EQ(img->pixel(lcdMidX, lcdMidY), 0x00FF00U);
}

TEST(
    DeckPanelAppTest,
    F12WritesLcdCaptureBmpWithFramePixels
)
{
    const ScopedSdlDrivers      env;
    const ScratchDir            scratch;
    FakeBridge                  bridge;
    const std::filesystem::path capPath =
        scratch.path() / "vmxdeck_lcd_capture.bmp";
    ASSERT_FALSE(scratch.path().empty());
    ASSERT_TRUE(bridge.isListening());

    ScopedThread driver(
        std::thread(
            [&bridge, &capPath]
            {
                if (!acceptAndHandshake(bridge))
                {
                    EXPECT_TRUE(false) << "Bridge handshake failed";
                    pushQuit();
                    return;
                }
                EXPECT_TRUE(bridge.sendFrame(true, 100U, kRgb565Blue));

                // Repeat F12 until the received frame has been decoded into the
                // client snapshot; the trailing RIGHT key confirms F12 finished.
                const auto deadline =
                    std::chrono::steady_clock::now() + kStepLimit;
                const PanelCommand sentinel  = encoderCmd(kVolKnobId, 1);
                bool               bCaptured = false;
                while (std::chrono::steady_clock::now() < deadline)
                {
                    pushKey(SDLK_F12, true);
                    pushKey(SDLK_F12, false);
                    pushKey(SDLK_RIGHT, true);
                    pushKey(SDLK_RIGHT, false);
                    const auto cmd = bridge.receive();
                    if (!cmd.has_value() || (*cmd != sentinel))
                    {
                        break;
                    }
                    if (fileTailHasNonZeroByte(capPath))
                    {
                        bCaptured = true;
                        break;
                    }
                }
                EXPECT_TRUE(bCaptured);
                pushQuit();
            }
        )
    );

    const int rc = runApp(
        {
            "client_front_panel_sim",
            "--port",
            std::to_string(bridge.port()),
            "--quit-after",
            kBackstopMs,
        }
    );
    driver.join();
    EXPECT_EQ(rc, 0);

    const auto img = loadBmpImage(capPath);
    ASSERT_TRUE(img.has_value());
    EXPECT_EQ(img->width, static_cast<int>(kLcdWidth));
    EXPECT_EQ(img->height, static_cast<int>(kLcdHeight));
    EXPECT_EQ(img->pixel(0, 0), 0x0000FFU);
    EXPECT_EQ(img->pixel(img->width / 2, img->height / 2), 0x0000FFU);
    EXPECT_EQ(img->pixel(img->width - 1, img->height - 1), 0x0000FFU);
}

TEST(
    DeckPanelAppTest,
    SidebarCaptionAndUnconnectedUsbControlsDoNotCrash
)
{
    const ScopedSdlDrivers      env;
    const ScratchDir            scratch;
    FakeBridge                  bridge;
    const uint16_t              deadUsbPort = pickUnusedPort();
    const std::filesystem::path snapPath = scratch.path() / "sidebar_snap.bmp";
    const PanelLayout           layout   = makeDeckLayout(true);
    ASSERT_FALSE(scratch.path().empty());
    ASSERT_TRUE(bridge.isListening());
    ASSERT_NE(deadUsbPort, 0U);

    ScopedThread driver(
        std::thread(
            [&bridge, &snapPath, &layout]
            {
                if (!acceptAndHandshake(bridge))
                {
                    EXPECT_TRUE(false) << "Bridge handshake failed";
                    pushQuit();
                    return;
                }

                // Click in the sidebar and press H while no USB host listens.
                pushMouseButton(
                    layout.sidebar.x + 20, layout.sidebar.y + 40,
                    SDL_BUTTON_LEFT, true
                );
                pushMouseButton(
                    layout.sidebar.x + 20, layout.sidebar.y + 40,
                    SDL_BUTTON_LEFT, false
                );
                pushKey(SDLK_h, true);
                pushKey(SDLK_h, false);
                pushKey(SDLK_RIGHT, true);
                EXPECT_EQ(
                    bridge.receive(),
                    std::optional<PanelCommand>(encoderCmd(kVolKnobId, 1))
                );
                EXPECT_TRUE(waitUntil(
                    [&snapPath] { return std::filesystem::exists(snapPath); },
                    kStepLimit
                ));
                pushQuit();
            }
        )
    );

    const int rc = runApp(
        {
            "client_front_panel_sim",
            "--port",
            std::to_string(bridge.port()),
            "--usb-port",
            std::to_string(deadUsbPort),
            "--caption",
            "HELLO TOUR@0",
            "--snapshot",
            snapPath.string() + "@1500",
            "--quit-after",
            kBackstopMs,
        }
    );
    driver.join();
    EXPECT_EQ(rc, 0);

    const auto img = loadBmpImage(snapPath);
    ASSERT_TRUE(img.has_value());
    EXPECT_EQ(img->width, layout.windowW);
    EXPECT_EQ(img->height, layout.windowH);

    const int captionTop = layout.windowH - 72;
    int       tourYellow = 0;
    int       whiteText  = 0;
    for (int y = captionTop; y < layout.windowH; ++y)
    {
        for (int x = layout.sidebar.x; x < layout.windowW; ++x)
        {
            const uint32_t px = img->pixel(x, y);
            if (px == kPressedRingRgb)
            {
                ++tourYellow;
            }
            else if (px == kWhiteRgb)
            {
                ++whiteText;
            }
        }
    }
    EXPECT_GT(tourYellow, 0);
    EXPECT_GT(whiteText, 0);
}
