/**
 * @file PanelTestSupport.cpp
 * @brief Implementation of shared headless canvas, tolerant snapshot matcher,
 *        scratch directory, BMP reader and fake Renode bridge.
 */

/* ==== Application Includes ================================================ */
#include "PanelTestSupport.h"

/* ==== Library Includes ==================================================== */
#include <gtest/gtest.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace vmxdeck::testing
{

/* ==== Internal Types ====================================================== */

namespace
{

struct PaletteEntry
{
    uint32_t rgb    = 0U;
    char     symbol = '?';
};

struct ColorCount
{
    uint32_t rgb   = 0U;
    size_t   count = 0U;
};

struct ParsedArt
{
    std::vector<std::string> rows;
    std::vector<std::string> legend;
    size_t                   width    = 0U;
    bool                     bUniform = true;
};

struct CellDiff
{
    size_t x        = 0U;
    size_t y        = 0U;
    char   expected = ' ';
    char   actual   = ' ';
};

/* ==== Forward Declarations ================================================ */

bool      shouldUpdateSnapshots();
char      symbolForIndex(size_t index);
uint32_t  mostCommonColor(const std::vector<uint32_t> &pixels);
ParsedArt parseSnapshotArt(std::string_view text);
std::string
formatDiffSummary(const std::vector<CellDiff> &diffs, size_t totalDiffs);
SDL_Rect clampRect(const SDL_Rect &rect, int maxW, int maxH);

} // namespace

/* ==== Public Function Implementations ===================================== */

PanelCanvas::PanelCanvas
(
    int width,
    int height
)
: m_width(width), m_height(height)
{
    if ((width <= 0) || (height <= 0))
    {
        return;
    }
    m_pSurface = SDL_CreateRGBSurfaceWithFormat(
        0, width, height, 32, SDL_PIXELFORMAT_ARGB8888
    );
    if (m_pSurface == nullptr)
    {
        return;
    }
    m_pRenderer = SDL_CreateSoftwareRenderer(m_pSurface);
    if (m_pRenderer != nullptr)
    {
        (void)SDL_SetRenderDrawBlendMode(m_pRenderer, SDL_BLENDMODE_BLEND);
    }
}

PanelCanvas::~PanelCanvas()
{
    if (m_pRenderer != nullptr)
    {
        SDL_DestroyRenderer(m_pRenderer);
        m_pRenderer = nullptr;
    }
    if (m_pSurface != nullptr)
    {
        SDL_FreeSurface(m_pSurface);
        m_pSurface = nullptr;
    }
}

bool
PanelCanvas::isValid() const
{
    return (m_pSurface != nullptr) && (m_pRenderer != nullptr);
}

SDL_Renderer *
PanelCanvas::renderer() const
{
    return m_pRenderer;
}

int
PanelCanvas::width() const
{
    return m_width;
}

int
PanelCanvas::height() const
{
    return m_height;
}

uint32_t
PanelCanvas::pixel
(
    int x,
    int y
) const
{
    flush();
    return pixelUnflushed(x, y);
}

int
PanelCanvas::count
(
    const SDL_Rect &rect,
    uint32_t        rgb
) const
{
    flush();
    const SDL_Rect area = clampRect(rect, m_width, m_height);
    if ((area.w <= 0) || (area.h <= 0))
    {
        return 0;
    }
    const uint32_t target = rgb & 0x00FFFFFFU;
    int            hits   = 0;
    for (int y = area.y; y < area.y + area.h; ++y)
    {
        for (int x = area.x; x < area.x + area.w; ++x)
        {
            if (pixelUnflushed(x, y) == target)
            {
                ++hits;
            }
        }
    }
    return hits;
}

std::string
PanelCanvas::art
(
    const SDL_Rect &rect
) const
{
    flush();
    const SDL_Rect area = clampRect(rect, m_width, m_height);
    if ((area.w <= 0) || (area.h <= 0))
    {
        return {};
    }

    const size_t total =
        static_cast<size_t>(area.w) * static_cast<size_t>(area.h);
    std::vector<uint32_t> region;
    region.reserve(total);
    for (int y = area.y; y < area.y + area.h; ++y)
    {
        for (int x = area.x; x < area.x + area.w; ++x)
        {
            region.push_back(pixelUnflushed(x, y));
        }
    }

    const uint32_t            bgRgb = mostCommonColor(region);
    std::vector<PaletteEntry> palette;
    std::string               out;
    out.reserve(
        static_cast<size_t>(area.h) * (static_cast<size_t>(area.w) + 1U)
    );
    for (int row = 0; row < area.h; ++row)
    {
        for (int col = 0; col < area.w; ++col)
        {
            const size_t idx =
                (static_cast<size_t>(row) * static_cast<size_t>(area.w)) +
                static_cast<size_t>(col);
            const uint32_t rgb = region[idx];
            if (rgb == bgRgb)
            {
                out.push_back('.');
                continue;
            }
            const auto it = std::ranges::find_if(
                palette,
                [rgb](const PaletteEntry &entry) { return entry.rgb == rgb; }
            );
            if (it != palette.end())
            {
                out.push_back(it->symbol);
            }
            else
            {
                const char sym = symbolForIndex(palette.size());
                palette.push_back(PaletteEntry{.rgb = rgb, .symbol = sym});
                out.push_back(sym);
            }
        }
        out.push_back('\n');
    }

    for (const PaletteEntry &entry : palette)
    {
        std::array<char, 16> line{};
        (void)std::snprintf(
            line.data(), line.size(), "%c %06X\n", entry.symbol,
            static_cast<unsigned>(entry.rgb)
        );
        out.append(line.data());
    }
    return out;
}

void
expectPanelSnapshot
(
    const std::string &name,
    const std::string &actual,
    SnapshotMatch      match
)
{
    const std::filesystem::path dir(VMXDECK_SNAPSHOTS_DIR);
    const std::filesystem::path path = dir / (name + ".txt");

    if (shouldUpdateSnapshots())
    {
        std::filesystem::create_directories(dir);
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        ASSERT_TRUE(out.is_open()) << "Failed to open " << path.string();
        out.write(actual.data(), static_cast<std::streamsize>(actual.size()));
        ASSERT_TRUE(out.good()) << "Failed to write " << path.string();
        return;
    }

    std::ifstream in(path, std::ios::binary);
    ASSERT_TRUE(in.is_open())
        << "Missing snapshot file " << path.string()
        << " (run with VMXDECK_UPDATE_SNAPSHOTS=1 to generate)";
    const std::string expected(
        (std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()
    );

    const ParsedArt act = parseSnapshotArt(actual);
    const ParsedArt exp = parseSnapshotArt(expected);
    ASSERT_TRUE(act.bUniform && exp.bUniform)
        << "Non-rectangular snapshot for " << path.string()
        << " (run with VMXDECK_UPDATE_SNAPSHOTS=1 to update)";
    ASSERT_EQ(act.rows.size(), exp.rows.size())
        << "Snapshot height mismatch for " << path.string()
        << " (run with VMXDECK_UPDATE_SNAPSHOTS=1 to update)";
    ASSERT_EQ(act.width, exp.width)
        << "Snapshot width mismatch for " << path.string()
        << " (run with VMXDECK_UPDATE_SNAPSHOTS=1 to update)";
    ASSERT_EQ(act.legend, exp.legend)
        << "Snapshot legend mismatch for " << path.string()
        << " (run with VMXDECK_UPDATE_SNAPSHOTS=1 to update)";

    constexpr size_t      kMaxSampleDiffs = 8U;
    std::vector<CellDiff> sampleDiffs;
    size_t                diffCount = 0U;
    for (size_t y = 0U; y < exp.rows.size(); ++y)
    {
        for (size_t x = 0U; x < exp.width; ++x)
        {
            if (act.rows[y][x] != exp.rows[y][x])
            {
                if (sampleDiffs.size() < kMaxSampleDiffs)
                {
                    sampleDiffs.push_back(
                        CellDiff{
                            .x        = x,
                            .y        = y,
                            .expected = exp.rows[y][x],
                            .actual   = act.rows[y][x],
                        }
                    );
                }
                ++diffCount;
            }
        }
    }

    const size_t totalCells = exp.rows.size() * exp.width;
    const size_t maxAllowed =
        (match == SnapshotMatch::RoundShapes) ? (totalCells / 200U) : 0U;
    if (diffCount > maxAllowed)
    {
        ADD_FAILURE() << "Snapshot mismatch for " << path.string() << ": "
                      << diffCount << " / " << totalCells
                      << " cells differ (allowed at most " << maxAllowed
                      << "). First differences: "
                      << formatDiffSummary(sampleDiffs, diffCount)
                      << " (run with VMXDECK_UPDATE_SNAPSHOTS=1 to update)";
    }
}

ScratchDir::ScratchDir()
{
    static std::atomic<uint64_t> nextId{0U};

    const auto base  = std::filesystem::temp_directory_path();
    const auto stamp = static_cast<uint64_t>(
        std::chrono::steady_clock::now().time_since_epoch().count()
    );
    for (int attempt = 0; attempt < 100; ++attempt)
    {
        const uint64_t              id = nextId.fetch_add(1U) + 1U;
        const std::filesystem::path candidate =
            base / ("vmxdeck_panel_test_" + std::to_string(stamp) + "_" +
                    std::to_string(id));
        std::error_code ec;
        if (std::filesystem::create_directory(candidate, ec) && !ec)
        {
            m_path = candidate;
            break;
        }
    }
    if (!m_path.empty())
    {
        std::error_code ec;
        m_previous = std::filesystem::current_path(ec);
        std::filesystem::current_path(m_path, ec);
    }
}

ScratchDir::~ScratchDir()
{
    std::error_code ec;
    if (!m_previous.empty())
    {
        // Leave the directory before removing it (required on Windows).
        std::filesystem::current_path(m_previous, ec);
    }
    if (!m_path.empty())
    {
        (void)std::filesystem::remove_all(m_path, ec);
    }
}

const std::filesystem::path &
ScratchDir::path() const
{
    return m_path;
}

FakeBridge::FakeBridge
(
    uint16_t width,
    uint16_t height
)
: m_width(width), m_height(height),
  m_listener(embr::test_support::TestSocket::listenLoopback(m_port))
{
}

bool
FakeBridge::isListening() const
{
    return m_listener.isValid() && (m_port != 0U);
}

uint16_t
FakeBridge::port() const
{
    return m_port;
}

bool
FakeBridge::accept()
{
    if (!m_listener.isValid())
    {
        return false;
    }
    m_conn = m_listener.accept();
    return m_conn.isValid();
}

bool
FakeBridge::sendFrame
(
    bool     bLedOn,
    uint8_t  backlightPct,
    uint16_t fillRgb565
)
{
    if (!m_conn.isValid())
    {
        return false;
    }
    const size_t totalBytes = embr::sim::kFrameHeaderSize +
                              embr::sim::framePayloadSize(m_width, m_height);
    std::vector<uint8_t> packet(totalBytes, 0U);
    packet[0]         = static_cast<uint8_t>('V');
    packet[1]         = static_cast<uint8_t>('F');
    packet[2]         = bLedOn ? 1U : 0U;
    packet[3]         = backlightPct;
    const auto putU16 = [&packet](size_t at, uint32_t value)
    {
        packet[at]      = static_cast<uint8_t>(value & 0xFFU);
        packet[at + 1U] = static_cast<uint8_t>((value >> 8U) & 0xFFU);
    };
    putU16(4U, m_width);
    putU16(6U, m_height);

    const size_t pxCount =
        static_cast<size_t>(m_width) * static_cast<size_t>(m_height);
    for (size_t i = 0U; i < pxCount; ++i)
    {
        putU16(embr::sim::kFrameHeaderSize + (i * 2U), fillRgb565);
    }
    return m_conn.sendAll(packet);
}

std::optional<embr::sim::PanelCommand>
FakeBridge::receive()
{
    if (!m_conn.isValid())
    {
        return std::nullopt;
    }
    std::array<uint8_t, embr::sim::kCommandPacketSize> pkt{};
    if (!m_conn.recvExact(pkt))
    {
        return std::nullopt;
    }
    if (pkt[0] == static_cast<uint8_t>('E'))
    {
        return embr::sim::PanelCommand{
            .kind  = embr::sim::PanelCommand::Kind::Encoder,
            .id    = pkt[1],
            .value = static_cast<int8_t>(pkt[2]),
        };
    }
    if (pkt[0] == static_cast<uint8_t>('B'))
    {
        return embr::sim::PanelCommand{
            .kind  = embr::sim::PanelCommand::Kind::Button,
            .id    = pkt[1],
            .value = static_cast<int8_t>(pkt[2]),
        };
    }
    return std::nullopt;
}

void
FakeBridge::close()
{
    m_conn.close();
    m_listener.close();
}

uint32_t
BmpImage::pixel
(
    int x,
    int y
) const
{
    if ((x < 0) || (y < 0) || (x >= width) || (y >= height))
    {
        return 0U;
    }
    const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(width)) +
                       static_cast<size_t>(x);
    return (idx < pixels.size()) ? pixels[idx] : 0U;
}

std::optional<BmpImage>
loadBmpImage
(
    const std::filesystem::path &path
)
{
    const std::string pathStr = path.string();
    SDL_Surface      *pLoaded = SDL_LoadBMP(pathStr.c_str());
    if (pLoaded == nullptr)
    {
        return std::nullopt;
    }
    SDL_Surface *pArgb =
        SDL_ConvertSurfaceFormat(pLoaded, SDL_PIXELFORMAT_ARGB8888, 0U);
    SDL_FreeSurface(pLoaded);
    if (pArgb == nullptr)
    {
        return std::nullopt;
    }

    BmpImage img;
    img.width  = pArgb->w;
    img.height = pArgb->h;
    img.pixels.resize(
        static_cast<size_t>(pArgb->w) * static_cast<size_t>(pArgb->h), 0U
    );
    const auto *pBase = static_cast<const uint8_t *>(pArgb->pixels);
    const auto  pitch = static_cast<size_t>(pArgb->pitch);
    for (int y = 0; y < pArgb->h; ++y)
    {
        const uint8_t *pRow = pBase + (static_cast<size_t>(y) * pitch);
        for (int x = 0; x < pArgb->w; ++x)
        {
            uint32_t argb = 0U;
            std::memcpy(
                &argb, pRow + (static_cast<size_t>(x) * sizeof(uint32_t)),
                sizeof(argb)
            );
            const size_t idx =
                (static_cast<size_t>(y) * static_cast<size_t>(pArgb->w)) +
                static_cast<size_t>(x);
            img.pixels[idx] = argb & 0x00FFFFFFU;
        }
    }
    SDL_FreeSurface(pArgb);
    return img;
}

/* ==== Private Function Implementations ==================================== */

void
PanelCanvas::flush() const
{
    if (m_pRenderer != nullptr)
    {
        (void)SDL_RenderFlush(m_pRenderer);
        SDL_RenderPresent(m_pRenderer);
    }
}

uint32_t
PanelCanvas::pixelUnflushed
(
    int x,
    int y
) const
{
    if ((m_pSurface == nullptr) || (x < 0) || (y < 0) || (x >= m_width) ||
        (y >= m_height))
    {
        return 0U;
    }
    const auto *pRow =
        static_cast<const uint8_t *>(m_pSurface->pixels) +
        (static_cast<size_t>(y) * static_cast<size_t>(m_pSurface->pitch));
    uint32_t argb = 0U;
    std::memcpy(
        &argb, pRow + (static_cast<size_t>(x) * sizeof(uint32_t)), sizeof(argb)
    );
    return argb & 0x00FFFFFFU;
}

/* ==== Static Function Implementations ===================================== */

namespace
{

bool
shouldUpdateSnapshots()
{
    const char *pEnv = SDL_getenv("VMXDECK_UPDATE_SNAPSHOTS");
    return (pEnv != nullptr) && (std::string_view(pEnv) == "1");
}

char
symbolForIndex
(
    size_t index
)
{
    if (index < 26U)
    {
        return static_cast<char>('A' + static_cast<int>(index));
    }
    if (index < 52U)
    {
        return static_cast<char>('a' + static_cast<int>(index - 26U));
    }
    if (index < 62U)
    {
        return static_cast<char>('0' + static_cast<int>(index - 52U));
    }
    return '?';
}

uint32_t
mostCommonColor
(
    const std::vector<uint32_t> &pixels
)
{
    // Track frequencies in first-appearance order so ties break consistently.
    std::vector<ColorCount> counts;
    for (const uint32_t rgb : pixels)
    {
        const auto it = std::ranges::find_if(
            counts, [rgb](const ColorCount &entry) { return entry.rgb == rgb; }
        );
        if (it != counts.end())
        {
            ++it->count;
        }
        else
        {
            counts.push_back(ColorCount{.rgb = rgb, .count = 1U});
        }
    }

    uint32_t bgRgb   = 0U;
    size_t   bgCount = 0U;
    for (const ColorCount &entry : counts)
    {
        if (entry.count > bgCount)
        {
            bgCount = entry.count;
            bgRgb   = entry.rgb;
        }
    }
    return bgRgb;
}

ParsedArt
parseSnapshotArt
(
    std::string_view text
)
{
    ParsedArt parsed;
    size_t    pos = 0U;
    while (pos < text.size())
    {
        const size_t nl  = text.find('\n', pos);
        const size_t end = (nl == std::string_view::npos) ? text.size() : nl;
        std::string  line(text.substr(pos, end - pos));
        if (!line.empty() && (line.back() == '\r'))
        {
            line.pop_back();
        }
        if (!line.empty())
        {
            if (line.find(' ') != std::string::npos)
            {
                parsed.legend.push_back(std::move(line));
            }
            else
            {
                if (parsed.rows.empty())
                {
                    parsed.width = line.size();
                }
                else if (line.size() != parsed.width)
                {
                    parsed.bUniform = false;
                }
                parsed.rows.push_back(std::move(line));
            }
        }
        if (nl == std::string_view::npos)
        {
            break;
        }
        pos = nl + 1U;
    }
    return parsed;
}

std::string
formatDiffSummary
(
    const std::vector<CellDiff> &diffs,
    size_t                       totalDiffs
)
{
    std::ostringstream oss;
    for (size_t i = 0U; i < diffs.size(); ++i)
    {
        if (i > 0U)
        {
            oss << ", ";
        }
        oss << "(" << diffs[i].x << "," << diffs[i].y << "): '"
            << diffs[i].expected << "' vs '" << diffs[i].actual << "'";
    }
    if (totalDiffs > diffs.size())
    {
        oss << " ...";
    }
    return oss.str();
}

SDL_Rect
clampRect
(
    const SDL_Rect &rect,
    int             maxW,
    int             maxH
)
{
    const int x0 = std::max(0, rect.x);
    const int y0 = std::max(0, rect.y);
    const int x1 = std::min(maxW, rect.x + rect.w);
    const int y1 = std::min(maxH, rect.y + rect.h);
    return SDL_Rect{
        .x = x0,
        .y = y0,
        .w = std::max(0, x1 - x0),
        .h = std::max(0, y1 - y0),
    };
}

} // namespace

} // namespace vmxdeck::testing
