/**
 * @file PairingLink.cpp
 * @brief Pairing links and their QR codes (Nayuki's qrcodegen).
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/host_service/PairingLink.h>

/* ==== Third-Party Includes ================================================ */
#include <asio.hpp>
#include <qrcodegen.hpp>

/* ==== Standard Library Includes =========================================== */
#include <exception>

namespace vmxdeck::host_service
{

/* ==== Public Function Implementations ===================================== */

std::string
PairingLink::localNetworkAddress()
{
    // Connecting a UDP socket sends nothing; it only picks the interface
    // the OS would route through, whose address is the one to show.
    try
    {
        asio::io_context      io;
        asio::ip::udp::socket socket(io);
        socket.connect(
            asio::ip::udp::endpoint(asio::ip::make_address("192.0.2.1"), 9U)
        );
        const auto address = socket.local_endpoint().address();
        if (address.is_unspecified() || address.is_loopback())
        {
            return {};
        }
        return address.to_string();
    }
    catch (const std::exception &)
    {
        return {}; // no network
    }
}

std::string
PairingLink::webUrl
(
    const std::string &bindHost,
    uint16_t           port,
    const std::string &code,
    const std::string &hostFingerprint
)
{
    if (port == 0U)
    {
        return {};
    }
    std::string host = bindHost;
    if (host.empty() || (host == "0.0.0.0") || (host == "::"))
    {
        host = localNetworkAddress();
    }
    if (host.empty())
    {
        return {};
    }
    if (host.find(':') != std::string::npos)
    {
        host = "[" + host + "]"; // an IPv6 address
    }
    std::string url =
        "http://" + host + ":" + std::to_string(port) + "/#pair=" + code;
    if (!hostFingerprint.empty())
    {
        url += "&key=" + hostFingerprint;
    }
    return url;
}

QrModules
PairingLink::qrCode
(
    const std::string &text
)
{
    QrModules out;
    try
    {
        const auto qr = qrcodegen::QrCode::encodeText(
            text.c_str(), qrcodegen::QrCode::Ecc::MEDIUM
        );
        const auto size = static_cast<uint32_t>(qr.getSize());
        out.size        = size;
        out.modules.resize(static_cast<size_t>(size) * size);
        for (uint32_t y = 0U; y < size; ++y)
        {
            for (uint32_t x = 0U; x < size; ++x)
            {
                out.modules[(static_cast<size_t>(y) * size) + x] =
                    qr.getModule(static_cast<int>(x), static_cast<int>(y)) ? 1U
                                                                           : 0U;
            }
        }
    }
    catch (const std::exception &)
    {
        return {}; // too long to encode
    }
    return out;
}

std::string
PairingLink::terminalArt
(
    const QrModules &qr
)
{
    constexpr int kQuiet = 2;
    const int     size   = static_cast<int>(qr.size);
    const auto    dark   = [&qr, size](int x, int y)
    {
        if ((x < 0) || (y < 0) || (x >= size) || (y >= size))
        {
            return false;
        }
        return qr.modules
                   [(static_cast<size_t>(y) * qr.size) +
                    static_cast<size_t>(x)] != 0U;
    };
    std::string art;
    for (int y = -kQuiet; y < (size + kQuiet); y += 2)
    {
        for (int x = -kQuiet; x < (size + kQuiet); ++x)
        {
            const bool bTop    = dark(x, y);
            const bool bBottom = dark(x, y + 1);
            // Light background: print what is light.
            if (bTop && bBottom)
            {
                art += ' ';
            }
            else if (bTop)
            {
                art += "▄"; // lower half light
            }
            else if (bBottom)
            {
                art += "▀"; // upper half light
            }
            else
            {
                art += "█";
            }
        }
        art += '\n';
    }
    return art;
}

} // namespace vmxdeck::host_service
