/**
 * @file ByteTransport.h
 * @brief The byte stream the updater talks to a bootloader over.
 *
 * @defgroup vmxdeck_firmware_update Firmware Update (C++20)
 * @brief Host side of firmware updates: firmware packages, the bootloader
 * protocol client and the update procedure, over any byte stream (a serial
 * port, the Renode USB socket, or the in-process simulator).
 * @{
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace vmxdeck::firmware_update
{

/** @brief The byte stream is gone (port closed, device unplugged). */
class TransportClosed : public std::runtime_error
{
  public:
    using std::runtime_error::runtime_error;
};

/** @brief A bidirectional byte stream to one bootloader. */
class ByteTransport
{
  public:
    virtual ~ByteTransport() = default;

    /**
     * @brief Sends all of @p data.
     * @throws TransportClosed when the stream is gone.
     */
    virtual void write(std::span<const uint8_t> data) = 0;

    /**
     * @brief Reads what has arrived, waiting up to @p timeout for anything.
     * @return Bytes read into @p buffer; 0 on timeout.
     * @throws TransportClosed when the stream is gone.
     */
    virtual size_t
    read(std::span<uint8_t> buffer, std::chrono::milliseconds timeout) = 0;

    /** @brief Waits @p duration (the simulator advances its clock instead). */
    virtual void sleep(std::chrono::milliseconds duration) = 0;
};

} // namespace vmxdeck::firmware_update

/** @} */
