/**
 * @file PanelTestSupport.h
 * @brief Shared headless canvas, tolerant snapshot matcher, temporary working
 *        directory, BMP reader and fake Renode bridge for front-panel tests.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <SDL.h>
#include <embr/sim/panel/PanelProtocol.h>
#include <embr/sim/test_support/TestSocket.h>
#include <vmxdeck/client_front_panel_sim/DeckPanelSpec.h>

/* ==== Standard Library Includes =========================================== */
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace vmxdeck::testing
{

/**
 * @brief Offscreen ARGB8888 software surface and renderer requiring neither a
 *        display nor `SDL_Init`.
 */
class PanelCanvas
{
  public:
    PanelCanvas(int width, int height);
    ~PanelCanvas();

    PanelCanvas(const PanelCanvas &)            = delete;
    PanelCanvas &operator=(const PanelCanvas &) = delete;
    PanelCanvas(PanelCanvas &&)                 = delete;
    PanelCanvas &operator=(PanelCanvas &&)      = delete;

    /** @brief True when both the surface and software renderer were created. */
    [[nodiscard]] bool isValid() const;

    /** @brief Underlying SDL software renderer (blend mode enabled). */
    [[nodiscard]] SDL_Renderer *renderer() const;

    /** @brief Canvas width in pixels. */
    [[nodiscard]] int width() const;

    /** @brief Canvas height in pixels. */
    [[nodiscard]] int height() const;

    /**
     * @brief Flushes the renderer and returns pixel (@p x, @p y) as 0xRRGGBB.
     */
    [[nodiscard]] uint32_t pixel(int x, int y) const;

    /**
     * @brief Flushes the renderer and counts pixels matching @p rgb in @p rect.
     */
    [[nodiscard]] int count(const SDL_Rect &rect, uint32_t rgb) const;

    /**
     * @brief Flushes the renderer and formats @p rect as ASCII art (`.` for the
     *        most common colour, `A`, `B`, ... in order of first appearance)
     *        followed by one legend line per letter (`A 38BDF8`).
     */
    [[nodiscard]] std::string art(const SDL_Rect &rect) const;

  private:
    void                   flush() const;
    [[nodiscard]] uint32_t pixelUnflushed(int x, int y) const;

    int           m_width     = 0;
    int           m_height    = 0;
    SDL_Surface  *m_pSurface  = nullptr;
    SDL_Renderer *m_pRenderer = nullptr;
};

/** @brief How closely a panel drawing has to match its snapshot. */
enum class SnapshotMatch : uint8_t
{
    Exact,       ///< Every cell: text and boxes, drawn in whole pixels.
    RoundShapes, ///< All but 0.5 %: a circle's or a slanted line's pixels
                 ///< differ by one between SDL versions and maths libraries.
};

/**
 * @brief Compares @p actual panel art against `tests/unit/snapshots/<name>.txt`
 *        (rewriting when `VMXDECK_UPDATE_SNAPSHOTS=1`). Dimensions and legend
 *        have to be the same in either @p match.
 */
void expectPanelSnapshot(
    const std::string &name,
    const std::string &actual,
    SnapshotMatch      match = SnapshotMatch::Exact
);

/**
 * @brief Unique temporary directory set as the current working directory for
 *        its lifetime, restoring the previous directory and removing itself on
 *        destruction.
 */
class ScratchDir
{
  public:
    ScratchDir();
    ~ScratchDir();

    ScratchDir(const ScratchDir &)            = delete;
    ScratchDir &operator=(const ScratchDir &) = delete;
    ScratchDir(ScratchDir &&)                 = delete;
    ScratchDir &operator=(ScratchDir &&)      = delete;

    /** @brief Absolute path of this temporary directory. */
    [[nodiscard]] const std::filesystem::path &path() const;

  private:
    std::filesystem::path m_previous;
    std::filesystem::path m_path;
};

/**
 * @brief Loopback stand-in for Renode's `EmbrPanelBridge` TCP server.
 */
class FakeBridge
{
  public:
    explicit FakeBridge(
        uint16_t width  = client_front_panel_sim::kLcdWidth,
        uint16_t height = client_front_panel_sim::kLcdHeight
    );
    ~FakeBridge() = default;

    FakeBridge(const FakeBridge &)            = delete;
    FakeBridge &operator=(const FakeBridge &) = delete;
    FakeBridge(FakeBridge &&)                 = delete;
    FakeBridge &operator=(FakeBridge &&)      = delete;

    /** @brief True when bound and listening on a loopback port. */
    [[nodiscard]] bool isListening() const;

    /** @brief Ephemeral loopback port bound at construction. */
    [[nodiscard]] uint16_t port() const;

    /** @brief Blocks until the panel simulator connects. */
    bool accept();

    /** @brief Sends a solid RGB565 `VF` frame with LED and backlight state. */
    bool sendFrame(bool bLedOn, uint8_t backlightPct, uint16_t fillRgb565);

    /** @brief Reads one 4-byte command packet, or `std::nullopt` on EOF. */
    [[nodiscard]] std::optional<embr::sim::PanelCommand> receive();

    /** @brief Closes both the active connection and the listener socket. */
    void close();

  private:
    uint16_t                       m_width  = 0U;
    uint16_t                       m_height = 0U;
    uint16_t                       m_port   = 0U;
    embr::test_support::TestSocket m_listener;
    embr::test_support::TestSocket m_conn;
};

/** @brief Decoded BMP image in 0xRRGGBB row-major pixel order. */
struct BmpImage
{
    int                   width  = 0;
    int                   height = 0;
    std::vector<uint32_t> pixels;

    /**
     * @brief Returns pixel (@p x, @p y) as 0xRRGGBB, or `0` if out of bounds.
     */
    [[nodiscard]] uint32_t pixel(int x, int y) const;
};

/** @brief Loads a BMP file via `SDL_LoadBMP` into 0xRRGGBB pixels. */
[[nodiscard]] std::optional<BmpImage>
loadBmpImage(const std::filesystem::path &path);

} // namespace vmxdeck::testing
