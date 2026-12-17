/**
 * @file DeckFirmwareUpdate.cpp
 * @brief VMX Deck USB identity wrapper around `embr::boot::DeviceUpdater`.
 */

/* ==== Application Includes ================================================ */
#include <vmxdeck/host_service/DeckFirmwareUpdate.h>

/* ==== Library Includes ==================================================== */
#include <vmxdeck/wire_protocol/usb_identity.h>

/* ==== Standard Library Includes =========================================== */
#include <utility>

namespace vmxdeck::host_service
{

namespace
{

DeckFirmwareUpdateConfig
withDeckIdentity
(
    DeckFirmwareUpdateConfig config
)
{
    if (config.identity.appSerialPrefix.empty() &&
        config.identity.bootloaderSerialPrefix.empty())
    {
        config.identity = DeckFirmwareUpdate::identity();
    }
    return config;
}

} // namespace

/* ==== Public Function Implementations ===================================== */

embr::boot::DeviceSerialIdentity
DeckFirmwareUpdate::identity()
{
    embr::boot::DeviceSerialIdentity id;
    id.appSerialPrefix        = VMXDECK_USB_SERIAL_PREFIX_STR;
    id.bootloaderSerialPrefix = VMXDECK_USB_BOOTLOADER_SERIAL_PREFIX_STR;
    id.deviceLabel            = "VMX Deck";
    id.busyHint               = "quit the VMX Deck app first";
    return id;
}

DeckFirmwareUpdate::DeckFirmwareUpdate
(
    DeckFirmwareUpdateConfig config
)
: m_updater(withDeckIdentity(std::move(config)))
{
}

DeckUpdateResult
DeckFirmwareUpdate::run
(
    const embr::boot::Package &package,
    const ProgressCallback    &onProgress
)
{
    return m_updater.run(package, onProgress);
}

bool
DeckFirmwareUpdate::isBootloaderPort
(
    const embr::link::SerialPortInfo &info
)
{
    return embr::boot::DeviceUpdater::isBootloaderPort(
        info, VMXDECK_USB_BOOTLOADER_SERIAL_PREFIX_STR
    );
}

std::string
DeckFirmwareUpdate::deckUid
(
    const std::string &serialNumber
)
{
    return embr::boot::DeviceUpdater::deviceUid(
        serialNumber, VMXDECK_USB_SERIAL_PREFIX_STR,
        VMXDECK_USB_BOOTLOADER_SERIAL_PREFIX_STR
    );
}

std::optional<std::string>
DeckFirmwareUpdate::findDeckPort
(
    const std::vector<embr::link::SerialPortInfo> &ports
)
{
    return embr::boot::DeviceUpdater::findDevicePort(ports, identity());
}

} // namespace vmxdeck::host_service
