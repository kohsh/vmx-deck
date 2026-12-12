/**
 * @file WebOriginPolicy.h
 * @ingroup vmxdeck_web_service
 * @brief Which browsers may open the web mixer's WebSocket.
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <string_view>

namespace vmxdeck::web_service
{

/**
 * @brief Checks a WebSocket upgrade's `Host` and `Origin` headers.
 *
 * - **Host** must name this computer the way a person would: an IP address,
 *   `localhost`, a `.local` (mDNS) name or a single-label host name. That
 *   stops DNS rebinding, where a web site points its own domain at this
 *   host so that its pages count as same-origin.
 * - **Origin**, when present, must be this server (`http://` plus the
 *   `Host`). That stops cross-site WebSocket hijacking, where any page the
 *   user opens connects to the mixer through their browser. Clients that
 *   are not browsers send no `Origin`, and are allowed.
 */
class WebOriginPolicy
{
  public:
    /** @brief True if @p host (a `Host` header, port optional) is allowed. */
    [[nodiscard]] static bool isAllowedHost(std::string_view host);

    /**
     * @brief True if a WebSocket upgrade with these headers is allowed.
     * @param host   The `Host` header.
     * @param origin The `Origin` header; empty if absent.
     */
    [[nodiscard]] static bool
    isAllowedUpgrade(std::string_view host, std::string_view origin);
};

} // namespace vmxdeck::web_service
