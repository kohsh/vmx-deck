/**
 * @file WebOriginPolicy.cpp
 * @brief `Host` and `Origin` checks for the web mixer's WebSocket.
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/web_service/WebOriginPolicy.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <cctype>
#include <string>

namespace vmxdeck::web_service
{

/* ==== Static Function Implementations ===================================== */

namespace
{

std::string
lower
(
    std::string_view text
)
{
    std::string out(text);
    std::ranges::transform(
        out, out.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); }
    );
    return out;
}

/** @brief @p host without its `:port` (an IPv6 literal keeps its brackets);
 *         empty if anything but a port follows the address. */
std::string_view
withoutPort
(
    std::string_view host
)
{
    if (host.starts_with('['))
    {
        const auto close = host.find(']');
        const bool bOnlyPort =
            (close != std::string_view::npos) &&
            (((close + 1U) == host.size()) || (host[close + 1U] == ':'));
        return bOnlyPort ? host.substr(0U, close + 1U) : std::string_view{};
    }
    const auto colon = host.rfind(':');
    return (colon == std::string_view::npos) ? host : host.substr(0U, colon);
}

bool
isIpv4Literal
(
    std::string_view host
)
{
    int    parts  = 0;
    size_t digits = 0U;
    for (const char c : host)
    {
        if (c == '.')
        {
            if (digits == 0U)
            {
                return false;
            }
            ++parts;
            digits = 0U;
        }
        else if ((c >= '0') && (c <= '9') && (digits < 3U))
        {
            ++digits;
        }
        else
        {
            return false;
        }
    }
    return (parts == 3) && (digits > 0U);
}

} // namespace

/* ==== Public Function Implementations ===================================== */

bool
WebOriginPolicy::isAllowedHost
(
    std::string_view host
)
{
    const std::string name = lower(withoutPort(host));
    if (name.empty())
    {
        return false;
    }
    if (name.starts_with('['))
    {
        return true; // an IPv6 literal
    }
    const bool bValidChars = std::ranges::all_of(
        name, [](unsigned char c)
        { return (std::isalnum(c) != 0) || (c == '-') || (c == '.'); }
    );
    if (!bValidChars)
    {
        return false;
    }
    return isIpv4Literal(name) || (name == "localhost") ||
           name.ends_with(".local") || (name.find('.') == std::string::npos);
}

bool
WebOriginPolicy::isAllowedUpgrade
(
    std::string_view host,
    std::string_view origin
)
{
    if (!isAllowedHost(host))
    {
        return false;
    }
    if (origin.empty())
    {
        return true; // not a browser
    }
    return lower(origin) == ("http://" + lower(host));
}

} // namespace vmxdeck::web_service
