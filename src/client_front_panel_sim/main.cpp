/**
 * @file client_front_panel_sim/main.cpp
 * @brief Interactive SDL2 Virtual Front-Panel GUI for Renode full-ELF
 * STM32F411CE emulation.
 * @ingroup vmxdeck_client_front_panel_sim
 *
 * Thin SDL2 presentation shell backed by @ref
 * vmxdeck::client_front_panel_sim::RenodeBridgeClient and @ref
 * vmxdeck::client_front_panel_sim::FrontPanelInputController. Displays the live
 * board-sized RGB565 ST7789VW LCD framebuffer (see @ref
 * vmxdeck::client_front_panel_sim::computePanelLayout) with simulated TIM2 PWM
 * backlight dimming and PC13 LED state, and injects interactive rotary encoder
 * detents and pushbutton press/release events back into the emulated STM32.
 *
 * When the emulator runs the deck on USB-C (`--usb-port`), a sidebar beside
 * the deck holds the computer's controls (@ref
 * vmxdeck::client_front_panel_sim::HostSidebar): sleep and wake, the serial
 * port, the 1200-baud touch, the board's reset and power (through @ref
 * vmxdeck::client_front_panel_sim::UsbHostLink), and the bootloader's info and
 * firmware updates with faults injected on the way (through @ref
 * vmxdeck::client_front_panel_sim::FirmwareBench, on the data port).
 */

/* ==== Library Includes ==================================================== */
#include <SDL.h>
#include <vmxdeck/client_front_panel_sim/FirmwareBench.h>
#include <vmxdeck/client_front_panel_sim/HostSidebar.h>
#include <vmxdeck/client_front_panel_sim/KnobController.h>
#include <vmxdeck/client_front_panel_sim/PanelProtocol.h>
#include <vmxdeck/client_front_panel_sim/RenodeBridgeClient.h>
#include <vmxdeck/client_front_panel_sim/UsbHostLink.h>

/* ==== Standard Library Includes =========================================== */
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

/* ==== Internal Types ====================================================== */

namespace
{

using vmxdeck::client_front_panel_sim::backlightOverlayAlpha;
using vmxdeck::client_front_panel_sim::BenchState;
using vmxdeck::client_front_panel_sim::computePanelLayout;
using vmxdeck::client_front_panel_sim::FirmwareBench;
using vmxdeck::client_front_panel_sim::FrontPanelInputController;
using vmxdeck::client_front_panel_sim::HostSidebar;
using vmxdeck::client_front_panel_sim::kLcdHeight;
using vmxdeck::client_front_panel_sim::kLcdWidth;
using vmxdeck::client_front_panel_sim::KnobWidget;
using vmxdeck::client_front_panel_sim::PanelCommand;
using vmxdeck::client_front_panel_sim::PanelLayout;
using vmxdeck::client_front_panel_sim::PanelSnapshot;
using vmxdeck::client_front_panel_sim::RenodeBridgeClient;
using vmxdeck::client_front_panel_sim::SidebarAction;
using vmxdeck::client_front_panel_sim::SidebarTone;
using vmxdeck::client_front_panel_sim::SidebarWidget;
using vmxdeck::client_front_panel_sim::SidebarWidgetKind;
using vmxdeck::client_front_panel_sim::UsbHostCommand;
using vmxdeck::client_front_panel_sim::UsbHostLink;
using vmxdeck::client_front_panel_sim::UsbHostState;

constexpr int kLcdW = static_cast<int>(kLcdWidth);
constexpr int kLcdH = static_cast<int>(kLcdHeight);

/// The VOL knob's button, which the bootloader reads at reset (PB3).
constexpr uint8_t kVolButton = 2U;

/// How long RESET+VOL holds the knob: the bootloader wants 1 s of it, in
/// emulated time, which runs slower than real time.
constexpr uint32_t kVolPressMs = 300U; ///< A scripted press of the VOL knob.
constexpr uint32_t kHoldKnobMs = 8000U;

/// The computer's side: present when the deck is on USB-C.
struct Host
{
    UsbHostLink                       *pUsb     = nullptr;
    FirmwareBench                     *pBench   = nullptr;
    HostSidebar                       *pSidebar = nullptr;
    std::vector<std::filesystem::path> packages;
    uint32_t                           releaseKnobAtMs = 0U; ///< 0: not held.
    std::string                        caption; ///< A scripted run's narration.
};

/// Set before the first layout(): the window has room for the sidebar.
bool bHostSidebarOn = false;

/// Something to do at a time after start (`--press`, `--snapshot`, `--quit-after`).
struct TimedStep
{
    uint32_t      atMs   = 0U;
    SidebarAction action = SidebarAction::None; ///< A button to press.
    std::string   path;              ///< Or a window snapshot to save.
    bool          bQuit     = false; ///< Or time to quit.
    bool          bVolPress = false; ///< Or a press of the VOL knob.
    std::string   caption;           ///< Or narration to show.
    bool          bCaption = false;  ///< (The caption may be empty: clear.)
};

/// The command line.
struct Options
{
    std::string            host        = "127.0.0.1";
    uint16_t               port        = 9100U;
    uint16_t               usbPort     = 0U; ///< USB host commands; 0: no USB.
    uint16_t               usbDataPort = 0U; ///< Its data; 0: usbPort - 1.
    std::filesystem::path  packageDir;
    std::vector<TimedStep> steps;
};

} // namespace

/* ==== Forward Declarations ================================================ */

namespace
{

const PanelLayout &layout();
int                deckRight();
uint16_t           parsePortArg(const char *pArg, uint16_t fallback);
void               dispatchCommands(
    RenodeBridgeClient              &client,
    const std::vector<PanelCommand> &cmds
);
const uint8_t *font5x7Glyph(char ch);

void drawTextSdl(
    SDL_Renderer *pRenderer,
    int           x,
    int           y,
    const char   *pText,
    int           scale,
    SDL_Color     col
);
void
drawFilledCircle(SDL_Renderer *pRenderer, int cx, int cy, int r, SDL_Color col);
void drawCircleOutline(
    SDL_Renderer *pRenderer,
    int           cx,
    int           cy,
    int           r,
    SDL_Color     col
);
void
drawKnob(SDL_Renderer *pRenderer, const KnobWidget &knob, SDL_Color accent);
void saveScreenshotBmp(const std::vector<uint16_t> &fb, const char *pPath);
void toggleHostSleep(UsbHostLink *pUsbHost);
bool parseTimedArg(const char *pArg, std::string &what, uint32_t &atMs);
bool parseTimedStep(const char *pFlag, const char *pArg, TimedStep &step);
bool parseOptions(int argc, const char *const *ppArgv, Options &opts);
void setUpHostSide(
    const Options                  &opts,
    Host                           &hostSide,
    std::unique_ptr<UsbHostLink>   &pUsbHost,
    std::unique_ptr<FirmwareBench> &pBench,
    std::unique_ptr<HostSidebar>   &pSidebar
);
bool runDueSteps(
    std::vector<TimedStep>    &steps,
    uint32_t                   elapsedMs,
    Host                      &hostSide,
    RenodeBridgeClient        &client,
    FrontPanelInputController &controls,
    std::vector<std::string>  &snapshotsDue
);
void saveWindowBmp(SDL_Renderer *pRenderer, const std::string &path);
void drawSidebar(SDL_Renderer *pRenderer, const Host &host);
void drawCaption(SDL_Renderer *pRenderer, const std::string &caption);
void runSidebarAction(
    SidebarAction              action,
    Host                      &host,
    RenodeBridgeClient        &client,
    FrontPanelInputController &controls
);
void handleKeyDown(
    const SDL_KeyboardEvent   &keyEv,
    RenodeBridgeClient        &client,
    FrontPanelInputController &controls,
    UsbHostLink               *pUsbHost,
    bool                      &bQuit
);
void handleKeyUp(
    const SDL_KeyboardEvent   &keyEv,
    RenodeBridgeClient        &client,
    FrontPanelInputController &controls
);
void handleSdlEvent(
    const SDL_Event           &ev,
    RenodeBridgeClient        &client,
    FrontPanelInputController &controls,
    Host                      &host,
    bool                      &bQuit
);
void renderFrame(
    SDL_Renderer                    *pRenderer,
    SDL_Texture                     *pLcdTex,
    const PanelSnapshot             &snap,
    const FrontPanelInputController &controls,
    const Host                      &host
);
int runApp(int argc, const char *const *ppArgv);

} // namespace

/* ==== Public Function Implementations ===================================== */

int
main
(
    int    argc,
    char **argv // NOLINT(misc-const-correctness)
)
{
    try
    {
        return runApp(argc, argv);
    }
    catch (const std::exception &ex)
    {
        std::fprintf(stderr, "Fatal error: %s\n", ex.what());
        return 1;
    }
    catch (...)
    {
        std::fprintf(stderr, "Fatal unknown error\n");
        return 1;
    }
}

/* ==== Static Function Implementations ===================================== */

namespace
{

/// Enclosure geometry for the board's panel size.
const PanelLayout &
layout()
{
    static const PanelLayout kLayout =
        computePanelLayout(kLcdWidth, kLcdHeight, bHostSidebarOn);
    return kLayout;
}

/// The right edge of the deck (the window's, without the sidebar).
int
deckRight()
{
    const PanelLayout &lay = layout();
    return (lay.hostSidebar.w > 0) ? lay.hostSidebar.x - 10 : lay.windowW;
}

uint16_t
parsePortArg
(
    const char *pArg,
    uint16_t    fallback
)
{
    if (pArg == nullptr || *pArg == '\0')
    {
        return fallback;
    }
    char      *pEnd = nullptr;
    const long val  = std::strtol(pArg, &pEnd, 10);
    if (pEnd == pArg || *pEnd != '\0' || val < 0 || val > 65535)
    {
        return fallback;
    }
    return static_cast<uint16_t>(val);
}

void
dispatchCommands
(
    RenodeBridgeClient              &client,
    const std::vector<PanelCommand> &cmds
)
{
    for (const auto &cmd : cmds)
    {
        (void)client.sendCommand(cmd);
    }
}

const uint8_t *
font5x7Glyph
(
    char ch
)
{
    static constexpr uint8_t kFont5x7[95][5] = {
        {0x00U, 0x00U, 0x00U, 0x00U, 0x00U}, // ' '
        {0x00U, 0x00U, 0x5FU, 0x00U, 0x00U}, // '!'
        {0x00U, 0x07U, 0x00U, 0x07U, 0x00U}, // '"'
        {0x14U, 0x7FU, 0x14U, 0x7FU, 0x14U}, // '#'
        {0x24U, 0x2AU, 0x7FU, 0x2AU, 0x12U}, // '$'
        {0x23U, 0x13U, 0x08U, 0x64U, 0x62U}, // '%'
        {0x36U, 0x49U, 0x55U, 0x22U, 0x50U}, // '&'
        {0x00U, 0x05U, 0x03U, 0x00U, 0x00U}, // '\''
        {0x00U, 0x1CU, 0x22U, 0x41U, 0x00U}, // '('
        {0x00U, 0x41U, 0x22U, 0x1CU, 0x00U}, // ')'
        {0x14U, 0x08U, 0x3EU, 0x08U, 0x14U}, // '*'
        {0x08U, 0x08U, 0x3EU, 0x08U, 0x08U}, // '+'
        {0x00U, 0x50U, 0x30U, 0x00U, 0x00U}, // ','
        {0x08U, 0x08U, 0x08U, 0x08U, 0x08U}, // '-'
        {0x00U, 0x60U, 0x60U, 0x00U, 0x00U}, // '.'
        {0x20U, 0x10U, 0x08U, 0x04U, 0x02U}, // '/'
        {0x3EU, 0x51U, 0x49U, 0x45U, 0x3EU}, // '0'
        {0x00U, 0x42U, 0x7FU, 0x40U, 0x00U}, // '1'
        {0x42U, 0x61U, 0x51U, 0x49U, 0x46U}, // '2'
        {0x21U, 0x41U, 0x45U, 0x4BU, 0x31U}, // '3'
        {0x18U, 0x14U, 0x12U, 0x7FU, 0x10U}, // '4'
        {0x27U, 0x45U, 0x45U, 0x45U, 0x39U}, // '5'
        {0x3CU, 0x4AU, 0x49U, 0x49U, 0x30U}, // '6'
        {0x01U, 0x71U, 0x09U, 0x05U, 0x03U}, // '7'
        {0x36U, 0x49U, 0x49U, 0x49U, 0x36U}, // '8'
        {0x06U, 0x49U, 0x49U, 0x29U, 0x1EU}, // '9'
        {0x00U, 0x36U, 0x36U, 0x00U, 0x00U}, // ':'
        {0x00U, 0x56U, 0x36U, 0x00U, 0x00U}, // ';'
        {0x08U, 0x14U, 0x22U, 0x41U, 0x00U}, // '<'
        {0x14U, 0x14U, 0x14U, 0x14U, 0x14U}, // '='
        {0x00U, 0x41U, 0x22U, 0x14U, 0x08U}, // '>'
        {0x02U, 0x01U, 0x51U, 0x09U, 0x06U}, // '?'
        {0x32U, 0x49U, 0x79U, 0x41U, 0x3EU}, // '@'
        {0x7EU, 0x11U, 0x11U, 0x11U, 0x7EU}, // 'A'
        {0x7FU, 0x49U, 0x49U, 0x49U, 0x36U}, // 'B'
        {0x3EU, 0x41U, 0x41U, 0x41U, 0x22U}, // 'C'
        {0x7FU, 0x41U, 0x41U, 0x22U, 0x1CU}, // 'D'
        {0x7FU, 0x49U, 0x49U, 0x49U, 0x41U}, // 'E'
        {0x7FU, 0x09U, 0x09U, 0x09U, 0x01U}, // 'F'
        {0x3EU, 0x41U, 0x49U, 0x49U, 0x7AU}, // 'G'
        {0x7FU, 0x08U, 0x08U, 0x08U, 0x7FU}, // 'H'
        {0x00U, 0x41U, 0x7FU, 0x41U, 0x00U}, // 'I'
        {0x20U, 0x40U, 0x41U, 0x3FU, 0x01U}, // 'J'
        {0x7FU, 0x08U, 0x14U, 0x22U, 0x41U}, // 'K'
        {0x7FU, 0x40U, 0x40U, 0x40U, 0x40U}, // 'L'
        {0x7FU, 0x02U, 0x0CU, 0x02U, 0x7FU}, // 'M'
        {0x7FU, 0x04U, 0x08U, 0x10U, 0x7FU}, // 'N'
        {0x3EU, 0x41U, 0x41U, 0x41U, 0x3EU}, // 'O'
        {0x7FU, 0x09U, 0x09U, 0x09U, 0x06U}, // 'P'
        {0x3EU, 0x41U, 0x51U, 0x21U, 0x5EU}, // 'Q'
        {0x7FU, 0x09U, 0x19U, 0x29U, 0x46U}, // 'R'
        {0x46U, 0x49U, 0x49U, 0x49U, 0x31U}, // 'S'
        {0x01U, 0x01U, 0x7FU, 0x01U, 0x01U}, // 'T'
        {0x3FU, 0x40U, 0x40U, 0x40U, 0x3FU}, // 'U'
        {0x1FU, 0x20U, 0x40U, 0x20U, 0x1FU}, // 'V'
        {0x3FU, 0x40U, 0x38U, 0x40U, 0x3FU}, // 'W'
        {0x63U, 0x14U, 0x08U, 0x14U, 0x63U}, // 'X'
        {0x07U, 0x08U, 0x70U, 0x08U, 0x07U}, // 'Y'
        {0x61U, 0x51U, 0x49U, 0x45U, 0x43U}, // 'Z'
        {0x00U, 0x7FU, 0x41U, 0x41U, 0x00U}, // '['
        {0x02U, 0x04U, 0x08U, 0x10U, 0x20U}, // '\\'
        {0x00U, 0x41U, 0x41U, 0x7FU, 0x00U}, // ']'
        {0x04U, 0x02U, 0x01U, 0x02U, 0x04U}, // '^'
        {0x40U, 0x40U, 0x40U, 0x40U, 0x40U}, // '_'
        {0x00U, 0x01U, 0x02U, 0x04U, 0x00U}, // '`'
        {0x20U, 0x54U, 0x54U, 0x54U, 0x78U}, // 'a'
        {0x7FU, 0x48U, 0x44U, 0x44U, 0x38U}, // 'b'
        {0x38U, 0x44U, 0x44U, 0x44U, 0x20U}, // 'c'
        {0x38U, 0x44U, 0x44U, 0x48U, 0x7FU}, // 'd'
        {0x38U, 0x54U, 0x54U, 0x54U, 0x18U}, // 'e'
        {0x08U, 0x7EU, 0x09U, 0x01U, 0x02U}, // 'f'
        {0x0CU, 0x52U, 0x52U, 0x52U, 0x3EU}, // 'g'
        {0x7FU, 0x08U, 0x04U, 0x04U, 0x78U}, // 'h'
        {0x00U, 0x44U, 0x7DU, 0x40U, 0x00U}, // 'i'
        {0x20U, 0x40U, 0x44U, 0x3DU, 0x00U}, // 'j'
        {0x7FU, 0x10U, 0x28U, 0x44U, 0x00U}, // 'k'
        {0x00U, 0x41U, 0x7FU, 0x40U, 0x00U}, // 'l'
        {0x7CU, 0x04U, 0x18U, 0x04U, 0x78U}, // 'm'
        {0x7CU, 0x08U, 0x04U, 0x04U, 0x78U}, // 'n'
        {0x38U, 0x44U, 0x44U, 0x44U, 0x38U}, // 'o'
        {0x7CU, 0x14U, 0x14U, 0x14U, 0x08U}, // 'p'
        {0x08U, 0x14U, 0x14U, 0x18U, 0x7CU}, // 'q'
        {0x7CU, 0x08U, 0x04U, 0x04U, 0x08U}, // 'r'
        {0x48U, 0x54U, 0x54U, 0x54U, 0x20U}, // 's'
        {0x04U, 0x3FU, 0x44U, 0x40U, 0x20U}, // 't'
        {0x3CU, 0x40U, 0x40U, 0x20U, 0x7CU}, // 'u'
        {0x1CU, 0x20U, 0x40U, 0x20U, 0x1CU}, // 'v'
        {0x3CU, 0x40U, 0x30U, 0x40U, 0x3CU}, // 'w'
        {0x44U, 0x28U, 0x10U, 0x28U, 0x44U}, // 'x'
        {0x0CU, 0x50U, 0x50U, 0x50U, 0x3CU}, // 'y'
        {0x44U, 0x64U, 0x54U, 0x4CU, 0x44U}, // 'z'
        {0x00U, 0x08U, 0x36U, 0x41U, 0x00U}, // '{'
        {0x00U, 0x00U, 0x7FU, 0x00U, 0x00U}, // '|'
        {0x00U, 0x41U, 0x36U, 0x08U, 0x00U}, // '}'
        {0x10U, 0x08U, 0x08U, 0x10U, 0x08U}, // '~'
    };
    const auto code = static_cast<uint8_t>(ch);
    if (code < 0x20U || code > 0x7EU)
    {
        return kFont5x7['?' - 0x20U];
    }
    return kFont5x7[code - 0x20U];
}

void
drawTextSdl
(
    SDL_Renderer *pRenderer,
    int           x,
    int           y,
    const char   *pText,
    int           scale,
    SDL_Color     col
)
{
    SDL_SetRenderDrawColor(pRenderer, col.r, col.g, col.b, col.a);
    int cx = x;
    for (const char *pCh = pText; *pCh != '\0'; ++pCh)
    {
        const uint8_t *pCols = font5x7Glyph(*pCh);
        for (int colIdx = 0; colIdx < 5; ++colIdx)
        {
            const uint8_t bits = pCols[colIdx];
            for (int rowIdx = 0; rowIdx < 7; ++rowIdx)
            {
                if ((bits & (1U << static_cast<unsigned>(rowIdx))) != 0U)
                {
                    const SDL_Rect px{
                        .x = cx + (colIdx * scale),
                        .y = y + (rowIdx * scale),
                        .w = scale,
                        .h = scale,
                    };
                    SDL_RenderFillRect(pRenderer, &px);
                }
            }
        }
        cx += 6 * scale;
    }
}

void
drawFilledCircle
(
    SDL_Renderer *pRenderer,
    int           cx,
    int           cy,
    int           r,
    SDL_Color     col
)
{
    SDL_SetRenderDrawColor(pRenderer, col.r, col.g, col.b, col.a);
    for (int dy = -r; dy <= r; ++dy)
    {
        const int dx = static_cast<int>(
            std::sqrt(static_cast<double>((r * r) - (dy * dy)))
        );
        SDL_RenderDrawLine(pRenderer, cx - dx, cy + dy, cx + dx, cy + dy);
    }
}

void
drawCircleOutline
(
    SDL_Renderer *pRenderer,
    int           cx,
    int           cy,
    int           r,
    SDL_Color     col
)
{
    SDL_SetRenderDrawColor(pRenderer, col.r, col.g, col.b, col.a);
    for (int deg = 0; deg < 360; ++deg)
    {
        const double rad = static_cast<double>(deg) * std::numbers::pi / 180.0;
        const int    px  = cx + static_cast<int>(std::round(std::cos(rad) * r));
        const int    py  = cy + static_cast<int>(std::round(std::sin(rad) * r));
        SDL_RenderDrawPoint(pRenderer, px, py);
    }
}

void
drawKnob
(
    SDL_Renderer     *pRenderer,
    const KnobWidget &knob,
    SDL_Color         accent
)
{
    const SDL_Color ringCol =
        knob.bPressed ? SDL_Color{.r = 250, .g = 204, .b = 21, .a = 255}
                      : accent;
    drawFilledCircle(
        pRenderer, knob.cx, knob.cy, knob.radius + 4,
        SDL_Color{.r = 30, .g = 41, .b = 59, .a = 255}
    );
    drawCircleOutline(pRenderer, knob.cx, knob.cy, knob.radius + 4, ringCol);
    drawCircleOutline(pRenderer, knob.cx, knob.cy, knob.radius + 3, ringCol);

    const SDL_Color capCol =
        knob.bPressed ? SDL_Color{.r = 51, .g = 65, .b = 85, .a = 255}
                      : SDL_Color{.r = 22, .g = 27, .b = 34, .a = 255};
    drawFilledCircle(pRenderer, knob.cx, knob.cy, knob.radius - 4, capCol);
    drawCircleOutline(
        pRenderer, knob.cx, knob.cy, knob.radius - 4,
        SDL_Color{.r = 71, .g = 85, .b = 105, .a = 255}
    );

    /* Radial notch line showing rotation angle. */
    const auto angle    = static_cast<double>(knob.angleRad);
    const auto outerRad = static_cast<double>(knob.radius - 9);
    const int  ix0 =
        knob.cx + static_cast<int>(std::round(std::cos(angle) * 10.0));
    const int iy0 =
        knob.cy + static_cast<int>(std::round(std::sin(angle) * 10.0));
    const int ix1 =
        knob.cx + static_cast<int>(std::round(std::cos(angle) * outerRad));
    const int iy1 =
        knob.cy + static_cast<int>(std::round(std::sin(angle) * outerRad));
    SDL_SetRenderDrawColor(pRenderer, ringCol.r, ringCol.g, ringCol.b, 255);
    for (int offset = -1; offset <= 1; ++offset)
    {
        SDL_RenderDrawLine(pRenderer, ix0 + offset, iy0, ix1 + offset, iy1);
        SDL_RenderDrawLine(pRenderer, ix0, iy0 + offset, ix1, iy1 + offset);
    }

    const int titleW = static_cast<int>(std::strlen(knob.pTitle)) * 12;
    drawTextSdl(
        pRenderer, knob.cx - (titleW / 2), knob.cy + knob.radius + 14,
        knob.pTitle, 2, SDL_Color{.r = 240, .g = 246, .b = 252, .a = 255}
    );

    const int subW = static_cast<int>(std::strlen(knob.pSubtitle)) * 6;
    drawTextSdl(
        pRenderer, knob.cx - (subW / 2), knob.cy + knob.radius + 34,
        knob.pSubtitle, 1, SDL_Color{.r = 139, .g = 148, .b = 158, .a = 255}
    );
}

void
saveScreenshotBmp
(
    const std::vector<uint16_t> &fb,
    const char                  *pPath
)
{
    SDL_Surface *pSurface = SDL_CreateRGBSurfaceWithFormatFrom(
        const_cast<uint16_t *>(fb.data()), kLcdW, kLcdH, 16, kLcdW * 2,
        SDL_PIXELFORMAT_RGB565
    );
    if (pSurface != nullptr)
    {
        if (SDL_SaveBMP(pSurface, pPath) == 0)
        {
            std::printf("Saved %dx%d screenshot to %s\n", kLcdW, kLcdH, pPath);
        }
        SDL_FreeSurface(pSurface);
    }
}

/// Splits `WHAT@MS`; false if it isn't one.
bool
parseTimedArg
(
    const char  *pArg,
    std::string &what,
    uint32_t    &atMs
)
{
    const std::string arg = pArg;
    const size_t      at  = arg.rfind('@');
    if (at == std::string::npos || at == 0U || at + 1U >= arg.size())
    {
        return false;
    }
    char               *pEnd = nullptr;
    const unsigned long ms   = std::strtoul(arg.c_str() + at + 1U, &pEnd, 10);
    if (pEnd == nullptr || *pEnd != '\0')
    {
        return false;
    }
    what = arg.substr(0U, at);
    atMs = static_cast<uint32_t>(ms);
    return true;
}

/// Saves what the window shows (before it is presented) as a BMP.
void
saveWindowBmp
(
    SDL_Renderer      *pRenderer,
    const std::string &path
)
{
    int w = 0;
    int h = 0;
    if (SDL_GetRendererOutputSize(pRenderer, &w, &h) != 0)
    {
        std::fprintf(stderr, "Window snapshot failed: %s\n", SDL_GetError());
        return;
    }
    SDL_Surface *pSurface =
        SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (pSurface == nullptr)
    {
        return;
    }
    if (SDL_RenderReadPixels(
            pRenderer, nullptr, SDL_PIXELFORMAT_ARGB8888, pSurface->pixels,
            pSurface->pitch
        ) == 0 &&
        SDL_SaveBMP(pSurface, path.c_str()) == 0)
    {
        std::printf("Saved %dx%d window snapshot to %s\n", w, h, path.c_str());
    }
    else
    {
        std::fprintf(stderr, "Window snapshot failed: %s\n", SDL_GetError());
    }
    SDL_FreeSurface(pSurface);
}

/// Puts the emulated computer to sleep, or wakes it (no-op without USB).
void
toggleHostSleep
(
    UsbHostLink *pUsbHost
)
{
    if (pUsbHost == nullptr)
    {
        return;
    }
    const UsbHostState usb = pUsbHost->state();
    if (usb.bConnected)
    {
        pUsbHost->requestSleep(!usb.bSuspended);
    }
}

SDL_Color
toneColor
(
    SidebarTone tone,
    bool        bEnabled
)
{
    if (!bEnabled)
    {
        return SDL_Color{.r = 71, .g = 85, .b = 105, .a = 255};
    }
    switch (tone)
    {
        case SidebarTone::Heading:
            return SDL_Color{.r = 56, .g = 189, .b = 248, .a = 255};
        case SidebarTone::Dim:
            return SDL_Color{.r = 139, .g = 148, .b = 158, .a = 255};
        case SidebarTone::Good:
            return SDL_Color{.r = 52, .g = 211, .b = 153, .a = 255};
        case SidebarTone::Bad:
            return SDL_Color{.r = 239, .g = 68, .b = 68, .a = 255};
        case SidebarTone::Warn:
            return SDL_Color{.r = 245, .g = 158, .b = 11, .a = 255};
        case SidebarTone::Plain: break;
    }
    return SDL_Color{.r = 240, .g = 246, .b = 252, .a = 255};
}

void
fillRect
(
    SDL_Renderer   *pRenderer,
    const SDL_Rect &rect,
    SDL_Color       col
)
{
    SDL_SetRenderDrawColor(pRenderer, col.r, col.g, col.b, col.a);
    SDL_RenderFillRect(pRenderer, &rect);
}

void
outlineRect
(
    SDL_Renderer   *pRenderer,
    const SDL_Rect &rect,
    SDL_Color       col
)
{
    SDL_SetRenderDrawColor(pRenderer, col.r, col.g, col.b, col.a);
    SDL_RenderDrawRect(pRenderer, &rect);
}

/// One sidebar widget: text, a button or a progress bar.
void
drawSidebarWidget
(
    SDL_Renderer        *pRenderer,
    const SidebarWidget &w
)
{
    const SDL_Rect rect{
        .x = w.rect.x,
        .y = w.rect.y,
        .w = w.rect.w,
        .h = w.rect.h,
    };
    const int       textW  = static_cast<int>(w.text.size()) * 6;
    const int       textY  = w.rect.y + ((w.rect.h - 7) / 2);
    const SDL_Color border = {.r = 48, .g = 54, .b = 61, .a = 255};
    switch (w.kind)
    {
        case SidebarWidgetKind::Text:
            drawTextSdl(
                pRenderer, w.rect.x, textY, w.text.c_str(), 1,
                toneColor(w.tone, true)
            );
            break;
        case SidebarWidgetKind::Button:
        {
            fillRect(
                pRenderer, rect,
                w.bLatched ? SDL_Color{.r = 69, .g = 26, .b = 3, .a = 255}
                           : SDL_Color{.r = 22, .g = 27, .b = 34, .a = 255}
            );
            SDL_Color outline = border;
            if (w.bEnabled)
            {
                outline = toneColor(
                    w.bLatched ? SidebarTone::Warn : SidebarTone::Heading, true
                );
            }
            outlineRect(pRenderer, rect, outline);
            drawTextSdl(
                pRenderer, w.rect.x + ((w.rect.w - textW) / 2), textY,
                w.text.c_str(), 1, toneColor(SidebarTone::Plain, w.bEnabled)
            );
            break;
        }
        case SidebarWidgetKind::ProgressBar:
        {
            outlineRect(pRenderer, rect, border);
            if (w.percent >= 0)
            {
                const SDL_Rect fill{
                    .x = rect.x + 2,
                    .y = rect.y + 2,
                    .w = ((rect.w - 4) * std::min(w.percent, 100)) / 100,
                    .h = rect.h - 4,
                };
                fillRect(
                    pRenderer, fill,
                    SDL_Color{.r = 22, .g = 101, .b = 52, .a = 255}
                );
            }
            std::string label = w.text;
            if (w.percent >= 0)
            {
                label += "  " + std::to_string(w.percent) + "%";
            }
            const int labelW = static_cast<int>(label.size()) * 6;
            drawTextSdl(
                pRenderer, w.rect.x + ((w.rect.w - labelW) / 2), textY,
                label.c_str(), 1, toneColor(SidebarTone::Plain, true)
            );
            break;
        }
    }
}

/// The host controls beside the deck.
void
drawSidebar
(
    SDL_Renderer *pRenderer,
    const Host   &host
)
{
    const auto    &area = layout().hostSidebar;
    const SDL_Rect panel{
        .x = area.x - 10,
        .y = 0,
        .w = area.w + 20,
        .h = layout().windowH,
    };
    fillRect(pRenderer, panel, SDL_Color{.r = 17, .g = 22, .b = 29, .a = 255});
    SDL_SetRenderDrawColor(pRenderer, 48, 54, 61, 255);
    SDL_RenderDrawLine(pRenderer, panel.x, 0, panel.x, panel.h);
    drawTextSdl(
        pRenderer, area.x, 12, "HOST CONTROLS", 1,
        SDL_Color{.r = 139, .g = 148, .b = 158, .a = 255}
    );
    const BenchState bench = host.pBench->state();
    for (const SidebarWidget &w :
         host.pSidebar->widgets(host.pUsb->state(), bench))
    {
        drawSidebarWidget(pRenderer, w);
    }
    drawCaption(pRenderer, host.caption);
}

/// A scripted run's narration, word-wrapped at the foot of the sidebar.
void
drawCaption
(
    SDL_Renderer      *pRenderer,
    const std::string &caption
)
{
    if (caption.empty())
    {
        return;
    }
    constexpr size_t         kCharsPerLine = 48U;
    constexpr int            kLineH        = 12;
    constexpr int            kMaxLines     = 4;
    std::vector<std::string> lines;
    std::string              line;
    size_t                   pos = 0U;
    while (pos < caption.size())
    {
        size_t end = caption.find(' ', pos);
        if (end == std::string::npos)
        {
            end = caption.size();
        }
        const std::string word = caption.substr(pos, end - pos);
        if (!line.empty() && line.size() + 1U + word.size() > kCharsPerLine)
        {
            lines.push_back(line);
            line.clear();
        }
        line += (line.empty() ? "" : " ") + word;
        pos   = end + 1U;
    }
    lines.push_back(line);
    if (lines.size() > static_cast<size_t>(kMaxLines))
    {
        lines.resize(static_cast<size_t>(kMaxLines));
    }
    const auto &area = layout().hostSidebar;
    const int   top  = layout().windowH - 24 - (kLineH * kMaxLines);
    drawTextSdl(
        pRenderer, area.x, top, "TOUR", 1,
        SDL_Color{.r = 250, .g = 204, .b = 21, .a = 255}
    );
    int y = top + 16;
    for (const std::string &l : lines)
    {
        drawTextSdl(
            pRenderer, area.x, y, l.c_str(), 1,
            SDL_Color{.r = 255, .g = 255, .b = 255, .a = 255}
        );
        y += kLineH;
    }
}

/// Carries out a sidebar button.
void
runSidebarAction
(
    SidebarAction              action,
    Host                      &host,
    RenodeBridgeClient        &client,
    FrontPanelInputController &controls
)
{
    if (host.pSidebar->choose(action))
    {
        return;
    }
    UsbHostLink   &usb   = *host.pUsb;
    FirmwareBench &bench = *host.pBench;
    switch (action)
    {
        case SidebarAction::ToggleSleep: toggleHostSleep(&usb); break;
        case SidebarAction::OpenPort:
            usb.request(UsbHostCommand::OpenPort);
            break;
        case SidebarAction::ClosePort:
            usb.request(UsbHostCommand::ClosePort);
            break;
        case SidebarAction::Touch: usb.request(UsbHostCommand::Touch); break;
        case SidebarAction::Reset: usb.request(UsbHostCommand::Reset); break;
        case SidebarAction::PowerCycle:
            usb.request(UsbHostCommand::PowerCycle);
            break;
        case SidebarAction::ResetHoldingKnob:
            dispatchCommands(client, controls.setButton(kVolButton, true));
            usb.request(UsbHostCommand::Reset);
            host.releaseKnobAtMs = SDL_GetTicks() + kHoldKnobMs;
            break;
        case SidebarAction::ReadInfo: (void)bench.readInfo(); break;
        case SidebarAction::RebootToApp: (void)bench.reboot(false); break;
        case SidebarAction::StayInBootloader: (void)bench.reboot(true); break;
        case SidebarAction::StartUpdate:
        {
            const int index = host.pSidebar->packageIndex();
            if (index >= 0)
            {
                (void)bench.update(
                    host.packages[static_cast<size_t>(index)],
                    host.pSidebar->faultPlan()
                );
            }
            break;
        }
        default: break;
    }
}

void
handleKeyDown
(
    const SDL_KeyboardEvent   &keyEv,
    RenodeBridgeClient        &client,
    FrontPanelInputController &controls,
    UsbHostLink               *pUsbHost,
    bool                      &bQuit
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
        case SDLK_q: bQuit = true; break;
        case SDLK_UP:
        case SDLK_w:
            dispatchCommands(client, controls.rotateEncoder(1U, -1));
            break;
        case SDLK_DOWN:
        case SDLK_s:
            dispatchCommands(client, controls.rotateEncoder(1U, 1));
            break;
        case SDLK_LEFT:
        case SDLK_a:
            dispatchCommands(client, controls.rotateEncoder(2U, -1));
            break;
        case SDLK_RIGHT:
        case SDLK_d:
            dispatchCommands(client, controls.rotateEncoder(2U, 1));
            break;
        case SDLK_m:
        case SDLK_SPACE:
            dispatchCommands(client, controls.setButton(2U, true));
            break;
        case SDLK_TAB:
        case SDLK_RETURN:
            dispatchCommands(client, controls.setButton(1U, true));
            break;
        case SDLK_l:
            dispatchCommands(
                client, controls.triggerK1LongPress(SDL_GetTicks())
            );
            break;
        case SDLK_h: toggleHostSleep(pUsbHost); break;
        case SDLK_F12:
        {
            const PanelSnapshot cur = client.snapshot();
            saveScreenshotBmp(cur.framebuffer, "vmxdeck_lcd_capture.bmp");
            break;
        }
        default: break;
    }
}

void
handleKeyUp
(
    const SDL_KeyboardEvent   &keyEv,
    RenodeBridgeClient        &client,
    FrontPanelInputController &controls
)
{
    const SDL_Keycode sym = keyEv.keysym.sym;
    if (sym == SDLK_m || sym == SDLK_SPACE)
    {
        dispatchCommands(client, controls.setButton(2U, false));
    }
    else if (sym == SDLK_TAB || sym == SDLK_RETURN)
    {
        dispatchCommands(client, controls.setButton(1U, false));
    }
}

void
handleSdlEvent
(
    const SDL_Event           &ev,
    RenodeBridgeClient        &client,
    FrontPanelInputController &controls,
    Host                      &host,
    bool                      &bQuit
)
{
    switch (ev.type)
    {
        case SDL_QUIT: bQuit = true; break;

        case SDL_KEYDOWN:
            handleKeyDown(ev.key, client, controls, host.pUsb, bQuit);
            break;

        case SDL_KEYUP: handleKeyUp(ev.key, client, controls); break;

        case SDL_MOUSEWHEEL:
        {
            int mx = 0;
            int my = 0;
            SDL_GetMouseState(&mx, &my);
            dispatchCommands(client, controls.onMouseWheel(mx, my, ev.wheel.y));
            break;
        }

        case SDL_MOUSEBUTTONDOWN:
            if (host.pSidebar != nullptr &&
                ev.button.button == SDL_BUTTON_LEFT &&
                ev.button.x >= layout().hostSidebar.x - 10)
            {
                const SidebarAction action = HostSidebar::actionAt(
                    host.pSidebar->widgets(
                        host.pUsb->state(), host.pBench->state()
                    ),
                    ev.button.x, ev.button.y
                );
                runSidebarAction(action, host, client, controls);
                break;
            }
            dispatchCommands(
                client, controls.onMouseDown(
                            ev.button.x, ev.button.y,
                            ev.button.button == SDL_BUTTON_LEFT,
                            ev.button.button == SDL_BUTTON_RIGHT, SDL_GetTicks()
                        )
            );
            break;

        case SDL_MOUSEMOTION:
            dispatchCommands(client, controls.onMouseMove(ev.motion.y));
            break;

        case SDL_MOUSEBUTTONUP:
            dispatchCommands(
                client, controls.onMouseUp(ev.button.button == SDL_BUTTON_LEFT)
            );
            break;

        default: break;
    }
}

void
renderFrame
(
    SDL_Renderer                    *pRenderer,
    SDL_Texture                     *pLcdTex,
    const PanelSnapshot             &snap,
    const FrontPanelInputController &controls,
    const Host                      &host
)
{
    /* Render enclosure background. */
    SDL_SetRenderDrawColor(pRenderer, 13, 17, 23, 255);
    SDL_RenderClear(pRenderer);

    /* Top status strip. */
    drawTextSdl(
        pRenderer, 30, 12, "STM32F411CE + GMT020-02 (RENODE ELF)", 1,
        SDL_Color{.r = 139, .g = 148, .b = 158, .a = 255}
    );

    /* PC13 LED indicator. */
    drawFilledCircle(
        pRenderer, deckRight() - 245, 16, 5,
        snap.bLedOn ? SDL_Color{.r = 56, .g = 189, .b = 248, .a = 255}
                    : SDL_Color{.r = 30, .g = 41, .b = 59, .a = 255}
    );
    drawTextSdl(
        pRenderer, deckRight() - 234, 12, "PC13", 1,
        SDL_Color{.r = 139, .g = 148, .b = 158, .a = 255}
    );

    char blBuf[16];
    std::snprintf(
        blBuf, sizeof(blBuf), "BL:%3u%%",
        static_cast<unsigned>(snap.backlightPct)
    );
    drawTextSdl(
        pRenderer, deckRight() - 188, 12, blBuf, 1,
        SDL_Color{.r = 245, .g = 158, .b = 11, .a = 255}
    );

    drawTextSdl(
        pRenderer, deckRight() - 116, 12,
        snap.bConnected ? "EMU:LIVE" : "EMU:WAIT", 1,
        snap.bConnected ? SDL_Color{.r = 52, .g = 211, .b = 153, .a = 255}
                        : SDL_Color{.r = 239, .g = 68, .b = 68, .a = 255}
    );

    /* LCD Bezel & scaled RGB565 viewport. */
    const PanelLayout &lay = layout();
    const SDL_Rect     bezel{
        .x = lay.lcd.x - 4,
        .y = lay.lcd.y - 4,
        .w = lay.lcd.w + 8,
        .h = lay.lcd.h + 8,
    };
    SDL_SetRenderDrawColor(pRenderer, 48, 54, 61, 255);
    SDL_RenderDrawRect(pRenderer, &bezel);

    const SDL_Rect lcdDst{
        .x = lay.lcd.x,
        .y = lay.lcd.y,
        .w = lay.lcd.w,
        .h = lay.lcd.h,
    };
    SDL_RenderCopy(pRenderer, pLcdTex, nullptr, &lcdDst);

    /* Simulate TIM2_CH2 PWM backlight dimming overlay. */
    const uint8_t alpha = backlightOverlayAlpha(snap.backlightPct);
    if (alpha > 0U)
    {
        SDL_SetRenderDrawColor(pRenderer, 0, 0, 0, alpha);
        SDL_RenderFillRect(pRenderer, &lcdDst);
    }

    /* Draw interactive virtual encoder knobs. */
    drawKnob(
        pRenderer, controls.knob1(),
        SDL_Color{.r = 52, .g = 211, .b = 153, .a = 255}
    );
    drawKnob(
        pRenderer, controls.knob2(),
        SDL_Color{.r = 167, .g = 139, .b = 250, .a = 255}
    );

    if (host.pSidebar != nullptr)
    {
        drawSidebar(pRenderer, host);
    }
    /* Bottom hint bar, under the deck. */
    const int deckW =
        (host.pSidebar != nullptr) ? lay.hostSidebar.x - 10 : lay.windowW;
    drawTextSdl(
        pRenderer, (deckW / 2) - 175, lay.windowH - 18,
        "WHEEL/DRAG: ROTATE   CLICK: PUSH   F12: SCREENSHOT", 1,
        SDL_Color{.r = 100, .g = 116, .b = 139, .a = 255}
    );
}

/// Splits a `--press`/`--snapshot` argument into a step; false if bad.
bool
parseTimedStep
(
    const char *pFlag,
    const char *pArg,
    TimedStep  &step
)
{
    std::string what;
    if (!parseTimedArg(pArg, what, step.atMs))
    {
        std::fprintf(stderr, "Expected WHAT@MS, got %s\n", pArg);
        return false;
    }
    if (std::strcmp(pFlag, "--snapshot") == 0)
    {
        step.path = what;
        return true;
    }
    if (std::strcmp(pFlag, "--caption") == 0)
    {
        step.caption  = what;
        step.bCaption = true;
        return true;
    }
    if (what == "vol-knob")
    {
        step.bVolPress = true;
        return true;
    }
    step.action = vmxdeck::client_front_panel_sim::sidebarActionFromName(what);
    if (step.action == SidebarAction::None)
    {
        std::fprintf(stderr, "No sidebar action %s\n", what.c_str());
        return false;
    }
    return true;
}

/// Reads the command line; false (and a message) if it is bad.
bool
parseOptions
(
    int                argc,
    const char *const *ppArgv,
    Options           &opts
)
{
    for (int i = 1; i + 1 < argc; ++i)
    {
        const char *pFlag = ppArgv[i];
        const char *pArg  = ppArgv[i + 1];
        if (std::strcmp(pFlag, "--host") == 0)
        {
            opts.host = pArg;
        }
        else if (std::strcmp(pFlag, "--port") == 0)
        {
            opts.port = parsePortArg(pArg, opts.port);
        }
        else if (std::strcmp(pFlag, "--usb-port") == 0)
        {
            opts.usbPort = parsePortArg(pArg, opts.usbPort);
        }
        else if (std::strcmp(pFlag, "--usb-data-port") == 0)
        {
            opts.usbDataPort = parsePortArg(pArg, opts.usbDataPort);
        }
        else if (std::strcmp(pFlag, "--packages") == 0)
        {
            opts.packageDir = pArg;
        }
        else if (std::strcmp(pFlag, "--press") == 0 ||
                 std::strcmp(pFlag, "--snapshot") == 0 ||
                 std::strcmp(pFlag, "--caption") == 0)
        {
            TimedStep step;
            if (!parseTimedStep(pFlag, pArg, step))
            {
                return false;
            }
            opts.steps.push_back(step);
        }
        else if (std::strcmp(pFlag, "--quit-after") == 0)
        {
            TimedStep quit;
            quit.atMs  = static_cast<uint32_t>(std::strtoul(pArg, nullptr, 10));
            quit.bQuit = true;
            opts.steps.push_back(quit);
        }
        else
        {
            continue; // not a flag with a value: look at the next argument
        }
        ++i; // the value
    }
    if (opts.usbDataPort == 0U && opts.usbPort > 0U)
    {
        opts.usbDataPort = static_cast<uint16_t>(opts.usbPort - 1U);
    }
    return true;
}

/// With a USB host: its link, the firmware bench and the sidebar.
void
setUpHostSide
(
    const Options                  &opts,
    Host                           &hostSide,
    std::unique_ptr<UsbHostLink>   &pUsbHost,
    std::unique_ptr<FirmwareBench> &pBench,
    std::unique_ptr<HostSidebar>   &pSidebar
)
{
    if (opts.usbPort == 0U)
    {
        return;
    }
    pUsbHost = std::make_unique<UsbHostLink>(opts.host, opts.usbPort);
    pUsbHost->start();
    UsbHostLink *pLink = pUsbHost.get();
    pBench             = std::make_unique<FirmwareBench>(
        "tcp:" + opts.host + ":" + std::to_string(opts.usbDataPort),
        [pLink](UsbHostCommand command) { pLink->request(command); }
    );
    hostSide.packages = FirmwareBench::listPackages(opts.packageDir);
    std::vector<std::string> names;
    names.reserve(hostSide.packages.size());
    for (const auto &path : hostSide.packages)
    {
        names.push_back(path.stem().string());
    }
    pSidebar =
        std::make_unique<HostSidebar>(layout().hostSidebar, std::move(names));
    hostSide.pUsb     = pUsbHost.get();
    hostSide.pBench   = pBench.get();
    hostSide.pSidebar = pSidebar.get();
}

/// Carries out the scripted steps that are due; true when it is time to quit.
bool
runDueSteps
(
    std::vector<TimedStep>    &steps,
    uint32_t                   elapsedMs,
    Host                      &hostSide,
    RenodeBridgeClient        &client,
    FrontPanelInputController &controls,
    std::vector<std::string>  &snapshotsDue
)
{
    bool bQuit = false;
    for (auto it = steps.begin(); it != steps.end();)
    {
        if (elapsedMs < it->atMs)
        {
            ++it;
            continue;
        }
        if (it->bQuit)
        {
            bQuit = true;
        }
        else if (!it->path.empty())
        {
            snapshotsDue.push_back(it->path);
        }
        else if (it->bCaption)
        {
            hostSide.caption = it->caption;
        }
        else if (it->bVolPress)
        {
            dispatchCommands(client, controls.setButton(kVolButton, true));
            hostSide.releaseKnobAtMs = SDL_GetTicks() + kVolPressMs;
        }
        else if (hostSide.pSidebar != nullptr)
        {
            runSidebarAction(it->action, hostSide, client, controls);
        }
        it = steps.erase(it);
    }
    return bQuit;
}

int
runApp
(
    int                argc,
    const char *const *ppArgv
)
{
    Options opts;
    if (!parseOptions(argc, ppArgv, opts))
    {
        return 1;
    }
    bHostSidebarOn = opts.usbPort != 0U;

    if (SDL_Init(SDL_INIT_VIDEO) != 0)
    {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");

    SDL_Window *pWindow = SDL_CreateWindow(
        "VMX Deck — STM32F411CE Virtual Front Panel (Renode)",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, layout().windowW,
        layout().windowH, SDL_WINDOW_SHOWN
    );
    if (pWindow == nullptr)
    {
        std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_Renderer *pRenderer = SDL_CreateRenderer(
        pWindow, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC
    );
    if (pRenderer == nullptr)
    {
        pRenderer = SDL_CreateRenderer(pWindow, -1, SDL_RENDERER_SOFTWARE);
    }
    SDL_SetRenderDrawBlendMode(pRenderer, SDL_BLENDMODE_BLEND);

    /*
     * A vsync'd present already paces the loop to the display; sleeping as
     * well would halve the frame rate (and how often input is read).
     */
    SDL_RendererInfo rendererInfo{};
    const bool       bVsync =
        (SDL_GetRendererInfo(pRenderer, &rendererInfo) == 0) &&
        ((rendererInfo.flags & SDL_RENDERER_PRESENTVSYNC) != 0U);

    SDL_Texture *pLcdTex = SDL_CreateTexture(
        pRenderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, kLcdW,
        kLcdH
    );

    RenodeBridgeClient        client(opts.host, opts.port);
    FrontPanelInputController controls(layout());
    PanelSnapshot             snap;

    client.start();
    std::unique_ptr<UsbHostLink>   pUsbHost;
    std::unique_ptr<FirmwareBench> pBench;
    std::unique_ptr<HostSidebar>   pSidebar;
    Host                           hostSide;
    setUpHostSide(opts, hostSide, pUsbHost, pBench, pSidebar);

    bool           bQuit   = false;
    const uint32_t startMs = SDL_GetTicks();
    while (!bQuit)
    {
        const uint32_t           nowMs = SDL_GetTicks();
        std::vector<std::string> snapshotsDue;
        if (runDueSteps(
                opts.steps, nowMs - startMs, hostSide, client, controls,
                snapshotsDue
            ))
        {
            bQuit = true;
        }
        dispatchCommands(client, controls.tick(nowMs));
        if (hostSide.releaseKnobAtMs != 0U && nowMs >= hostSide.releaseKnobAtMs)
        {
            hostSide.releaseKnobAtMs = 0U;
            dispatchCommands(client, controls.setButton(kVolButton, false));
        }

        SDL_Event ev;
        while (SDL_PollEvent(&ev) != 0)
        {
            handleSdlEvent(ev, client, controls, hostSide, bQuit);
        }

        if (client.consumeFrame(snap))
        {
            SDL_UpdateTexture(
                pLcdTex, nullptr, snap.framebuffer.data(), kLcdW * 2
            );
        }

        renderFrame(pRenderer, pLcdTex, snap, controls, hostSide);
        for (const std::string &path : snapshotsDue)
        {
            saveWindowBmp(pRenderer, path);
        }
        SDL_RenderPresent(pRenderer);
        if (!bVsync)
        {
            SDL_Delay(16);
        }
    }

    pSidebar.reset();
    pBench.reset(); // waits for a running job
    if (pUsbHost != nullptr)
    {
        pUsbHost->stop();
    }
    client.stop();
    SDL_DestroyTexture(pLcdTex);
    SDL_DestroyRenderer(pRenderer);
    SDL_DestroyWindow(pWindow);
    SDL_Quit();
    return 0;
}

} // namespace
