/**
 * @file ClientHostStatus.h
 * @ingroup vmxdeck_host_service
 * @brief Status types of `vmxdeck::host_service::ClientHost`: its sources, its
 *        clients, and the events that report changes to them.
 *
 * Plain value types (strings, vectors, enums, integers) with light includes,
 * so the native apps can bind them directly; C++/CLI code in particular
 * cannot include the threading headers the host itself uses.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmxdeck/server/ServerSessionStats.h>

/* ==== Standard Library Includes =========================================== */
#include <cstdint>
#include <string>
#include <vector>

namespace vmxdeck::host_service
{

/* ==== Status ============================================================== */

/** @brief State of the serial source. */
enum class SerialSourceState : uint8_t
{
    Off,              /**< Disabled, or the host is stopped. */
    WaitingForDevice, /**< On, but no serial link is up. */
    Serving,          /**< At least one serial link is up. */
};

/** @brief State of the TCP source. */
enum class TcpSourceState : uint8_t
{
    Off,       /**< Disabled, or the host is stopped. */
    Listening, /**< Accepting clients on `TcpSourceStatus::endpoint`. */
    Error,     /**< Could not listen; see `TcpSourceStatus::error`. */
};

/** @brief Status of the serial source. */
struct SerialSourceStatus
{
    SerialSourceState state = SerialSourceState::Off; /**< State. */
    /** @brief `serial://auto@<baud>` or `serial://<port>@<baud>`. */
    std::string endpoint;
};

/** @brief Status of the TCP source. */
struct TcpSourceStatus
{
    TcpSourceState state = TcpSourceState::Off; /**< State. */
    std::string    endpoint; /**< `tcp://<host>:<port>` once listening. */
    std::string    error;    /**< Why listening failed (`Error`). */
};

/** @brief State of the web source (the same states as TCP's). */
using WebSourceState = TcpSourceState;

/** @brief Status of the web source: `endpoint` is `http://<host>:<port>`. */
using WebSourceStatus = TcpSourceStatus;

/** @brief How a client reaches the host. */
enum class ClientKind : uint8_t
{
    Serial, /**< A VMX Deck device on a serial port. */
    Tcp,    /**< A TCP client. */
    Web,    /**< A browser, over WebSocket. */
};

/** @brief Where one client is in its connection. */
enum class ClientState : uint8_t
{
    WaitingForLink, /**< Serial port not open yet (or reopening). */
    LinkUp,         /**< Port open or client accepted; no handshake yet. */
    Connected,      /**< Handshake done; the client is live. */
};

/** @brief Status of one client. */
struct ClientStatus
{
    uint64_t    id    = 0U;                 /**< Unique for the host's life. */
    ClientKind  kind  = ClientKind::Serial; /**< Serial or TCP. */
    ClientState state = ClientState::WaitingForLink; /**< Connection state. */
    std::string endpoint; /**< `serial://<port>@<baud>`, or the peer's
                               `tcp://<address>:<port>` or
                               `ws://<address>:<port>`. */
    /** @brief The USB device, for an auto-detected serial port. */
    std::string deviceDescription;
    /** @brief The serial port's OS path (`/dev/cu.usbmodem…`, `COM5`);
     *         empty for network clients. */
    std::string port;
    /** @brief The USB product string of an auto-detected deck. */
    std::string usbProduct;
    /** @brief Its USB serial number (a deck's is from its chip's unique
     *         ID, so it names that deck). */
    std::string usbSerialNumber;
    uint32_t    epoch = 0U; /**< Session epoch of the last handshake. */
    /** @brief The paired device this client authenticated as (empty for
     *         unauthenticated clients: serial, and loopback without a
     *         token). */
    std::string pairedDeviceId;
    std::string pairedDeviceName; /**< That device's name. */
    /** @brief The name a network client gave when it asked to pair without
     *         a code (`VMXDECK_MSG_PAIR_REQUEST`); non-empty while it waits
     *         for `ClientHost::approveClient()`. */
    std::string pairingRequestName;
    std::string lastReason; /**< Why the last session or link ended. */
    /** @brief `VMXDECK_CLIENT_CAP_*` bits the client sent (in
     *         `CLIENT_HELLO` or `CLIENT_INFO`); `VMXDECK_CLIENT_CAP_BOOTLOADER`
     *         means a deck can update over its USB port. */
    uint32_t clientCapabilities = 0U;
    /** @brief The client's firmware version from `CLIENT_INFO` (major << 24
     *         | minor << 16 | patch); 0 until (or unless) it says. */
    uint32_t firmwareVersion = 0U;
    /** @brief Its bootloader's version, the same way; 0 without one. */
    uint32_t bootloaderVersion = 0U;
    /** @brief Its board ID from `CLIENT_INFO` (`boardName()` names it); 0
     *         until it says, or from firmware that doesn't. */
    uint32_t boardId = 0U;
    /** @brief A deck that runs under its bootloader
     *         (`VMXDECK_CLIENT_CAP_BOOTLOADER`), so
     *         `ClientHost::updateFirmware()` can update it. */
    bool bHasBootloader = false;
    /** @brief Its image is confirmed (`VMXDECK_CLIENT_CAP_CONFIRMED`); false
     *         while on trial, or without a bootloader. */
    bool bConfirmed = false;
    /** @brief Frame and command counters (filled in by `snapshot()`). */
    vmxdeck::server::ServerSessionStats stats;
};

/** @brief Where a deck's firmware update is (`ClientHost::updateFirmware()`). */
enum class FirmwareUpdateStep : uint8_t
{
    Idle,                 /**< None has run since the host started. */
    Starting,             /**< Pausing the serial source. */
    Restarting,           /**< Asking the deck to restart into update mode. */
    WaitingForBootloader, /**< Waiting for the deck's bootloader. */
    Checking,             /**< The bootloader checks the package. */
    WaitingForConsent,    /**< Someone must press the deck's button. */
    Erasing,              /**< Erasing the old firmware. */
    Writing,              /**< Writing (see `FirmwareUpdateStatus::percent`). */
    Verifying,            /**< Checking what was written. */
    WaitingForDeck,       /**< The new firmware is starting. */
    Succeeded,            /**< Done: the deck runs the new firmware. */
    Failed,               /**< Stopped; see `FirmwareUpdateStatus::message`. */
};

/** @brief The last (or current) firmware update. */
struct FirmwareUpdateStatus
{
    FirmwareUpdateStep step = FirmwareUpdateStep::Idle; /**< Where it is. */
    uint64_t    clientId    = 0U; /**< The deck's client, when it started. */
    std::string port;             /**< The deck's serial port. */
    std::string version;          /**< The firmware being installed. */
    uint8_t     percent = 0U;     /**< Of the whole update, 0-100. */
    std::string message;          /**< The outcome, for people. */
};

/** @brief Whether @p step is an update in progress. */
[[nodiscard]] inline bool
isFirmwareUpdateRunning(
    FirmwareUpdateStep step
)
{
    return (step != FirmwareUpdateStep::Idle) &&
           (step != FirmwareUpdateStep::Succeeded) &&
           (step != FirmwareUpdateStep::Failed);
}

/** @brief Everything a `ClientHost` is doing right now. */
struct ClientHostSnapshot
{
    SerialSourceStatus        serial;         /**< Serial source. */
    TcpSourceStatus           tcp;            /**< TCP source. */
    WebSourceStatus           web;            /**< Web source. */
    std::vector<ClientStatus> clients;        /**< Clients, oldest first. */
    FirmwareUpdateStatus      firmwareUpdate; /**< The last firmware update. */
};

/** @brief What changed in a `ClientHostEvent`. */
enum class ClientHostEventKind : uint8_t
{
    SerialSourceChanged, /**< `ClientHostEvent::serial` is the new status. */
    TcpSourceChanged,    /**< `ClientHostEvent::tcp` is the new status. */
    WebSourceChanged,    /**< `ClientHostEvent::web` is the new status. */
    ClientAdded,         /**< `ClientHostEvent::client` appeared. */
    ClientUpdated,       /**< `ClientHostEvent::client` changed. */
    ClientRemoved,       /**< `ClientHostEvent::client` is gone. */
    /** @brief The paired devices or the pairing code changed; re-read them
     *         from the `vmxdeck::client_auth::PairingStore`. */
    PairingChanged,
    /** @brief `ClientHostEvent::firmwareUpdate` is the update's new status. */
    FirmwareUpdateChanged,
    /** @brief Events were dropped because nobody took them; re-read
     *         `ClientHost::snapshot()`. */
    Resync,
};

/** @brief One change, carrying the complete new record. */
struct ClientHostEvent
{
    ClientHostEventKind kind = ClientHostEventKind::Resync; /**< Kind. */
    SerialSourceStatus  serial; /**< For `SerialSourceChanged`. */
    TcpSourceStatus     tcp;    /**< For `TcpSourceChanged`. */
    WebSourceStatus     web;    /**< For `WebSourceChanged`. */
    ClientStatus        client; /**< For the client events. */
    /** @brief For `FirmwareUpdateChanged`. */
    FirmwareUpdateStatus firmwareUpdate;
};

} // namespace vmxdeck::host_service
