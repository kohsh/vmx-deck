/**
 * @file AppVolumeKey.cpp
 * @ingroup vmxdeck_volume_memory
 * @brief The name an app's remembered volume is kept under.
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/volume_memory/AppVolumeKey.h>

/* ==== Standard Library Includes =========================================== */
#include <string_view>

namespace vmxdeck::volume_memory
{

/* ==== Forward Declarations ================================================ */

namespace
{
std::string oneLine(std::string_view prefix, std::string_view text);
} // namespace

/* ==== Public Function Implementations ===================================== */

std::string
appVolumeKey
(
    const vmxdeck::local_mixer::LocalSession &session
)
{
    if (session.bIsSystemSounds)
    {
        return "system-sounds";
    }
    if (!session.iconPath.empty())
    {
        return oneLine("icon:", session.iconPath);
    }
    if (!session.name.empty())
    {
        return oneLine("name:", session.name);
    }
    return {};
}

/* ==== Private Function Implementations ==================================== */

namespace
{

/** @brief @p prefix then @p text, with control characters made spaces. */
std::string
oneLine
(
    std::string_view prefix,
    std::string_view text
)
{
    std::string out(prefix);
    out.reserve(prefix.size() + text.size());
    for (const char c : text)
    {
        const auto byte = static_cast<unsigned char>(c);
        out.push_back((byte < 0x20U || byte == 0x7FU) ? ' ' : c);
    }
    return out;
}

} // namespace

} // namespace vmxdeck::volume_memory
