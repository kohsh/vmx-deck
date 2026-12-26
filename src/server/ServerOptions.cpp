/**
 * @file ServerOptions.cpp
 * @brief `server` command-line parsing (the only CLI11 user in `server`).
 */

/* ==== Application Includes ================================================ */
#include "ServerOptions.h"

/* ==== Library Includes ==================================================== */
#include <CLI/CLI.hpp>

/* ==== Standard Library Includes =========================================== */
#include <ostream>

namespace vmxdeck::server
{

/* ==== Public Function Implementations ===================================== */

ServerOptionsParseResult
parseServerOptions
(
    int                argc,
    const char *const *ppArgv,
    std::ostream      &out,
    std::ostream      &err
)
{
    ServerOptions opts;
    CLI::App      cli{"VMX Deck host " VMXDECK_VERSION};

    const auto *pTcpOpt = cli.add_option(
        "--tcp", opts.tcpPort,
        "Serve TCP clients on this port (0 for an ephemeral port; e.g. --tcp "
        "9000)"
    );
    const auto *pSerialOpt = cli.add_option(
        "-s,--serial", opts.serialPort,
        "Serve a serial device path (e.g. /dev/cu.usbmodem*, COM3) or 'auto' "
        "for every VMX Deck device (default when neither --tcp nor --serial is "
        "given; may be combined with --tcp)"
    );

    const auto *pWebOpt =
        cli.add_option(
               "--web", opts.webPort,
               "Serve the web mixer page and browser clients over HTTP and "
               "WebSocket, on this port (default: 8080; 0 for an ephemeral "
               "port). Reachable from the local network; see --web-bind"
        )
            ->expected(0, 1)
            // A bare --web takes this, not an empty value.
            ->default_str("8080");
    cli.add_option(
        "--web-bind", opts.webBindAddr,
        "Web mixer bind address (default: 0.0.0.0, the local network; "
        "127.0.0.1 keeps it on this host)"
    );

    cli.add_flag(
        "--pair", opts.bPair,
        "Show a pairing code and QR code (renewed when used or expired) "
        "for network clients to pair with"
    );
    cli.add_option(
        "--pairing-file", opts.pairingFile,
        "Keep paired clients in this file across runs (default: in memory)"
    );
    cli.add_option(
        "--host-key-file", opts.hostKeyFile,
        "Keep the host's encryption key in this file, so paired clients "
        "recognise it across runs (default: a new key every run)"
    );
    cli.add_option(
        "--app-volumes-file", opts.appVolumesFile,
        "Remember each app's volume in this file and restore it when the "
        "app plays again (default: off)"
    );
    cli.add_option(
           "--max-volume", opts.maxVolumePercent,
           "The highest volume clients may set, in percent (100 to 150, "
           "default: 100). Only Linux can go above 100"
    )
        ->check(CLI::Range(100, 150));
    bool bNoPairing = false;
    cli.add_flag(
        "--no-pairing", bNoPairing,
        "Let network clients in without pairing (trusted networks only)"
    );

    cli.add_option(
        "--bind", opts.bindAddr, "TCP bind address (default: 127.0.0.1)"
    );
    cli.add_option(
        "--max-clients", opts.maxClients,
        "Most TCP clients served at once (default: 8)"
    );
    cli.add_option(
        "-b,--baud", opts.baudRate, "Serial baud rate (default: 115200)"
    );
    cli.add_option(
        "-p,--peakSamplingPeriod", opts.peakSamplingPeriodMs,
        "Default peak meter sampling period in ms; 0 disables "
        "sampling"
    );
    cli.add_option(
        "--heartbeatTimeout", opts.heartbeatTimeoutMs,
        "Client heartbeat timeout in ms; 0 disables timeout"
    );
    cli.add_flag(
        "--mock-mixer", opts.bMockMixer,
        "Use synthetic mock audio devices/sessions instead of OS mixer"
    );
    cli.add_flag(
        "--list-ports", opts.bListPorts,
        "List detected serial/USB-C ports and VMX Deck auto-detect scores, "
        "then exit"
    );
    auto *pInstall = cli.add_flag(
        "--install", opts.bInstall,
        "Linux: start this server whenever you log in, with the other options "
        "given here, and offer to set up access to decks on USB. Then exit"
    );
    cli.add_flag("--uninstall", opts.bUninstall, "Linux: undo --install")
        ->excludes(pInstall);
    cli.add_option(
        "--update-firmware", opts.updateFirmwarePackage,
        "Install this firmware package (.embr) on the deck at --serial (or the "
        "one plugged in), then exit. Quit the VMX Deck app first: it holds "
        "the deck's port"
    );
    cli.add_option(
        "--response-timeout-ms", opts.responseTimeoutMs,
        "With --update-firmware: how long the deck's bootloader may take to "
        "answer (default 500; more for an emulated deck)"
    );
    bool bShowVersion = false;
    cli.add_flag("--version", bShowVersion, "Print the version, then exit");
    cli.add_flag("-v,--verbose", opts.bVerbose, "Include vmx DEBUG logs");
    cli.add_flag(
        "-q,--quiet", opts.bQuiet, "Suppress live server & vmx diagnostic logs"
    );

    try
    {
        cli.parse(argc, ppArgv);
    }
    catch (const CLI::ParseError &e)
    {
        return {.options = std::nullopt, .exitCode = cli.exit(e, out, err)};
    }

    opts.bRequirePairing = !bNoPairing;
    if (bShowVersion)
    {
        out << VMXDECK_VERSION << '\n';
        return {.options = std::nullopt, .exitCode = 0};
    }

    opts.bServeTcp    = pTcpOpt->count() > 0U;
    opts.bServeWeb    = pWebOpt->count() > 0U;
    opts.bServeSerial = (pSerialOpt->count() > 0U) || !opts.bServeTcp;
    if (opts.serialPort == "auto")
    {
        opts.serialPort.clear();
    }

    return {.options = opts, .exitCode = 0};
}

} // namespace vmxdeck::server
