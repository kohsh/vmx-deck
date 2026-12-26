/**
 * @file ClientHostTypes.h
 * @ingroup vmxdeck_host_service
 * @brief Configuration types of `vmxdeck::host_service::ClientHost` (and, through
 *        `ClientHostStatus.h`, its status types).
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/link/pairing/HostKey.h>
#include <embr/link/pairing/PairingStore.h>
#include <embr/link/serial/SerialDiscovery.h>
#include <vmxdeck/host_service/ClientHostStatus.h>
#include <vmxdeck/host_service/DeckFirmwareUpdate.h>
#include <vmxdeck/web_service/WebListener.h>

/* ==== Standard Library Includes =========================================== */
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace vmxdeck::host_service
{

/* ==== Configuration ======================================================= */

/** @brief The serial client source. */
struct SerialSourceConfig
{
    bool bEnabled = false; /**< Serve VMX Deck devices over serial. */
    /** @brief A fixed port path; empty serves every port that identifies
     *         itself as a VMX Deck device (USB strings in `usb_identity.h`). */
    std::string port;
    uint32_t    baudRate = 115200U; /**< Baud rate for every serial port. */
    /** @brief How often the port list is re-read for plugged devices. */
    std::chrono::milliseconds pollInterval = std::chrono::milliseconds(500);
    /** @brief Port lister; empty means the OS's. Tests replace it. */
    std::function<std::vector<embr::link::SerialPortInfo>()> enumerator;
};

/** @brief The TCP client source. */
struct TcpSourceConfig
{
    bool        bEnabled = false;       /**< Serve clients over TCP. */
    std::string bindHost = "127.0.0.1"; /**< `0.0.0.0` serves the network. */
    uint16_t    port     = 0U;          /**< 0 picks an ephemeral port. */
    size_t      maxConnections = 8U;    /**< Live TCP clients allowed. */
    /** @brief Custom connection source replacing `embr::link::TcpListener` when
     *         set (tests). Receives the accept callback when the TCP source
     *         starts and returns false if starting failed. Like the listener,
     *         it keeps to `maxConnections` itself. */
    std::function<
        bool(std::function<void(std::shared_ptr<embr::link::ITransport>)>)>
        acceptor = {};
};

/** @brief The web source: the mixer page over HTTP, clients over WebSocket. */
struct WebSourceConfig
{
    bool        bEnabled       = false;     /**< Serve the page and `/ws`. */
    std::string bindHost       = "0.0.0.0"; /**< The local network by default;
                                           `127.0.0.1` keeps it on this host. */
    uint16_t    port           = 0U;        /**< 0 picks an ephemeral port. */
    size_t      maxConnections = 8U; /**< Live WebSocket clients allowed. */
    /** @brief The page's files; unset serves only `/ws`. */
    vmxdeck::web_service::WebAssetLookup assets;
};

/** @brief Everything a `ClientHost` serves, and how. */
struct ClientHostConfig
{
    SerialSourceConfig serial; /**< Serial source (off by default). */
    TcpSourceConfig    tcp;    /**< TCP source (off by default). */
    WebSourceConfig    web;    /**< Web source (off by default). */
    /** @brief The paired clients and pairing code; null: no client can
     *         pair, so with `bRequirePairing` only loopback and serial
     *         clients get in. */
    std::shared_ptr<embr::link::PairingStore> pPairing;
    /** @brief Network clients (TCP and web, except from this computer) must
     *         authenticate or pair before anything else, over the secure
     *         channel when there is a host key. */
    bool bRequirePairing = true;
    /** @brief The host's secure-channel key; null: network clients speak
     *         plain wire frames (tests). */
    std::shared_ptr<const embr::link::HostKey> pHostKey;
    /** @brief Peak period used when a client asks for 0. */
    std::chrono::milliseconds defaultPeakPeriod =
        std::chrono::milliseconds(125);
    /** @brief The highest volume clients may set; see
     *         `ServerSessionConfig::maxVolume`. */
    float maxVolume = 1.0F;
    /** @brief Client inactivity timeout (`0ms` disables it). */
    std::chrono::milliseconds heartbeatTimeout =
        std::chrono::milliseconds(3000);
    /** @brief Optional monotonic clock passed to every `ServerSession`; empty
     *         uses `std::chrono::steady_clock::now()`. */
    std::function<std::chrono::steady_clock::time_point()> clock = {};
    /** @brief When true, sessions run no housekeeping threads; call
     *         `ClientHost::runHousekeeping()` to drive timeouts and peak
     *         flushes by hand. */
    bool bManualHousekeeping = false;
    /** @brief Optional sink for the host's and every session's log lines.
     *         Called from several threads; must be thread-safe. */
    std::function<void(const std::string &)> logCallback;
    /** @brief How `ClientHost::updateFirmware()` reaches a deck's bootloader
     *         (its `port` is ignored). Empty hooks mean the real ones, and an
     *         empty port lister means `SerialSourceConfig::enumerator`'s.
     *         Tests replace them. */
    DeckFirmwareUpdateConfig firmwareUpdate;
};

} // namespace vmxdeck::host_service
