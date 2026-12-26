/**
 * @file server/main.cpp
 * @ingroup vmxdeck_server
 * @brief Host daemon entry point: parses options, runs a
 *        `vmxdeck::host_service::ClientHost` on the shared
 *        `vmx::VolumeMixer` (real or mock), then runs until a
 *        termination signal arrives.
 */

/* ==== Application Includes ================================================ */
#include "FirmwareUpdateCommand.h"
#include "HostConfig.h"
#include "Logging.h"
#include "PortListing.h"
#include "ServerOptions.h"
#include "ShutdownSignal.h"

/* ==== Library Includes ==================================================== */
#include <embr/link/pairing/PairingStore.h>
#include <fmt/core.h>
#include <vmx/VolumeMixer.h>
#include <vmx/mock/MockVolumeMixer.h>
#include <vmxdeck/host_service/ClientHost.h>
#include <vmxdeck/host_service/PairingLink.h>
#include <vmxdeck/web_assets/WebAssets.h>

/* ==== Standard Library Includes =========================================== */
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <functional>
#include <iostream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

/* ==== Forward Declarations ================================================ */

namespace
{

/** @brief Makes a new pairing code and prints it, with the web mixer's
 *         pairing link and its QR code when the web mixer is on. */
void
showPairingCode
(
    embr::link::PairingStore             &pairing,
    const vmxdeck::server::ServerOptions &opts,
    const std::string                    &hostFingerprint
)
{
    const auto code = pairing.beginPairing();
    if (!code)
    {
        fmt::print(stderr, "Pairing: could not make a code\n");
        return;
    }
    fmt::print(
        "PAIRING CODE {} (valid {} minutes)\n", code->text(),
        embr::link::PairingStore::kCodeLifetime.count()
    );
    if (opts.bServeWeb)
    {
        using vmxdeck::host_service::PairingLink;
        const auto url = PairingLink::webUrl(
            opts.webBindAddr, opts.webPort, code->text(), hostFingerprint
        );
        if (!url.empty())
        {
            fmt::print(
                "Scan to pair a phone, or open {}\n{}", url,
                PairingLink::terminalArt(PairingLink::qrCode(url))
            );
        }
    }
    (void)std::fflush(stdout);
}

int runServer(const vmxdeck::server::ServerOptions &opts);

} // namespace

/* ==== Public Function Implementations ===================================== */

/**
 * @brief Process entry point.
 * @return `EXIT_SUCCESS` on clean shutdown, otherwise `EXIT_FAILURE` (or the
 *         CLI parser's exit code for `--help` and usage errors).
 */
int
main
(
    int   argc,
    char *ppArgv[]
)
{
    try
    {
        const auto parsed = vmxdeck::server::parseServerOptions(
            argc, ppArgv, std::cout, std::cerr
        );
        if (!parsed.options.has_value())
        {
            return parsed.exitCode;
        }
        return runServer(*parsed.options);
    }
    catch (const std::exception &e)
    {
        fmt::print(stderr, "{}\n", e.what());
    }
    catch (...)
    {
        fmt::print(
            stderr, "Unknown exception type caught. {}:{}\n", __FILE__, __LINE__
        );
    }
    return EXIT_FAILURE;
}

/* ==== Static Function Implementations ===================================== */

namespace
{

int
runServer
(
    const vmxdeck::server::ServerOptions &opts
)
{
    using namespace vmxdeck::server;

    if (opts.bListPorts)
    {
        listSerialPorts();
        return EXIT_SUCCESS;
    }
    if (!opts.updateFirmwarePackage.empty())
    {
        return runFirmwareUpdate(
            opts.updateFirmwarePackage, opts.serialPort, opts.responseTimeoutMs
        );
    }

    const ScopedLogGuard logGuard;
    std::mutex           logMutex;
    if (!opts.bQuiet)
    {
        installVmxLogHandler(logMutex, opts.bVerbose);
    }

    // One mixer for the process, shared by every client's bridge. With
    // --app-volumes-file it remembers each app's volume (on macOS; Windows
    // does so itself).
    vmx::VolumeMixerOptions mixerOptions;
    mixerOptions.volumeMemoryFile = opts.appVolumesFile;
    const std::shared_ptr<vmx::VolumeMixer> pMixer =
        opts.bMockMixer
            ? std::shared_ptr<vmx::VolumeMixer>(
                  std::make_shared<vmx::mock::MockVolumeMixer>(
                      static_cast<float>(opts.maxVolumePercent) / 100.0F
                  )
              )
            : std::shared_ptr<vmx::VolumeMixer>(
                  vmx::createVolumeMixer(mixerOptions)
              );
    if ((opts.maxVolumePercent > 100U) && (pMixer->maxVolume() <= 1.0F))
    {
        fmt::print(stderr, "--max-volume: this system stops at 100 %\n");
    }
    if (!pMixer->volumeMemoryError().empty())
    {
        fmt::print(stderr, "App volumes: {}\n", pMixer->volumeMemoryError());
    }

    std::function<void(const std::string &)> logFn;
    if (!opts.bQuiet)
    {
        logFn = [&logMutex](const std::string &line)
        {
            logServerLine(logMutex, line);
        };
    }
    auto       hostConfig = makeClientHostConfig(opts, std::move(logFn));
    const auto pPairing   = hostConfig.pPairing;
    const auto pHostKey   = hostConfig.pHostKey;
    vmxdeck::host_service::ClientHost host(pMixer, std::move(hostConfig));

    installShutdownHandlers();
    const bool bStarted = host.start();
    const auto snap     = host.snapshot();
    if (!bStarted)
    {
        for (const auto *pError : {&snap.tcp.error, &snap.web.error})
        {
            if (!pError->empty())
            {
                fmt::print(
                    stderr, "Failed to start server transport: {}\n", *pError
                );
            }
        }
        host.stop();
        removeShutdownHandlers();
        return EXIT_FAILURE;
    }
    if (snap.serial.state != vmxdeck::host_service::SerialSourceState::Off)
    {
        fmt::print("LISTENING {}\n", snap.serial.endpoint);
    }
    if (snap.tcp.state == vmxdeck::host_service::TcpSourceState::Listening)
    {
        fmt::print("LISTENING {}\n", snap.tcp.endpoint);
    }
    if (snap.web.state == vmxdeck::host_service::WebSourceState::Listening)
    {
        fmt::print("LISTENING {}\n", snap.web.endpoint);
        if (!vmxdeck::web_assets::hasWebClientModule())
        {
            fmt::print(
                stderr,
                "Note: built without the web client module; build the web "
                "preset, then this one, to serve a working page.\n"
            );
        }
    }
    if (!pPairing->lastError().empty())
    {
        fmt::print(stderr, "Pairing: {}\n", pPairing->lastError());
    }
    const bool bServesNetwork =
        (snap.tcp.state == vmxdeck::host_service::TcpSourceState::Listening) ||
        (snap.web.state == vmxdeck::host_service::WebSourceState::Listening);
    if (bServesNetwork)
    {
        // What a TCP client pins (server_test_client --host-key).
        fmt::print("HOST KEY {}\n", pHostKey->fingerprint());
    }
    (void)std::fflush(stdout);

    while (!isShutdownRequested())
    {
        if (opts.bPair && bServesNetwork && !pPairing->activeCode())
        {
            showPairingCode(*pPairing, opts, pHostKey->fingerprint());
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    host.stop();
    removeShutdownHandlers();
    return EXIT_SUCCESS;
}

} // namespace
