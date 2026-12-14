/**
 * @file DeckFirmwareUpdate.cpp
 * @brief One deck's firmware update: touch, bootloader, `embr::boot::Updater`,
 *        and the app's return.
 */

/* ==== Application Includes ================================================ */
#include <vmxdeck/host_service/DeckFirmwareUpdate.h>

/* ==== Library Includes ==================================================== */
#include <embr/boot/update/BootloaderClient.h>
#include <embr/boot/update/StreamTransport.h>
#include <vmxdeck/wire_protocol/usb_identity.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <exception>
#include <string_view>
#include <thread>
#include <utility>

namespace vmxdeck::host_service
{

/* ==== Forward Declarations ================================================ */

namespace
{

/** @brief How long an appeared port may refuse to open. */
constexpr std::chrono::seconds kOpenRetryTime{5};

bool             startsWith(std::string_view text, std::string_view prefix);
DeckUpdateResult failed(std::string message);

} // namespace

/* ==== Public Function Implementations ===================================== */

DeckFirmwareUpdate::DeckFirmwareUpdate
(
    DeckFirmwareUpdateConfig config
)
: m_config(std::move(config))
{
    if (!m_config.enumerator)
    {
        m_config.enumerator = vmxdeck::server_transport::enumerateSerialPorts;
    }
    if (!m_config.touch)
    {
        m_config.touch = vmxdeck::server_transport::touchSerialPort;
    }
    if (!m_config.openTransport)
    {
        m_config.openTransport = [](
                                     const std::string &spec
                                 ) -> std::unique_ptr<embr::boot::ByteTransport>
        {
            return embr::boot::StreamTransport::open(spec);
        };
    }
}

DeckUpdateResult
DeckFirmwareUpdate::run
(
    const embr::boot::Package &package,
    const ProgressCallback    &onProgress
)
{
    const auto report = [&onProgress](DeckUpdateProgress progress)
    {
        if (onProgress)
        {
            onProgress(progress);
        }
    };

    // Which port, and which deck: a tcp: bootloader needs neither touch nor
    // search.
    std::string bootloaderPort;
    std::string uid;
    if (startsWith(m_config.port, "tcp:"))
    {
        bootloaderPort = m_config.port;
    }
    else
    {
        const auto ports = listPorts();
        const auto it    = std::ranges::find_if(
            ports, [this](const vmxdeck::server_transport::SerialPortInfo &info)
            { return info.port == m_config.port; }
        );
        if (it != ports.end())
        {
            uid = deckUid(it->serialNumber);
            if (isBootloaderPort(*it))
            {
                bootloaderPort = it->port; // already in update mode
            }
        }
        if (bootloaderPort.empty())
        {
            if (uid.empty())
            {
                return failed(
                    m_config.port +
                    " isn't a VMX Deck (no VXD- USB serial), so its "
                    "bootloader can't be found after the restart"
                );
            }
            report({.stage = DeckUpdateStage::Touching, .update = {}});
            using vmxdeck::server_transport::SerialTouchResult;
            const SerialTouchResult touched = m_config.touch(m_config.port);
            if (touched == SerialTouchResult::Busy)
            {
                return failed(
                    m_config.port +
                    " is in use by another program: quit the VMX Deck app "
                    "first"
                );
            }
            if (touched != SerialTouchResult::Touched)
            {
                return failed("Could not open " + m_config.port);
            }
            report(
                {.stage = DeckUpdateStage::WaitingForBootloader, .update = {}}
            );
            const auto found = waitForPort(
                VMXDECK_USB_BOOTLOADER_SERIAL_PREFIX_STR + uid,
                m_config.bootloaderTimeout
            );
            if (!found)
            {
                return failed(
                    "The deck did not restart into update mode "
                    "(no " VMXDECK_USB_BOOTLOADER_SERIAL_PREFIX_STR +
                    uid + " port)"
                );
            }
            bootloaderPort = *found;
        }
    }

    std::string openError;
    auto        pTransport = openBootloader(bootloaderPort, openError);
    if (!pTransport)
    {
        std::string message  = "Could not open the bootloader's port ";
        message             += bootloaderPort;
        message             += ": ";
        message             += openError;
        return failed(std::move(message));
    }

    DeckUpdateResult result;
    {
        embr::boot::BootloaderClient client(*pTransport, m_config.client);
        embr::boot::Updater          updater(client, m_config.updater);
        result.update = updater.run(
            package,
            [&report](const embr::boot::UpdateProgress &progress)
            {
                report(
                    {.stage = DeckUpdateStage::Updating, .update = progress}
                );
            }
        );
    }
    pTransport.reset();
    if (!result.update->ok())
    {
        result.message =
            std::string("The update failed (") +
            embr::boot::Updater::errorName(result.update->error) + ")" +
            (result.update->message.empty() ? ""
                                            : ": " + result.update->message);
        return result;
    }

    if (m_config.updater.bReboot && !uid.empty())
    {
        report({.stage = DeckUpdateStage::WaitingForApp, .update = {}});
        const auto appPort = waitForPort(
            VMXDECK_USB_SERIAL_PREFIX_STR + uid, m_config.appTimeout
        );
        if (!appPort)
        {
            result.message = "The firmware was written, but the deck did not "
                             "come back; it will return to its old firmware "
                             "if the new one fails to start";
            return result;
        }
        result.appPort = *appPort;
    }

    report({.stage = DeckUpdateStage::Done, .update = {}});
    result.bOk     = true;
    result.message = "Updated to " + package.versionString();
    return result;
}

bool
DeckFirmwareUpdate::isBootloaderPort
(
    const vmxdeck::server_transport::SerialPortInfo &info
)
{
    return startsWith(
        info.serialNumber, VMXDECK_USB_BOOTLOADER_SERIAL_PREFIX_STR
    );
}

std::string
DeckFirmwareUpdate::deckUid
(
    const std::string &serialNumber
)
{
    for (const std::string_view prefix : {
             std::string_view(VMXDECK_USB_SERIAL_PREFIX_STR),
             std::string_view(VMXDECK_USB_BOOTLOADER_SERIAL_PREFIX_STR),
         })
    {
        if (startsWith(serialNumber, prefix) &&
            (serialNumber.size() > prefix.size()))
        {
            return serialNumber.substr(prefix.size());
        }
    }
    return {};
}

/* ==== Private Function Implementations ==================================== */

std::vector<vmxdeck::server_transport::SerialPortInfo>
DeckFirmwareUpdate::listPorts() const
{
    try
    {
        return m_config.enumerator();
    }
    catch (const std::exception &)
    {
        return {};
    }
}

std::unique_ptr<embr::boot::ByteTransport>
DeckFirmwareUpdate::openBootloader
(
    const std::string &port,
    std::string       &error
) const
{
    // The port may show up a moment before it opens. (The analyzer doesn't
    // follow the throw, after which `deadline` is read.)
    // NOLINTNEXTLINE(clang-analyzer-deadcode.DeadStores)
    const auto deadline = std::chrono::steady_clock::now() + kOpenRetryTime;
    for (;;)
    {
        try
        {
            return m_config.openTransport(port);
        }
        catch (const std::exception &e)
        {
            error = e.what();
        }
        if (std::chrono::steady_clock::now() >= deadline)
        {
            return nullptr;
        }
        std::this_thread::sleep_for(m_config.pollInterval);
    }
}

std::optional<std::string>
DeckFirmwareUpdate::waitForPort
(
    const std::string        &serialNumber,
    std::chrono::milliseconds timeout
) const
{
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    for (;;)
    {
        for (const auto &info : listPorts())
        {
            if (info.serialNumber == serialNumber)
            {
                return info.port;
            }
        }
        if (std::chrono::steady_clock::now() >= deadline)
        {
            return std::nullopt;
        }
        std::this_thread::sleep_for(m_config.pollInterval);
    }
}

namespace
{

bool
startsWith
(
    std::string_view text,
    std::string_view prefix
)
{
    return text.starts_with(prefix);
}

DeckUpdateResult
failed
(
    std::string message
)
{
    DeckUpdateResult result;
    result.message = std::move(message);
    return result;
}

} // namespace

} // namespace vmxdeck::host_service
