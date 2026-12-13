/**
 * @file TcpSimServer.h
 * @brief Serves a SimDevice's bootloader on a local TCP port, the way an
 *        emulator bridges a UART or USB, so the real StreamTransport and the
 *        fwtool can drive it.
 */
#pragma once

/* ==== Application Includes ================================================ */
#include "SimDevice.h"

/* ==== Standard Library Includes =========================================== */
#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>

namespace vmxdeck::bltest
{

/** @brief One client at a time; the device runs on the server's thread. */
class TcpSimServer
{
  public:
    /** @brief Starts serving @p device on 127.0.0.1 at a free port. */
    explicit TcpSimServer(SimDevice &device);

    /** @brief Stops and joins the thread. */
    ~TcpSimServer();

    TcpSimServer(const TcpSimServer &)            = delete;
    TcpSimServer &operator=(const TcpSimServer &) = delete;
    TcpSimServer(TcpSimServer &&)                 = delete;
    TcpSimServer &operator=(TcpSimServer &&)      = delete;

    /** @brief The port it listens on. */
    [[nodiscard]] uint16_t port() const
    {
        return m_port;
    }

  private:
    struct Impl;

    void serve();

    SimDevice            &m_device;
    std::unique_ptr<Impl> m_pImpl;
    uint16_t              m_port = 0;
    std::atomic<bool>     m_bStop{false};
    std::thread           m_thread;
};

} // namespace vmxdeck::bltest
