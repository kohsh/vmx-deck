/**
 * @file df07_origin.cpp
 * @brief DF-07 fuzzer: `WebOriginPolicy::isAllowedHost()` and
 *        `isAllowedUpgrade()` compared against an independent strict parser.
 */

/* ==== Library Includes ==================================================== */
#include <fuzzer/FuzzedDataProvider.h>
#include <vmxdeck/web_service/WebOriginPolicy.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using vmxdeck::web_service::WebOriginPolicy;

constexpr std::array<std::string_view, 26U> kDictionary = {
    "",
    "127.0.0.1",
    "127.0.0.1:8080",
    "192.168.1.20:8080",
    "999.999.999.999",
    "[::1]",
    "[::1]:8080",
    "[::ffff:127.0.0.1]:80",
    "[evil.example.com]",
    "[::1].evil.example.com",
    "localhost",
    "localhost:8080",
    "localhost:0",
    "localhost:65536",
    "localhost:evil",
    "studio-mac.local:8080",
    "STUDIO-PC:8080",
    ".local",
    "a..local",
    "evil.example.com",
    "evil.example.com:8080",
    "http://127.0.0.1:8080",
    "http://localhost:8080",
    "https://localhost:8080",
    "http://evil.example.com",
    "null",
};

char
asciiLower
(
    char c
)
{
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

bool
strictEqualIgnoreCase
(
    std::string_view a,
    std::string_view b
)
{
    if (a.size() != b.size())
    {
        return false;
    }
    for (size_t i = 0U; i < a.size(); ++i)
    {
        if (asciiLower(a[i]) != asciiLower(b[i]))
        {
            return false;
        }
    }
    return true;
}

bool
strictParsePort
(
    std::string_view s
)
{
    if (s.empty() || (s.size() > 5U))
    {
        return false;
    }
    uint32_t port = 0U;
    for (const char c : s)
    {
        if ((c < '0') || (c > '9'))
        {
            return false;
        }
        port = (port * 10U) + static_cast<uint32_t>(c - '0');
    }
    return (port >= 1U) && (port <= 65535U);
}

bool
strictParseIpv4
(
    std::string_view s
)
{
    std::vector<std::string_view> octets;
    size_t                        pos = 0U;
    while (true)
    {
        const size_t dot = s.find('.', pos);
        if (dot == std::string_view::npos)
        {
            octets.push_back(s.substr(pos));
            break;
        }
        octets.push_back(s.substr(pos, dot - pos));
        pos = dot + 1U;
    }
    if (octets.size() != 4U)
    {
        return false;
    }
    for (const auto o : octets)
    {
        if (o.empty() || (o.size() > 3U))
        {
            return false;
        }
        uint32_t val = 0U;
        for (const char c : o)
        {
            if ((c < '0') || (c > '9'))
            {
                return false;
            }
            val = (val * 10U) + static_cast<uint32_t>(c - '0');
        }
        if (val > 255U)
        {
            return false;
        }
    }
    return true;
}

bool
strictCountIpv6Side
(
    std::string_view side,
    bool             bAllowIpv4,
    size_t          &outGroups
)
{
    if (side.empty())
    {
        return true;
    }
    size_t pos = 0U;
    while (true)
    {
        const size_t colon = side.find(':', pos);
        const auto   seg   = (colon == std::string_view::npos)
                                 ? side.substr(pos)
                                 : side.substr(pos, colon - pos);
        if (seg.empty())
        {
            return false;
        }
        if (seg.find('.') != std::string_view::npos)
        {
            if (!bAllowIpv4 || (colon != std::string_view::npos) ||
                !strictParseIpv4(seg))
            {
                return false;
            }
            outGroups += 2U;
            return true;
        }
        if (seg.size() > 4U)
        {
            return false;
        }
        const bool bAllHex = std::ranges::all_of(
            seg,
            [](char c)
            {
                return ((c >= '0') && (c <= '9')) ||
                       ((c >= 'a') && (c <= 'f')) || ((c >= 'A') && (c <= 'F'));
            }
        );
        if (!bAllHex)
        {
            return false;
        }
        ++outGroups;
        if (colon == std::string_view::npos)
        {
            return true;
        }
        pos = colon + 1U;
    }
}

bool
strictParseIpv6
(
    std::string_view s
)
{
    if (s.empty())
    {
        return false;
    }
    const size_t dbl = s.find("::");
    if ((dbl != std::string_view::npos) &&
        (s.find("::", dbl + 2U) != std::string_view::npos))
    {
        return false;
    }
    size_t groups = 0U;
    if (dbl != std::string_view::npos)
    {
        const auto left  = s.substr(0U, dbl);
        const auto right = s.substr(dbl + 2U);
        if (!strictCountIpv6Side(left, right.empty(), groups) ||
            !strictCountIpv6Side(right, true, groups))
        {
            return false;
        }
        return groups < 8U;
    }
    return strictCountIpv6Side(s, true, groups) && (groups == 8U);
}

bool
strictValidDnsHost
(
    std::string_view addr
)
{
    std::vector<std::string_view> labels;
    size_t                        pos = 0U;
    while (true)
    {
        const size_t           dot   = addr.find('.', pos);
        const std::string_view label = (dot == std::string_view::npos)
                                           ? addr.substr(pos)
                                           : addr.substr(pos, dot - pos);
        if (label.empty() || (label.size() > 63U) || (label.front() == '-') ||
            (label.back() == '-'))
        {
            return false;
        }
        const bool bAllValid = std::ranges::all_of(
            label,
            [](char c)
            {
                return ((c >= 'a') && (c <= 'z')) ||
                       ((c >= 'A') && (c <= 'Z')) ||
                       ((c >= '0') && (c <= '9')) || (c == '-');
            }
        );
        if (!bAllValid)
        {
            return false;
        }
        labels.push_back(label);
        if (dot == std::string_view::npos)
        {
            break;
        }
        pos = dot + 1U;
    }
    if (labels.size() == 1U)
    {
        return std::ranges::any_of(
            labels[0], [](char c) { return (c < '0') || (c > '9'); }
        );
    }
    return strictEqualIgnoreCase(labels.back(), "local");
}

bool
strictIsAllowedHost
(
    std::string_view host
)
{
    if (host.empty())
    {
        return false;
    }
    if (host.front() == '[')
    {
        const size_t close = host.find(']');
        if (close == std::string_view::npos)
        {
            return false;
        }
        const auto rest = host.substr(close + 1U);
        if (!rest.empty() &&
            ((rest.front() != ':') || !strictParsePort(rest.substr(1U))))
        {
            return false;
        }
        return strictParseIpv6(host.substr(1U, close - 1U));
    }
    if ((host.find('[') != std::string_view::npos) ||
        (host.find(']') != std::string_view::npos))
    {
        return false;
    }
    std::string_view addr = host;
    const size_t     col  = host.find(':');
    if (col != std::string_view::npos)
    {
        if ((host.find(':', col + 1U) != std::string_view::npos) ||
            !strictParsePort(host.substr(col + 1U)))
        {
            return false;
        }
        addr = host.substr(0U, col);
    }
    if (addr.empty())
    {
        return false;
    }
    return strictParseIpv4(addr) || strictValidDnsHost(addr);
}

bool
strictIsAllowedUpgrade
(
    std::string_view host,
    std::string_view origin
)
{
    if (!strictIsAllowedHost(host))
    {
        return false;
    }
    if (origin.empty())
    {
        return true;
    }
    if (!origin.starts_with("http://") &&
        !strictEqualIgnoreCase(
            origin.substr(0U, std::min<size_t>(origin.size(), 7U)), "http://"
        ))
    {
        return false;
    }
    return (origin.size() > 7U) &&
           strictEqualIgnoreCase(origin.substr(7U), host);
}

std::string
buildCandidate
(
    FuzzedDataProvider &fdp
)
{
    const auto mode = fdp.ConsumeIntegralInRange<uint8_t>(0U, 2U);
    if (mode == 0U)
    {
        return fdp.ConsumeRandomLengthString(64U);
    }
    std::string s(
        kDictionary
            [fdp.ConsumeIntegralInRange<size_t>(0U, kDictionary.size() - 1U)]
    );
    if (mode == 2U)
    {
        const auto muts = fdp.ConsumeIntegralInRange<size_t>(1U, 4U);
        for (size_t i = 0U; (i < muts) && (fdp.remaining_bytes() > 0U); ++i)
        {
            const auto kind = fdp.ConsumeIntegralInRange<uint8_t>(0U, 2U);
            if ((kind == 0U) && !s.empty())
            {
                const auto idx =
                    fdp.ConsumeIntegralInRange<size_t>(0U, s.size() - 1U);
                s[idx] = fdp.ConsumeIntegral<char>();
            }
            else if (kind == 1U)
            {
                s += fdp.ConsumeRandomLengthString(12U);
            }
            else if (!s.empty())
            {
                const auto idx =
                    fdp.ConsumeIntegralInRange<size_t>(0U, s.size() - 1U);
                s.erase(idx, 1U);
            }
        }
    }
    return s;
}

/** @brief True if @p host names a machine on the internet: what a web site has,
 *         and what a DNS rebinding attack arrives under. */
bool
isPublicName
(
    std::string_view host
)
{
    if (host.starts_with('['))
    {
        const auto close = host.find(']');
        return (close == std::string_view::npos) ||
               (((close + 1U) < host.size()) && (host[close + 1U] != ':'));
    }
    const auto addr = host.substr(0U, host.rfind(':'));
    const bool bDot = addr.find('.') != std::string_view::npos;
    const bool bNumeric =
        addr.find_first_not_of("0123456789.") == std::string_view::npos;
    const bool bLocal =
        (addr.size() >= 6U) &&
        strictEqualIgnoreCase(addr.substr(addr.size() - 6U), ".local");
    return bDot && !bNumeric && !bLocal;
}

/* The policy lies between two rules: every host that is well formed and local
 * gets in, and no public name does. What is neither (`999.1.1.1`) can't be a
 * web site, so either answer will do. */
void
checkPair
(
    std::string_view host,
    std::string_view origin
)
{
    const bool bHost = WebOriginPolicy::isAllowedHost(host);
    if ((strictIsAllowedHost(host) && !bHost) || (bHost && isPublicName(host)))
    {
        std::abort();
    }

    const bool bUpgrade = WebOriginPolicy::isAllowedUpgrade(host, origin);
    if (strictIsAllowedUpgrade(host, origin) && !bUpgrade)
    {
        std::abort();
    }
    // A browser always says where the page came from: it must be this host.
    if (bUpgrade &&
        (!bHost || (!origin.empty() &&
                    !strictEqualIgnoreCase(
                        origin, std::string("http://") + std::string(host)
                    ))))
    {
        std::abort();
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput // NOLINT(readability-identifier-naming)
    (
        const uint8_t *pData,
        size_t         size
    )
{
    FuzzedDataProvider fdp(pData, size);
    const std::string  host   = buildCandidate(fdp);
    const std::string  origin = buildCandidate(fdp);
    checkPair(host, origin);
    checkPair(host, "http://" + host);
    checkPair(host, "http://" + host + ".evil.com");
    return 0;
}
