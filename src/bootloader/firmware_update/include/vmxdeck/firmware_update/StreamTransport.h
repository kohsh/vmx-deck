/**
 * @file StreamTransport.h
 * @ingroup vmxdeck_firmware_update
 * @brief A ByteTransport over a serial port (the bootloader's USB CDC) or a
 *        TCP socket (an emulator's UART or USB bridge, such as Renode's).
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmxdeck/firmware_update/ByteTransport.h>

/* ==== Standard Library Includes =========================================== */
#include <cstdint>
#include <memory>
#include <string>

namespace vmxdeck::firmware_update
{

/** @brief A serial port or TCP socket, read with timeouts. */
class StreamTransport : public ByteTransport
{
  public:
    /**
     * @brief Opens @p spec: `tcp:HOST:PORT`, or a serial port (`/dev/cu.*`,
     *        `/dev/ttyACM0`, `COM7`).
     * @throws TransportClosed when it can't be opened.
     */
    static std::unique_ptr<StreamTransport> open(const std::string &spec);

    /**
     * @brief The "1200-baud touch": opens @p port at 1200 baud and closes it,
     *        which asks a running VMX Deck app to restart into its bootloader.
     * @throws TransportClosed when the port can't be opened.
     */
    static void touch1200(const std::string &port);

    ~StreamTransport() override;

    StreamTransport(const StreamTransport &)            = delete;
    StreamTransport &operator=(const StreamTransport &) = delete;
    StreamTransport(StreamTransport &&)                 = delete;
    StreamTransport &operator=(StreamTransport &&)      = delete;

    void write(std::span<const uint8_t> data) override;
    size_t
    read(std::span<uint8_t> buffer, std::chrono::milliseconds timeout) override;
    void sleep(std::chrono::milliseconds duration) override;

  private:
    struct Impl;

    explicit StreamTransport(std::unique_ptr<Impl> pImpl);

    std::unique_ptr<Impl> m_pImpl;
};

} // namespace vmxdeck::firmware_update
