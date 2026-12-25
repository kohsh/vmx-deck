/**
 * @file df15_options.cpp
 * @brief DF-15 fuzzer: `parseServerOptions()`, `parseTestClientOptions()`, and
 *        `parseHostPort()` on arbitrary argument lists.
 */

/* ==== Application Includes ================================================ */
#include "ServerOptions.h"
#include "TestClientOptions.h"

/* ==== Library Includes ==================================================== */
#include <fuzzer/FuzzedDataProvider.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace
{

constexpr std::array<std::string_view, 32U> kOptionTokens = {
    "--tcp",
    "-s",
    "--serial",
    "auto",
    "--web",
    "--web-bind",
    "--pair",
    "--pairing-file",
    "--host-key-file",
    "--app-volumes-file",
    "--no-pairing",
    "--bind",
    "--max-clients",
    "-b",
    "--baud",
    "-p",
    "--peakSamplingPeriod",
    "--heartbeatTimeout",
    "--mock-mixer",
    "--list-ports",
    "--update-firmware",
    "--response-timeout-ms",
    "--version",
    "-v",
    "--verbose",
    "-q",
    "--quiet",
    "--help",
    "-h",
    "--pingInterval",
    "--headless",
    "--plain",
};

constexpr std::array<std::string_view, 12U> kClientOnlyTokens = {
    "--no-reconnect", "--log-peaks", "--token",  "--host-key",
    "127.0.0.1:9000", "0",           "8080",     "65535",
    "65536",          "-1",          "bad:port", ":9000",
};

bool
isHexString
(
    std::string_view s,
    size_t           expectedLen
)
{
    if (s.size() != expectedLen)
    {
        return false;
    }
    return std::ranges::all_of(
        s,
        [](char c)
        {
            return ((c >= '0') && (c <= '9')) || ((c >= 'a') && (c <= 'f')) ||
                   ((c >= 'A') && (c <= 'F'));
        }
    );
}

std::vector<std::string>
buildArgList
(
    FuzzedDataProvider &fdp,
    std::string_view    progName
)
{
    std::vector<std::string> args;
    args.emplace_back(progName);
    const auto count = fdp.ConsumeIntegralInRange<size_t>(0U, 20U);
    for (size_t i = 0U; (i < count) && (fdp.remaining_bytes() > 0U); ++i)
    {
        const auto  kind = fdp.ConsumeIntegralInRange<uint8_t>(0U, 3U);
        std::string tok;
        if (kind == 0U)
        {
            tok = std::string(
                kOptionTokens[fdp.ConsumeIntegralInRange<size_t>(
                    0U, kOptionTokens.size() - 1U
                )]
            );
        }
        else if (kind == 1U)
        {
            tok = std::string(
                kClientOnlyTokens[fdp.ConsumeIntegralInRange<size_t>(
                    0U, kClientOnlyTokens.size() - 1U
                )]
            );
        }
        else
        {
            tok = fdp.ConsumeRandomLengthString(96U);
            std::ranges::replace(tok, '\0', '_');
        }
        args.push_back(std::move(tok));
    }
    return args;
}

void
checkServerOptions
(
    const std::vector<std::string> &args
)
{
    std::vector<const char *> argv;
    argv.reserve(args.size() + 1U);
    for (const auto &s : args)
    {
        argv.push_back(s.c_str());
    }
    argv.push_back(nullptr);

    std::ostringstream out;
    std::ostringstream err;
    const auto         res = vmxdeck::server::parseServerOptions(
        static_cast<int>(args.size()), argv.data(), out, err
    );
    if (res.options.has_value())
    {
        const auto &o = *res.options;
        if ((res.exitCode != 0) || (!o.bServeTcp && !o.bServeSerial))
        {
            std::abort();
        }
    }
}

void
checkTestClientOptions
(
    const std::vector<std::string> &args
)
{
    std::vector<const char *> argv;
    argv.reserve(args.size() + 1U);
    for (const auto &s : args)
    {
        argv.push_back(s.c_str());
    }
    argv.push_back(nullptr);

    std::ostringstream out;
    std::ostringstream err;
    const auto res = vmxdeck::server_test_client::parseTestClientOptions(
        static_cast<int>(args.size()), argv.data(), out, err
    );
    if (res.options.has_value())
    {
        const auto &o = *res.options;
        if (res.exitCode != 0)
        {
            std::abort();
        }
        if (o.serialPort.empty() && (o.tcpHost.empty() || (o.tcpPort == 0U)))
        {
            std::abort();
        }
        if (!o.token.empty() && !isHexString(o.token, 64U))
        {
            std::abort();
        }
        if (!o.hostKey.empty() && !isHexString(o.hostKey, 32U))
        {
            std::abort();
        }
        if ((o.pairCode != -1) && ((o.pairCode < 0) || (o.pairCode > 999999)))
        {
            std::abort();
        }
    }
}

void
checkParseHostPort
(
    const std::string &spec
)
{
    std::string host;
    uint16_t    port = 0U;
    const bool  bOk =
        vmxdeck::server_test_client::parseHostPort(spec, host, port);
    const size_t colon = spec.rfind(':');
    if (bOk && (colon != std::string::npos))
    {
        // A port written in digits is the port, not what is left of it in
        // 16 bits.
        const std::string_view text = std::string_view(spec).substr(colon + 1U);
        const bool             bDigits = std::ranges::all_of(
            text, [](char c) { return (c >= '0') && (c <= '9'); }
        );
        const size_t first = text.find_first_not_of('0');
        if (bDigits && ((first == std::string_view::npos) ||
                        (text.substr(first) != std::to_string(port))))
        {
            std::abort();
        }
    }
    if (bOk)
    {
        if ((colon == std::string::npos) || host.empty() || (port == 0U) ||
            (host != spec.substr(0U, colon)))
        {
            std::abort();
        }
        return;
    }

    if (colon != std::string::npos)
    {
        const std::string_view hostSv =
            std::string_view(spec).substr(0U, colon);
        const std::string_view portSv =
            std::string_view(spec).substr(colon + 1U);
        if (!hostSv.empty() && !portSv.empty() && (portSv.size() <= 5U) &&
            std::ranges::all_of(
                portSv, [](char c) { return (c >= '0') && (c <= '9'); }
            ))
        {
            uint32_t val = 0U;
            for (const char c : portSv)
            {
                val = (val * 10U) + static_cast<uint32_t>(c - '0');
            }
            if ((val >= 1U) && (val <= 65535U))
            {
                std::abort();
            }
        }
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

    const auto srvArgs = buildArgList(fdp, "server");
    checkServerOptions(srvArgs);

    const auto cliArgs = buildArgList(fdp, "server_test_client");
    checkTestClientOptions(cliArgs);

    static constexpr uint64_t kPorts[] = {
        0U, 1U, 65535U, 65536U, 65616U, 4294967376U,
    };
    std::string ep = fdp.ConsumeRandomLengthString(64U);
    if (fdp.ConsumeBool())
    {
        ep += ":" + std::to_string(fdp.PickValueInArray(kPorts));
    }
    checkParseHostPort(ep);
    return 0;
}
