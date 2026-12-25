/**
 * @file df16_links_boards.cpp
 * @brief DF-16 fuzzer: `PairingLink` URL/QR/terminalArt, `BoardCatalog`, and
 *        `DeckFirmwareUpdate` port/UID selection against independent checks.
 */

/* ==== Library Includes ==================================================== */
#include <embr/link/serial/SerialDiscovery.h>
#include <fuzzer/FuzzedDataProvider.h>
#include <vmxdeck/host_service/BoardCatalog.h>
#include <vmxdeck/host_service/DeckFirmwareUpdate.h>
#include <vmxdeck/host_service/PairingLink.h>
#include <vmxdeck/wire_protocol/usb_identity.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using embr::link::SerialPortInfo;
using vmxdeck::host_service::boardName;
using vmxdeck::host_service::boardReleaseTag;
using vmxdeck::host_service::DeckFirmwareUpdate;
using vmxdeck::host_service::kBoardIdBlackPillF411;
using vmxdeck::host_service::kBoardIdEsp32P4Pico;
using vmxdeck::host_service::kBoardIdEsp32S3Feather;
using vmxdeck::host_service::kBoardIdPico2Arm;
using vmxdeck::host_service::kBoardIdPico2Riscv;
using vmxdeck::host_service::kBoardIdWeActG474;
using vmxdeck::host_service::PairingLink;

constexpr std::array<uint32_t, 6U> kKnownBoardIds = {
    kBoardIdBlackPillF411, kBoardIdWeActG474,   kBoardIdPico2Arm,
    kBoardIdPico2Riscv,    kBoardIdEsp32P4Pico, kBoardIdEsp32S3Feather,
};

void
checkPairingLink
(
    FuzzedDataProvider &fdp
)
{
    std::string bindHost;
    switch (fdp.ConsumeIntegralInRange<uint8_t>(0U, 4U))
    {
        case 0U: bindHost = "127.0.0.1"; break;
        case 1U: bindHost = "::1"; break;
        case 2U: bindHost = "0.0.0.0"; break;
        case 3U: bindHost = ""; break;
        default: bindHost = fdp.ConsumeRandomLengthString(48U); break;
    }
    const auto        port = fdp.ConsumeIntegral<uint16_t>();
    const std::string code = fdp.ConsumeRandomLengthString(16U);
    const std::string key  = fdp.ConsumeRandomLengthString(64U);

    const std::string url = PairingLink::webUrl(bindHost, port, code, key);
    if (port == 0U)
    {
        if (!url.empty())
        {
            std::abort();
        }
    }
    else if (!bindHost.empty() && (bindHost != "0.0.0.0") && (bindHost != "::"))
    {
        const std::string expectedHost =
            (bindHost.find(':') != std::string::npos) ? ("[" + bindHost + "]")
                                                      : bindHost;
        std::string expected = "http://" + expectedHost + ":" +
                               std::to_string(port) + "/#pair=" + code;
        if (!key.empty())
        {
            expected += "&key=" + key;
        }
        if (url != expected)
        {
            std::abort();
        }
    }
    else if (!url.empty())
    {
        const std::string tail =
            ":" + std::to_string(port) + "/#pair=" + code +
            (key.empty() ? std::string{} : ("&key=" + key));
        if (!url.starts_with("http://") || !url.ends_with(tail))
        {
            std::abort();
        }
    }

    std::string qrText = fdp.ConsumeRandomLengthString(256U);
    std::ranges::replace(qrText, '\0', '_');
    const auto qr = PairingLink::qrCode(qrText);
    if (qr.size == 0U)
    {
        if (!qr.modules.empty())
        {
            std::abort();
        }
    }
    else
    {
        if ((qr.size < 21U) || (qr.size > 177U) ||
            (qr.modules.size() != (size_t{qr.size} * qr.size)) ||
            std::ranges::any_of(
                qr.modules, [](uint8_t m) { return (m != 0U) && (m != 1U); }
            ))
        {
            std::abort();
        }
        const std::string art = PairingLink::terminalArt(qr);
        if (art.empty() || (art.back() != '\n'))
        {
            std::abort();
        }
    }
}

void
checkBoardCatalog
(
    FuzzedDataProvider &fdp
)
{
    std::set<std::string> knownNames;
    std::set<std::string> knownTags;
    for (const uint32_t id : kKnownBoardIds)
    {
        const std::string name = boardName(id);
        const std::string tag  = boardReleaseTag(id);
        if (name.empty() || (name == "Unknown") ||
            name.starts_with("Board 0x") || tag.empty() ||
            !knownNames.insert(name).second || !knownTags.insert(tag).second)
        {
            std::abort();
        }
    }
    if ((boardName(0U) != "Unknown") || !boardReleaseTag(0U).empty())
    {
        std::abort();
    }

    const auto fuzzedId = fdp.ConsumeIntegral<uint32_t>();
    const bool bKnown =
        std::ranges::find(kKnownBoardIds, fuzzedId) != kKnownBoardIds.end();
    if (!bKnown && (fuzzedId != 0U))
    {
        std::array<char, 24> expected{};
        (void)std::snprintf(
            expected.data(), expected.size(), "Board 0x%08X",
            static_cast<unsigned>(fuzzedId)
        );
        if ((boardName(fuzzedId) != expected.data()) ||
            !boardReleaseTag(fuzzedId).empty())
        {
            std::abort();
        }
    }
}

std::string
independentDeckUid
(
    std::string_view serialNumber
)
{
    for (const std::string_view prefix : {
             std::string_view(VMXDECK_USB_SERIAL_PREFIX_STR),
             std::string_view(VMXDECK_USB_BOOTLOADER_SERIAL_PREFIX_STR),
         })
    {
        if (serialNumber.starts_with(prefix) &&
            (serialNumber.size() > prefix.size()))
        {
            return std::string(serialNumber.substr(prefix.size()));
        }
    }
    return {};
}

void
checkDeckPorts
(
    FuzzedDataProvider &fdp
)
{
    const auto count = fdp.ConsumeIntegralInRange<size_t>(0U, 12U);
    std::vector<SerialPortInfo> ports;
    ports.reserve(count);

    for (size_t i = 0U; (i < count) && (fdp.remaining_bytes() > 0U); ++i)
    {
        SerialPortInfo info;
        info.port = "/dev/ttyFuzz" + std::to_string(i);
        switch (fdp.ConsumeIntegralInRange<uint8_t>(0U, 4U))
        {
            case 0U:
                info.serialNumber = std::string(VMXDECK_USB_SERIAL_PREFIX_STR) +
                                    fdp.ConsumeRandomLengthString(16U);
                break;
            case 1U:
                info.serialNumber =
                    std::string(VMXDECK_USB_BOOTLOADER_SERIAL_PREFIX_STR) +
                    fdp.ConsumeRandomLengthString(16U);
                break;
            case 2U: info.serialNumber = VMXDECK_USB_SERIAL_PREFIX_STR; break;
            case 3U:
                info.serialNumber = VMXDECK_USB_BOOTLOADER_SERIAL_PREFIX_STR;
                break;
            default:
                info.serialNumber = fdp.ConsumeRandomLengthString(24U);
                break;
        }
        if (DeckFirmwareUpdate::isBootloaderPort(info) !=
            info.serialNumber.starts_with(
                VMXDECK_USB_BOOTLOADER_SERIAL_PREFIX_STR
            ))
        {
            std::abort();
        }
        if (DeckFirmwareUpdate::deckUid(info.serialNumber) !=
            independentDeckUid(info.serialNumber))
        {
            std::abort();
        }
        ports.push_back(std::move(info));
    }

    const auto picked = DeckFirmwareUpdate::findDeckPort(ports);

    std::optional<std::string> expected;
    for (const auto &p : ports)
    {
        if (!independentDeckUid(p.serialNumber).empty() &&
            !p.serialNumber.starts_with(
                VMXDECK_USB_BOOTLOADER_SERIAL_PREFIX_STR
            ))
        {
            expected = p.port;
            break;
        }
    }
    if (!expected.has_value())
    {
        for (const auto &p : ports)
        {
            if (!independentDeckUid(p.serialNumber).empty() &&
                p.serialNumber.starts_with(
                    VMXDECK_USB_BOOTLOADER_SERIAL_PREFIX_STR
                ))
            {
                expected = p.port;
                break;
            }
        }
    }
    if (picked != expected)
    {
        std::abort();
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput // NOLINT(readability-identifier-naming)
    (
        const uint8_t *pData,
        size_t         size
    )
{
    FuzzedDataProvider fdp(pData, size);
    checkPairingLink(fdp);
    checkBoardCatalog(fdp);
    checkDeckPorts(fdp);
    return 0;
}
