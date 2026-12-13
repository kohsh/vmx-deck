/**
 * @file BootloaderClient.h
 * @ingroup vmxdeck_firmware_update
 * @brief Typed requests to a bootloader (protocol v1) over a ByteTransport.
 *
 * Each request waits for the response with its sequence number. Requests the
 * protocol makes idempotent (`GET_INFO`, `WRITE`, `FINISH`, `STATUS`,
 * `ABORT`) are retried when no response comes; `BEGIN` and `REBOOT` are not,
 * because their effects start at once.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmxdeck/bootloader_protocol/bl_frame.h>
#include <vmxdeck/bootloader_protocol/bl_info.h>
#include <vmxdeck/firmware_update/ByteTransport.h>

/* ==== Standard Library Includes =========================================== */
#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>

namespace vmxdeck::firmware_update
{

/** @brief No response came after every retry. */
class ResponseTimeout : public std::runtime_error
{
  public:
    using std::runtime_error::runtime_error;
};

/** @brief A response that doesn't parse (too short for its command). */
class BadResponse : public std::runtime_error
{
  public:
    using std::runtime_error::runtime_error;
};

/** @brief `GET_INFO`'s answer. */
struct BootloaderInfo
{
    vmxDeckBlInfo_t prefix{};
    /** @brief The slot's header from the TLVs (empty if absent). */
    std::vector<uint8_t> slotHeader;
    /** @brief Key IDs the bootloader holds. */
    std::vector<uint8_t> keyIds;
    /** @brief Crash counter and last fault, if reported. */
    uint8_t  crashCount = 0;
    uint32_t lastFault  = 0;
    /** @brief Reset cause bits, if reported. */
    uint32_t resetCause = 0;
};

/** @brief `STATUS`'s answer. */
struct BootloaderStatus
{
    vmxDeckBlState_t     state     = VMXDECK_BL_STATE_IDLE;
    vmxDeckBlOperation_t operation = VMXDECK_BL_OP_NONE;
    uint32_t             done      = 0;
    uint32_t             total     = 0;
    /** @brief The last error (#vmxDeckBlStatus_t; OK if none). */
    vmxDeckBlStatus_t lastError = VMXDECK_BL_OK;
};

/** @brief A status plus a command's extra value. */
template <typename T> struct Reply
{
    vmxDeckBlStatus_t status = VMXDECK_BL_OK;
    T                 value{};

    [[nodiscard]] bool ok() const
    {
        return status == VMXDECK_BL_OK;
    }
};

/** @brief Timeouts and retries. */
struct ClientOptions
{
    /** @brief How long to wait for a response. */
    std::chrono::milliseconds responseTimeout{500};
    /** @brief How long to wait for `FINISH` (it hashes the whole slot). */
    std::chrono::milliseconds finishTimeout{5000};
    /** @brief Attempts for idempotent requests. */
    int attempts = 5;
};

/** @brief Typed requests to one bootloader. */
class BootloaderClient
{
  public:
    explicit BootloaderClient(
        ByteTransport &transport,
        ClientOptions  options = {}
    );
    ~BootloaderClient();

    BootloaderClient(const BootloaderClient &)            = delete;
    BootloaderClient &operator=(const BootloaderClient &) = delete;

    /** @brief `GET_INFO`. @throws ResponseTimeout, BadResponse, TransportClosed */
    Reply<BootloaderInfo> getInfo();

    /** @brief `BEGIN`; the value is true when the upload resumed. */
    Reply<bool> begin(std::span<const uint8_t, 256> header, uint8_t flags);

    /** @brief `WRITE`; the value is the bytes accepted. */
    Reply<uint32_t> write(uint32_t offset, std::span<const uint8_t> data);

    /** @brief `FINISH`; the value is the policy (#VMXDECK_BL_POLICY_SIGNED, …). */
    Reply<uint8_t> finish();

    /** @brief `STATUS`. */
    Reply<BootloaderStatus> status();

    /** @brief `ABORT`. */
    vmxDeckBlStatus_t abort();

    /** @brief `REBOOT`; the device resets after answering. */
    vmxDeckBlStatus_t reboot(uint8_t mode);

    /**
     * @brief Sends any request and returns the raw response payload (status
     *        byte first). For tests and future commands.
     */
    std::vector<uint8_t> request(
        uint8_t                   command,
        std::span<const uint8_t>  payload,
        std::chrono::milliseconds timeout,
        int                       attempts
    );

    /** @brief The transport. */
    [[nodiscard]] ByteTransport &transport()
    {
        return m_transport;
    }

  private:
    struct Impl;

    ByteTransport        &m_transport;
    ClientOptions         m_options;
    std::unique_ptr<Impl> m_pImpl;
};

} // namespace vmxdeck::firmware_update
