/**
 * @file df17_app_core.cpp
 * @brief DF-17 fuzzer: `AppCore::parseGitHubFirmwareReleases()` and `AppCore`
 *        settings/lifecycle/mixer/firmware methods with a mock mixer.
 */

/* ==== Library Includes ==================================================== */
#include <fuzzer/FuzzedDataProvider.h>
#include <vmxdeck/app_core/AppCore.h>
#include <vmxdeck/host_service/BoardCatalog.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <string>
#include <vector>

namespace
{

using vmxdeck::app_core::AppCore;
using vmxdeck::app_core::AppSettings;
using vmxdeck::app_core::FirmwareChecksumStatus;
using vmxdeck::app_core::FirmwareInstallKind;
using vmxdeck::app_core::FirmwarePackageInfo;
using vmxdeck::host_service::ClientKind;
using vmxdeck::host_service::ClientStatus;
using vmxdeck::host_service::kBoardIdBlackPillF411;

constexpr std::array<const char *, 6U> kJsonSnippets = {
    R"([{"tag_name":"v0.5.8","draft":false,"prerelease":false,"assets":[{"name":"SHA256SUMS","browser_download_url":"https://example.invalid/8/SHA256SUMS"},{"name":"vmxdeck-firmware-0.5.8-blackpill-f411.embr","browser_download_url":"https://example.invalid/8.embr"}]},{"tag_name":"v0.5.7","draft":false,"prerelease":false,"assets":[{"name":"SHA256SUMS","browser_download_url":"https://example.invalid/7/SHA256SUMS"},{"name":"vmxdeck-firmware-0.5.7-blackpill-f411.embr","browser_download_url":"https://example.invalid/7.embr"}]}])",
    R"([{"tag_name":"v0.5.0","draft":false,"prerelease":false,"published_at":"2026-01-01T00:00:00Z","assets":[{"name":"SHA256SUMS","browser_download_url":"https://example.invalid/SHA256SUMS"},{"name":"vmxdeck-firmware-0.5.0-blackpill-f411.embr","browser_download_url":"https://example.invalid/fw.embr"}]}])",
    R"([{"tag_name":"v0.6.0-rc1","draft":false,"prerelease":true,"assets":[]}])",
    R"({"message":"API rate limit exceeded"})",
    R"([{"tag_name":null,"draft":123,"assets":"bad"}])",
    R"([])",
};

std::string
buildJsonCandidate
(
    FuzzedDataProvider &fdp
)
{
    const auto mode = fdp.ConsumeIntegralInRange<uint8_t>(0U, 2U);
    if (mode == 0U)
    {
        return fdp.ConsumeRandomLengthString(512U);
    }
    std::string s = kJsonSnippets[fdp.ConsumeIntegralInRange<size_t>(
        0U, kJsonSnippets.size() - 1U
    )];
    if (mode == 2U)
    {
        const auto muts = fdp.ConsumeIntegralInRange<size_t>(1U, 6U);
        for (size_t i = 0U; (i < muts) && (fdp.remaining_bytes() > 0U); ++i)
        {
            const auto kind = fdp.ConsumeIntegralInRange<uint8_t>(0U, 2U);
            if ((kind == 0U) && !s.empty())
            {
                const auto idx =
                    fdp.ConsumeIntegralInRange<size_t>(0U, s.size() - 1U);
                s[idx] = fdp.ConsumeIntegral<char>();
            }
            else if (kind == 1U)
            {
                const auto idx =
                    fdp.ConsumeIntegralInRange<size_t>(0U, s.size());
                s.insert(idx, fdp.ConsumeRandomLengthString(16U));
            }
            else if (!s.empty())
            {
                const auto idx =
                    fdp.ConsumeIntegralInRange<size_t>(0U, s.size() - 1U);
                s.erase(idx, 1U);
            }
        }
    }
    return s;
}

AppSettings
buildSafeSettings
(
    FuzzedDataProvider &fdp
)
{
    static constexpr std::array<const char *, 5U> kBindHosts = {
        "127.0.0.1", "0.0.0.0", "not-an-address", "", "[invalid",
    };

    AppSettings s;
    s.bSerialEnabled  = false;
    s.serialBaudRate  = fdp.ConsumeIntegral<uint32_t>();
    s.bTcpEnabled     = fdp.ConsumeBool();
    s.tcpBindHost     = kBindHosts[fdp.ConsumeIntegralInRange<size_t>(
        0U, kBindHosts.size() - 1U
    )];
    s.tcpPort         = 0U;
    s.maxTcpClients   = fdp.ConsumeIntegralInRange<uint32_t>(0U, 16U);
    s.bWebEnabled     = fdp.ConsumeBool();
    s.webBindHost     = kBindHosts[fdp.ConsumeIntegralInRange<size_t>(
        0U, kBindHosts.size() - 1U
    )];
    s.webPort         = 0U;
    s.bRequirePairing = fdp.ConsumeBool();
    return s;
}

bool
sameAppSettings
(
    const AppSettings &a,
    const AppSettings &b
)
{
    return (a.bSerialEnabled == b.bSerialEnabled) &&
           (a.serialPort == b.serialPort) &&
           (a.serialBaudRate == b.serialBaudRate) &&
           (a.bTcpEnabled == b.bTcpEnabled) &&
           (a.tcpBindHost == b.tcpBindHost) && (a.tcpPort == b.tcpPort) &&
           (a.maxTcpClients == b.maxTcpClients) &&
           (a.bWebEnabled == b.bWebEnabled) &&
           (a.webBindHost == b.webBindHost) && (a.webPort == b.webPort) &&
           (a.bRequirePairing == b.bRequirePairing) &&
           (a.pairingFile == b.pairingFile);
}

void
checkEmptyHandle()
{
    AppCore empty;
    if (empty.isValid() || empty.isRunning() || empty.start({}) ||
        empty.applySettings({}) || !empty.mixerSnapshot().devices.empty() ||
        !empty.takeMixerEvents().empty() || !empty.takePeaks().empty() ||
        empty.beginPairing().bValid || !empty.pairedClients().empty() ||
        empty.revokePairedClient("id") || empty.approveClient(1U) ||
        empty.setFirmwareDirectory("/nonexistent/dir") ||
        empty.setFirmwarePackage("/nonexistent/pkg.embr") ||
        (empty.firmwarePackageVersion() != 0U) ||
        empty.bundledFirmware().bValid ||
        empty.bundledFirmwareForBoard(kBoardIdBlackPillF411).bValid ||
        empty.updateFirmware(1U) || empty.installFirmware(1U, "/x.embr"))
    {
        std::abort();
    }
    empty.setWakeHandler(nullptr, nullptr);
    empty.setPeakPeriodMs(50U);
    empty.cancelPairing();
    empty.stop();
}

void
checkFirmwareHelpers
(
    FuzzedDataProvider &fdp
)
{
    const std::string json = buildJsonCandidate(fdp);
    const auto        res  = AppCore::parseGitHubFirmwareReleases(json);
    if (res.bOk)
    {
        for (const auto &r : res.releases)
        {
            if (r.version.empty() || (r.versionCode == 0U) ||
                r.boardTag.empty() || r.tag.empty() || r.assetName.empty() ||
                r.assetUrl.empty() || r.sumsUrl.empty())
            {
                std::abort();
            }
        }
        std::string tag = fdp.ConsumeRandomLengthString(24U);
        auto        ex  = fdp.ConsumeIntegral<uint32_t>();
        if (!res.releases.empty() && fdp.ConsumeBool())
        {
            const auto &r = res.releases[fdp.ConsumeIntegralInRange<size_t>(
                0U, res.releases.size() - 1U
            )];
            tag           = r.boardTag;
            ex            = r.versionCode;
        }
        const auto flt =
            AppCore::filterFirmwareReleasesForBoard(res.releases, tag, ex);
        // Nothing else is left out.
        const auto wanted = std::ranges::count_if(
            res.releases, [&tag, ex](const auto &r)
            { return (r.boardTag == tag) && (r.versionCode != ex); }
        );
        if (static_cast<size_t>(wanted) != flt.size())
        {
            std::abort();
        }
        for (const auto &r : flt)
        {
            if ((r.boardTag != tag) || ((ex != 0U) && (r.versionCode == ex)))
            {
                std::abort();
            }
        }
    }
    else if (!res.releases.empty() || res.error.empty())
    {
        std::abort();
    }

    const std::string asset = fdp.ConsumeRandomLengthString(48U);
    const std::string sums  = fdp.ConsumeRandomLengthString(128U);
    const auto        bytes = fdp.ConsumeBytes<uint8_t>(64U);
    const auto        cs    = AppCore::verifyFirmwareDownload(
        asset, sums, bytes.empty() ? nullptr : bytes.data(), bytes.size()
    );
    if ((cs != FirmwareChecksumStatus::Valid) &&
        (cs != FirmwareChecksumStatus::NotListed) &&
        (cs != FirmwareChecksumStatus::Mismatch))
    {
        std::abort();
    }
    if (AppCore::verifyFirmwareDownload("a.embr", sums, nullptr, 4U) !=
        FirmwareChecksumStatus::Mismatch)
    {
        std::abort();
    }

    const auto ver = fdp.ConsumeIntegral<uint32_t>();
    const auto fmt = AppCore::formatFirmwareVersion(ver);
    if (((ver == 0U) && (fmt != "unknown")) || fmt.empty())
    {
        std::abort();
    }

    ClientStatus client;
    client.kind = fdp.ConsumeBool() ? ClientKind::Serial : ClientKind::Tcp;
    client.bHasBootloader  = fdp.ConsumeBool();
    client.firmwareVersion = fdp.ConsumeIntegral<uint32_t>();
    client.boardId         = fdp.ConsumeIntegral<uint32_t>();
    const auto kind        = AppCore::firmwareInstallKind(client, ver);
    if ((client.firmwareVersion == 0U) && (kind != FirmwareInstallKind::Update))
    {
        std::abort();
    }

    FirmwarePackageInfo pkg;
    pkg.bValid      = fdp.ConsumeBool();
    pkg.boardId     = fdp.ConsumeIntegral<uint32_t>();
    pkg.version     = ver;
    const bool fits = AppCore::firmwareFitsClient(pkg, client);
    if (fits != (pkg.bValid &&
                 ((client.boardId == 0U) || (client.boardId == pkg.boardId))))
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
    checkEmptyHandle();
    checkFirmwareHelpers(fdp);

    AppCore core = AppCore::create(true);
    if (!core.isValid())
    {
        std::abort();
    }

    const AppSettings s1 = buildSafeSettings(fdp);
    (void)core.applySettings(s1);
    if (!sameAppSettings(core.settings(), s1))
    {
        std::abort();
    }

    // Exercise live start/applySettings/stop on ~1/8 of inputs so libFuzzer
    // throughput stays high while covering socket & mixer paths.
    if (fdp.ConsumeIntegralInRange<uint8_t>(0U, 7U) == 0U)
    {
        const bool bStarted = core.start(s1);
        const bool bBadBind =
            (s1.bTcpEnabled && (s1.tcpBindHost == "not-an-address" ||
                                s1.tcpBindHost == "[invalid")) ||
            (s1.bWebEnabled && (s1.webBindHost == "not-an-address" ||
                                s1.webBindHost == "[invalid"));
        if (bBadBind && (bStarted || core.lastError().empty()))
        {
            std::abort();
        }
        if (!bStarted && core.lastError().empty())
        {
            std::abort();
        }
        if (bStarted && !core.isRunning())
        {
            std::abort();
        }

        const float vol =
            fdp.ConsumeBool()
                ? std::numeric_limits<float>::quiet_NaN()
                : (static_cast<float>(
                       fdp.ConsumeIntegralInRange<int32_t>(-100, 200)
                   ) /
                   100.0F);
        (void)core.setDeviceVolume("missing-dev", vol);
        (void)core.setDeviceMute("missing-dev", fdp.ConsumeBool());
        (void)core.setSessionVolume("missing-dev", "missing-sess", vol);
        (void)core.setSessionMute("missing-dev", "missing-sess", true);
        core.setPeakPeriodMs(fdp.ConsumeIntegralInRange<uint32_t>(0U, 200U));
        (void)core.mixerSnapshot();
        (void)core.takeMixerEvents();
        (void)core.takePeaks();
        (void)core.clientSnapshot();
        (void)core.takeClientEvents();
        (void)core.beginPairing();
        core.cancelPairing();

        const AppSettings s2       = buildSafeSettings(fdp);
        const bool        bApplied = core.applySettings(s2);
        if (!bApplied && core.lastError().empty())
        {
            std::abort();
        }
        if (!sameAppSettings(core.settings(), s2))
        {
            std::abort();
        }
        core.stop();
        if (core.isRunning())
        {
            std::abort();
        }
    }

    return 0;
}
