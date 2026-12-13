/**
 * @file TcpSimServer.cpp
 * @brief A TCP bridge onto a SimDevice.
 */

/* ==== Application Includes ================================================ */
#include "TcpSimServer.h"

/* ==== Library Includes ==================================================== */
#include <asio.hpp>

/* ==== Standard Library Includes =========================================== */
#include <array>
#include <chrono>
#include <vector>

namespace vmxdeck::bltest
{

struct TcpSimServer::Impl
{
    asio::io_context        io;
    asio::ip::tcp::acceptor acceptor{
        io, asio::ip::tcp::endpoint(asio::ip::address_v4::loopback(), 0)};
};

TcpSimServer::TcpSimServer
(
    SimDevice &device
)
: m_device(device), m_pImpl(std::make_unique<Impl>())
{
    m_port = m_pImpl->acceptor.local_endpoint().port();
    m_pImpl->acceptor.non_blocking(true);
    m_thread = std::thread([this] { serve(); });
}

TcpSimServer::~TcpSimServer()
{
    m_bStop = true;
    m_thread.join();
}

void
TcpSimServer::serve()
{
    std::array<uint8_t, 2048> buffer{};
    while (!m_bStop)
    {
        asio::ip::tcp::socket socket(m_pImpl->io);
        asio::error_code      ec;
        m_pImpl->acceptor.accept(socket, ec);
        if (ec)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            continue;
        }
        socket.non_blocking(true);
        while (!m_bStop)
        {
            // One simulated millisecond per pass, after delivering what arrived.
            const size_t n = socket.read_some(asio::buffer(buffer), ec);
            if (ec == asio::error::eof || ec == asio::error::connection_reset)
            {
                break;
            }
            if (n > 0)
            {
                m_device.hostWrite(buffer.data(), n);
            }
            m_device.tick();
            auto &queue = m_device.toHost();
            if (!queue.empty())
            {
                const std::vector<uint8_t> out(queue.begin(), queue.end());
                queue.clear();
                socket.non_blocking(false);
                asio::write(socket, asio::buffer(out), ec);
                socket.non_blocking(true);
            }
            if (n == 0)
            {
                std::this_thread::sleep_for(std::chrono::microseconds(50));
            }
        }
    }
}

} // namespace vmxdeck::bltest
