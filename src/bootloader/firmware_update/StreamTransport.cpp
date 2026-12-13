/**
 * @file StreamTransport.cpp
 * @ingroup vmxdeck_firmware_update
 * @brief Serial and TCP byte streams with asio, read with timeouts.
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/firmware_update/StreamTransport.h>

#include <asio.hpp>

/* ==== Standard Library Includes =========================================== */
#include <memory>
#include <thread>

namespace vmxdeck::firmware_update
{

/* ==== Forward Declarations ================================================ */

namespace
{

constexpr std::string_view kTcpPrefix = "tcp:";

/** @brief `COM10` and above need the device namespace on Windows; harmless elsewhere. */
std::string
serialPath
(
    const std::string &port
)
{
    if (port.size() > 3 && port.starts_with("COM"))
    {
        return R"(\\.\)" + port;
    }
    return port;
}

void
configureSerial
(
    asio::serial_port &serial,
    unsigned int       baud
)
{
    // USB CDC ignores these; a real UART needs them. Some drivers refuse
    // some options, which is harmless for CDC.
    asio::error_code ignored;
    serial.set_option(asio::serial_port_base::baud_rate(baud), ignored);
    serial.set_option(asio::serial_port_base::character_size(8), ignored);
    serial.set_option(
        asio::serial_port_base::parity(asio::serial_port_base::parity::none),
        ignored
    );
    serial.set_option(
        asio::serial_port_base::stop_bits(
            asio::serial_port_base::stop_bits::one
        ),
        ignored
    );
    serial.set_option(
        asio::serial_port_base::flow_control(
            asio::serial_port_base::flow_control::none
        ),
        ignored
    );
}

} // namespace

/** @brief The io_context and whichever stream is open. */
struct StreamTransport::Impl
{
    asio::io_context                       io;
    std::unique_ptr<asio::serial_port>     serial;
    std::unique_ptr<asio::ip::tcp::socket> socket;

    template <typename Handler>
    void asyncRead(
        asio::mutable_buffer buffer,
        Handler            &&handler
    )
    {
        if (serial)
        {
            serial->async_read_some(buffer, std::forward<Handler>(handler));
        }
        else
        {
            socket->async_read_some(buffer, std::forward<Handler>(handler));
        }
    }

    void cancel() const
    {
        asio::error_code ignored;
        if (serial)
        {
            serial->cancel(ignored);
        }
        else
        {
            socket->cancel(ignored);
        }
    }
};

/* ==== Public Function Implementations ===================================== */

StreamTransport::StreamTransport
(
    std::unique_ptr<Impl> pImpl
)
: m_pImpl(std::move(pImpl))
{
}

StreamTransport::~StreamTransport() = default;

std::unique_ptr<StreamTransport>
StreamTransport::open
(
    const std::string &spec
)
{
    auto             pImpl = std::make_unique<Impl>();
    asio::error_code ec;
    if (spec.starts_with(kTcpPrefix))
    {
        const std::string rest  = spec.substr(kTcpPrefix.size());
        const size_t      colon = rest.rfind(':');
        if (colon == std::string::npos)
        {
            throw TransportClosed("expected tcp:HOST:PORT");
        }
        asio::ip::tcp::resolver resolver(pImpl->io);
        const auto              endpoints =
            resolver.resolve(rest.substr(0, colon), rest.substr(colon + 1), ec);
        if (ec)
        {
            throw TransportClosed(
                "cannot resolve " + spec + ": " + ec.message()
            );
        }
        pImpl->socket = std::make_unique<asio::ip::tcp::socket>(pImpl->io);
        asio::connect(*pImpl->socket, endpoints, ec);
        if (!ec)
        {
            pImpl->socket->set_option(asio::ip::tcp::no_delay(true), ec);
        }
    }
    else
    {
        pImpl->serial = std::make_unique<asio::serial_port>(pImpl->io);
        pImpl->serial->open(serialPath(spec), ec);
        if (!ec)
        {
            configureSerial(*pImpl->serial, 115200);
        }
    }
    if (ec)
    {
        throw TransportClosed("cannot open " + spec + ": " + ec.message());
    }
    return std::unique_ptr<StreamTransport>(
        new StreamTransport(std::move(pImpl))
    );
}

void
StreamTransport::touch1200
(
    const std::string &port
)
{
    asio::io_context  io;
    asio::serial_port serial(io);
    asio::error_code  ec;
    serial.open(serialPath(port), ec);
    if (ec)
    {
        throw TransportClosed("cannot open " + port + ": " + ec.message());
    }
    configureSerial(serial, 1200);
    serial.close(ec);
}

void
StreamTransport::write
(
    std::span<const uint8_t> data
)
{
    asio::error_code ec;
    if (m_pImpl->serial)
    {
        asio::write(
            *m_pImpl->serial, asio::buffer(data.data(), data.size()), ec
        );
    }
    else
    {
        asio::write(
            *m_pImpl->socket, asio::buffer(data.data(), data.size()), ec
        );
    }
    if (ec)
    {
        throw TransportClosed(ec.message());
    }
}

size_t
StreamTransport::read
(
    std::span<uint8_t>        buffer,
    std::chrono::milliseconds timeout
)
{
    size_t           got   = 0;
    bool             bDone = false;
    asio::error_code error;
    m_pImpl->asyncRead(
        asio::buffer(buffer.data(), buffer.size()),
        [&](const asio::error_code &ec, size_t n)
        {
            error = ec;
            got   = n;
            bDone = true;
        }
    );
    m_pImpl->io.restart();
    m_pImpl->io.run_for(timeout);
    if (!bDone)
    {
        // Cancel and let the handler run, so nothing refers to the locals.
        m_pImpl->cancel();
        m_pImpl->io.restart();
        m_pImpl->io.run();
    }
    if (error && error != asio::error::operation_aborted)
    {
        throw TransportClosed(error.message());
    }
    return got;
}

void
StreamTransport::sleep
(
    std::chrono::milliseconds duration
)
{
    std::this_thread::sleep_for(duration);
}

} // namespace vmxdeck::firmware_update
