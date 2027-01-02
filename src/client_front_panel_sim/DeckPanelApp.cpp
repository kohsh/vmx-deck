/**
 * @file DeckPanelApp.cpp
 * @brief Interactive SDL2 application wiring VMX Deck's panel spec onto Embr's
 *        `embr::sim_panel` and `embr::boot_bench` digital twins.
 */

/* ==== Application Includes ================================================ */
#include "DeckPanelApp.h"

#include "DeckPanelRenderer.h"
#include "SdlDraw.h"

/* ==== Library Includes ==================================================== */
#include <SDL.h>
#include <embr/boot/bench/BenchHost.h>
#include <embr/sim/panel/KnobController.h>
#include <embr/sim/panel/PanelCli.h>
#include <embr/sim/panel/PanelLayout.h>
#include <embr/sim/panel/RenodeBridgeClient.h>
#include <vmxdeck/client_front_panel_sim/DeckPanelSpec.h>

/* ==== Standard Library Includes =========================================== */
#include <cstdint>
#include <cstdio>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace vmxdeck::client_front_panel_sim::detail
{

namespace
{

class DeckPanelSession
{
  public:
    DeckPanelSession(
        embr::sim::PanelSimOptions opts,
        embr::sim::PanelLayout     layout
    )
    : m_opts(std::move(opts)), m_layout(std::move(layout)),
      m_renderer(m_layout),
      m_client(m_opts.host, m_opts.port, kLcdWidth, kLcdHeight),
      m_knobs(makeDeckKnobs(m_layout))
    {
        if (m_opts.usbPort != 0U)
        {
            m_pBenchHost = std::make_unique<embr::boot::BenchHost>(
                makeDeckBenchConfig(m_opts, m_layout)
            );
        }
    }

    int run()
    {
        if (SDL_Init(SDL_INIT_VIDEO) != 0)
        {
            std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
            return 1;
        }
        // SDL falls back to this driver by itself, which shows nothing.
        const char *pDriver = SDL_GetCurrentVideoDriver();
        if ((SDL_getenv("SDL_VIDEODRIVER") == nullptr) &&
            (pDriver != nullptr) && (SDL_strcmp(pDriver, "offscreen") == 0))
        {
            std::fprintf(
                stderr,
                "No display to show the panel on. Run it on a desktop, "
                "or set SDL_VIDEODRIVER=dummy to run without a window.\n"
            );
            SDL_Quit();
            return 1;
        }
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");

        SDL_Window *pWindow = SDL_CreateWindow(
            "VMX Deck - STM32F411CE Virtual Front Panel (Renode)",
            SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, m_layout.windowW,
            m_layout.windowH, SDL_WINDOW_SHOWN
        );
        if (pWindow == nullptr)
        {
            std::fprintf(
                stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError()
            );
            SDL_Quit();
            return 1;
        }

        SDL_Renderer *pSdlRenderer = SDL_CreateRenderer(
            pWindow, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC
        );
        if (pSdlRenderer == nullptr)
        {
            pSdlRenderer =
                SDL_CreateRenderer(pWindow, -1, SDL_RENDERER_SOFTWARE);
        }
        if (pSdlRenderer == nullptr)
        {
            std::fprintf(
                stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError()
            );
            SDL_DestroyWindow(pWindow);
            SDL_Quit();
            return 1;
        }
        SDL_SetRenderDrawBlendMode(pSdlRenderer, SDL_BLENDMODE_BLEND);

        SDL_RendererInfo rendererInfo{};
        const bool       bVsync =
            (SDL_GetRendererInfo(pSdlRenderer, &rendererInfo) == 0) &&
            ((rendererInfo.flags & SDL_RENDERER_PRESENTVSYNC) != 0U);

        SDL_Texture *pLcdTex = SDL_CreateTexture(
            pSdlRenderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING,
            static_cast<int>(kLcdWidth), static_cast<int>(kLcdHeight)
        );
        if (pLcdTex == nullptr)
        {
            std::fprintf(
                stderr, "SDL_CreateTexture failed: %s\n", SDL_GetError()
            );
            SDL_DestroyRenderer(pSdlRenderer);
            SDL_DestroyWindow(pWindow);
            SDL_Quit();
            return 1;
        }

        m_client.start();
        if (m_pBenchHost != nullptr)
        {
            m_pBenchHost->start();
        }

        const uint32_t startMs = SDL_GetTicks();
        while (!m_bQuit)
        {
            const uint32_t           nowMs = SDL_GetTicks();
            std::vector<std::string> snapshotsDue;
            processDueSteps(nowMs - startMs, nowMs, snapshotsDue);
            m_client.sendCommands(m_knobs.tick(nowMs));
            if (m_pBenchHost != nullptr)
            {
                applyBenchCommands(m_pBenchHost->tick(nowMs));
            }

            SDL_Event ev;
            while (SDL_PollEvent(&ev) != 0)
            {
                handleEvent(ev, nowMs);
            }

            if (m_client.consumeFrame(m_snap))
            {
                SDL_UpdateTexture(
                    pLcdTex, nullptr, m_snap.framebuffer.data(),
                    static_cast<int>(kLcdWidth) * 2
                );
            }

            const std::vector<embr::boot::SidebarWidget> widgets =
                (m_pBenchHost != nullptr)
                    ? m_pBenchHost->widgets()
                    : std::vector<embr::boot::SidebarWidget>{};
            m_renderer.render(
                pSdlRenderer, pLcdTex, m_snap, m_knobs, widgets, m_caption
            );
            for (const std::string &path : snapshotsDue)
            {
                saveWindowBmp(pSdlRenderer, path);
            }
            SDL_RenderPresent(pSdlRenderer);
            if (!bVsync)
            {
                SDL_Delay(16);
            }
        }

        if (m_pBenchHost != nullptr)
        {
            m_pBenchHost->stop();
            m_pBenchHost.reset();
        }
        m_client.stop();
        SDL_DestroyTexture(pLcdTex);
        SDL_DestroyRenderer(pSdlRenderer);
        SDL_DestroyWindow(pWindow);
        SDL_Quit();
        return 0;
    }

  private:
    void applyBenchCommands(
        std::span<const embr::sim::PanelCommand> cmds
    )
    {
        for (const embr::sim::PanelCommand &cmd : cmds)
        {
            if (cmd.kind == embr::sim::PanelCommand::Kind::Button)
            {
                m_client.sendCommands(
                    m_knobs.setButton(cmd.id, cmd.value != 0)
                );
            }
            else
            {
                (void)m_client.sendCommand(cmd);
            }
        }
    }

    void processDueSteps(
        uint32_t                  elapsedMs,
        uint32_t                  nowMs,
        std::vector<std::string> &snapshotsDue
    )
    {
        for (const embr::sim::TimedStep &step :
             embr::sim::takeDueSteps(m_opts.steps, elapsedMs))
        {
            switch (step.kind)
            {
                case embr::sim::TimedStep::Kind::Quit: m_bQuit = true; break;
                case embr::sim::TimedStep::Kind::Snapshot:
                    snapshotsDue.push_back(step.value);
                    break;
                case embr::sim::TimedStep::Kind::Caption:
                    m_caption = step.value;
                    break;
                case embr::sim::TimedStep::Kind::Press:
                    if (step.value == kVolPressActionName)
                    {
                        m_client.sendCommands(m_knobs.triggerLongPress(
                            kVolKnobId, nowMs, kVolPressMs
                        ));
                    }
                    else if (m_pBenchHost != nullptr)
                    {
                        applyBenchCommands(m_pBenchHost->execute(
                            parseDeckSidebarAction(step.value), nowMs
                        ));
                    }
                    break;
            }
        }
    }

    void handleKeyDown(
        const SDL_KeyboardEvent &keyEv,
        uint32_t                 nowMs
    )
    {
        const SDL_Keycode sym = keyEv.keysym.sym;
        if (keyEv.repeat != 0U &&
            (sym == SDLK_m || sym == SDLK_SPACE || sym == SDLK_TAB ||
             sym == SDLK_RETURN || sym == SDLK_l || sym == SDLK_h))
        {
            return;
        }

        switch (sym)
        {
            case SDLK_ESCAPE:
            case SDLK_q: m_bQuit = true; break;
            case SDLK_UP:
            case SDLK_w:
                m_client.sendCommands(m_knobs.rotateEncoder(kNavKnobId, -1));
                break;
            case SDLK_DOWN:
            case SDLK_s:
                m_client.sendCommands(m_knobs.rotateEncoder(kNavKnobId, 1));
                break;
            case SDLK_LEFT:
            case SDLK_a:
                m_client.sendCommands(m_knobs.rotateEncoder(kVolKnobId, -1));
                break;
            case SDLK_RIGHT:
            case SDLK_d:
                m_client.sendCommands(m_knobs.rotateEncoder(kVolKnobId, 1));
                break;
            case SDLK_m:
            case SDLK_SPACE:
                m_client.sendCommands(m_knobs.setButton(kVolKnobId, true));
                break;
            case SDLK_TAB:
            case SDLK_RETURN:
                m_client.sendCommands(m_knobs.setButton(kNavKnobId, true));
                break;
            case SDLK_l:
                m_client.sendCommands(
                    m_knobs.triggerLongPress(kNavKnobId, nowMs)
                );
                break;
            case SDLK_h:
                if (m_pBenchHost != nullptr)
                {
                    m_pBenchHost->toggleSleep();
                }
                break;
            case SDLK_F12:
            {
                const embr::sim::PanelSnapshot cur = m_client.snapshot();
                saveFramebufferBmp(
                    cur.framebuffer, static_cast<int>(kLcdWidth),
                    static_cast<int>(kLcdHeight), "vmxdeck_lcd_capture.bmp"
                );
                break;
            }
            default: break;
        }
    }

    void handleKeyUp(
        const SDL_KeyboardEvent &keyEv
    )
    {
        const SDL_Keycode sym = keyEv.keysym.sym;
        if (sym == SDLK_m || sym == SDLK_SPACE)
        {
            m_client.sendCommands(m_knobs.setButton(kVolKnobId, false));
        }
        else if (sym == SDLK_TAB || sym == SDLK_RETURN)
        {
            m_client.sendCommands(m_knobs.setButton(kNavKnobId, false));
        }
    }

    void handleEvent(
        const SDL_Event &ev,
        uint32_t         nowMs
    )
    {
        switch (ev.type)
        {
            case SDL_QUIT: m_bQuit = true; break;
            case SDL_KEYDOWN: handleKeyDown(ev.key, nowMs); break;
            case SDL_KEYUP: handleKeyUp(ev.key); break;
            case SDL_MOUSEWHEEL:
            {
                int mx = 0;
                int my = 0;
                SDL_GetMouseState(&mx, &my);
                m_client.sendCommands(m_knobs.onMouseWheel(mx, my, ev.wheel.y));
                break;
            }
            case SDL_MOUSEBUTTONDOWN:
                if (m_pBenchHost != nullptr &&
                    ev.button.button == SDL_BUTTON_LEFT &&
                    ev.button.x >= m_layout.deckW)
                {
                    applyBenchCommands(m_pBenchHost->handleClick(
                        ev.button.x, ev.button.y, nowMs
                    ));
                    break;
                }
                m_client.sendCommands(m_knobs.onMouseDown(
                    ev.button.x, ev.button.y,
                    ev.button.button == SDL_BUTTON_LEFT,
                    ev.button.button == SDL_BUTTON_RIGHT, nowMs
                ));
                break;
            case SDL_MOUSEMOTION:
                m_client.sendCommands(m_knobs.onMouseMove(ev.motion.y));
                break;
            case SDL_MOUSEBUTTONUP:
                m_client.sendCommands(
                    m_knobs.onMouseUp(ev.button.button == SDL_BUTTON_LEFT)
                );
                break;
            default: break;
        }
    }

    embr::sim::PanelSimOptions             m_opts;
    embr::sim::PanelLayout                 m_layout;
    DeckPanelRenderer                      m_renderer;
    embr::sim::RenodeBridgeClient          m_client;
    embr::sim::KnobController              m_knobs;
    std::unique_ptr<embr::boot::BenchHost> m_pBenchHost;
    embr::sim::PanelSnapshot               m_snap;
    std::string                            m_caption;
    bool                                   m_bQuit = false;
};

} // namespace

int
runDeckPanelApp
(
    int                argc,
    const char *const *ppArgv
)
{
    embr::sim::PanelSimOptions opts;
    std::string                error;
    if (!embr::sim::parsePanelSimOptions(argc, ppArgv, opts, error) ||
        !validateDeckSteps(opts.steps, error))
    {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    const embr::sim::PanelLayout layout = makeDeckLayout(opts.usbPort != 0U);
    DeckPanelSession             session(std::move(opts), layout);
    return session.run();
}

} // namespace vmxdeck::client_front_panel_sim::detail
