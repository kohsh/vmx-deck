/**
 * @file PairingLink.h
 * @ingroup vmxdeck_host_service
 * @brief The link and QR code a host app shows for pairing a client.
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <cstdint>
#include <string>
#include <vector>

namespace vmxdeck::host_service
{

/** @brief A QR code's modules, row by row; 1 is dark. */
struct QrModules
{
    uint32_t             size = 0U; /**< Modules per side; 0 if none. */
    std::vector<uint8_t> modules;   /**< `size * size` entries. */
};

/**
 * @brief Builds the web mixer's pairing link: scanning it opens the page,
 *        which pairs with the code in the link.
 */
class PairingLink
{
  public:
    /**
     * @brief This computer's address on the local network (the IPv4 address
     *        of the interface with the default route), or empty if none.
     */
    [[nodiscard]] static std::string localNetworkAddress();

    /**
     * @brief `http://<address>:<port>/#pair=<code>&key=<fingerprint>`: the
     *        address phones on the network can reach when the web source is
     *        bound to `0.0.0.0`, else the bound address. The page pins the
     *        host key @p hostFingerprint (left out when empty).
     * @return Empty if @p port is 0 or no address is known.
     */
    [[nodiscard]] static std::string webUrl(
        const std::string &bindHost,
        uint16_t           port,
        const std::string &code,
        const std::string &hostFingerprint = {}
    );

    /** @brief @p text as a QR code (medium error correction). */
    [[nodiscard]] static QrModules qrCode(const std::string &text);

    /**
     * @brief @p qr drawn with Unicode half blocks, two rows per line, with
     *        a quiet zone, for a terminal with a dark background (light
     *        modules are drawn, dark ones left as background).
     */
    [[nodiscard]] static std::string terminalArt(const QrModules &qr);
};

} // namespace vmxdeck::host_service
