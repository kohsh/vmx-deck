/**
 * @file main.cpp
 * @brief `vmxdeck_fwtool`: makes signing keys and firmware packages, and talks
 *        to the VMX Deck bootloader (info, update, reboot) over a serial port
 *        or a TCP socket. The test host for the bootloader's update flows.
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/bootloader_board/bl_board.h>
#include <vmxdeck/firmware_update/BootloaderClient.h>
#include <vmxdeck/firmware_update/PackageBuilder.h>
#include <vmxdeck/firmware_update/StreamTransport.h>
#include <vmxdeck/firmware_update/Updater.h>

#include <CLI/CLI.hpp>

/* ==== Standard Library Includes =========================================== */
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <random>
#include <sstream>
#include <thread>

namespace fu = vmxdeck::firmware_update;

namespace
{

std::string
toHex
(
    std::span<const uint8_t> bytes
)
{
    std::ostringstream out;
    for (const uint8_t b : bytes)
    {
        out << std::hex << std::setw(2) << std::setfill('0')
            << static_cast<unsigned>(b);
    }
    return out.str();
}

std::vector<uint8_t>
readFile
(
    const std::string &path
)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
    {
        throw std::runtime_error("cannot open " + path);
    }
    return {std::istreambuf_iterator<char>(in),
            std::istreambuf_iterator<char>()};
}

std::string
readText
(
    const std::string &path
)
{
    const auto bytes = readFile(path);
    return {bytes.begin(), bytes.end()};
}

void
writeFile
(
    const std::string       &path,
    std::span<const uint8_t> bytes
)
{
    std::ofstream out(path, std::ios::binary);
    out.write(
        reinterpret_cast<const char *>(bytes.data()),
        static_cast<std::streamsize>(bytes.size())
    );
    if (!out)
    {
        throw std::runtime_error("cannot write " + path);
    }
}

const char *
stateName
(
    uint8_t state
)
{
    static const char *const kNames[] = {
        "idle", "consent", "erasing", "receiving", "finished",
    };
    return state < std::size(kNames) ? kNames[state] : "?";
}

const char *
reasonName
(
    uint8_t reason
)
{
    static const char *const kNames[] = {
        "none",       "requested", "button",        "no-app",
        "unfinished", "corrupt",   "failed-trials", "crash-loop",
    };
    return reason < std::size(kNames) ? kNames[reason] : "?";
}

const char *
stageName
(
    fu::UpdateStage stage
)
{
    switch (stage)
    {
        case fu::UpdateStage::Checking: return "checking";
        case fu::UpdateStage::WaitingForConsent: return "waiting-for-consent";
        case fu::UpdateStage::Erasing: return "erasing";
        case fu::UpdateStage::Writing: return "writing";
        case fu::UpdateStage::Verifying: return "verifying";
        case fu::UpdateStage::Rebooting: return "rebooting";
        case fu::UpdateStage::Done: return "done";
    }
    return "?";
}

/** @brief Opens @p spec, retrying while a device re-enumerates. */
std::unique_ptr<fu::StreamTransport>
openWithRetry
(
    const std::string &spec,
    int                waitMs
)
{
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(waitMs);
    while (true)
    {
        try
        {
            return fu::StreamTransport::open(spec);
        }
        catch (const fu::TransportClosed &)
        {
            if (std::chrono::steady_clock::now() >= deadline)
            {
                throw;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
    }
}

int
cmdKeygen
(
    const std::string &outPath
)
{
    std::random_device      rd;
    std::array<uint8_t, 32> seed{};
    for (auto &b : seed)
    {
        b = static_cast<uint8_t>(rd());
    }
    const auto key = fu::SigningKey::fromSeed(seed);
    if (!outPath.empty())
    {
        const std::string text = toHex(seed) + "\n";
        writeFile(
            outPath,
            std::span(
                reinterpret_cast<const uint8_t *>(text.data()), text.size()
            )
        );
    }
    else
    {
        std::cout << "seed=" << toHex(seed) << "\n";
    }
    std::cout << "public_key=" << toHex(key.publicKey) << "\n";
    return 0;
}

int
cmdPublicKey
(
    const std::string &keyPath
)
{
    const auto key = fu::SigningKey::fromSeedHex(readText(keyPath));
    std::cout << "public_key=" << toHex(key.publicKey) << "\n";
    return 0;
}

struct PackArgs
{
    std::string input;
    std::string output;
    std::string version = "0.0.1";
    std::string keyPath;
    unsigned    keyId       = 0;
    uint32_t    boardId     = VMXDECK_BL_BOARD_ID;
    uint32_t    loadAddress = VMXDECK_BL_APP_LOAD_ADDRESS;
    std::string gitSha;
};

int
cmdPack
(
    const PackArgs &args
)
{
    fu::PackageInfo info;
    info.boardId     = args.boardId;
    info.loadAddress = args.loadAddress;
    info.version     = fu::PackageBuilder::parseVersion(args.version);
    for (size_t i = 0; i + 1 < args.gitSha.size() && i / 2 < info.gitSha.size();
         i += 2)
    {
        info.gitSha[i / 2] = static_cast<uint8_t>(
            std::stoul(args.gitSha.substr(i, 2), nullptr, 16)
        );
    }
    std::optional<fu::SigningKey> key;
    if (!args.keyPath.empty())
    {
        key = fu::SigningKey::fromSeedHex(readText(args.keyPath));
    }
    const auto package = fu::PackageBuilder::build(
        readFile(args.input), info, key, static_cast<uint8_t>(args.keyId)
    );
    writeFile(args.output, package.bytes());
    std::cout << "package=" << args.output
              << " version=" << package.versionString()
              << " body_size=" << package.header().bodySize
              << " signed=" << (key ? "yes" : "no") << "\n";
    return 0;
}

int
cmdInspect
(
    const std::string &path,
    const std::string &keyPath
)
{
    const auto  package = fu::Package::load(path);
    const auto &h       = package.header();
    std::cout << "version=" << package.versionString() << std::hex
              << " board_id=0x" << h.boardId << " load_address=0x"
              << h.loadAddress << std::dec << " body_size=" << h.bodySize
              << " signed=" << (package.isSigned() ? "yes" : "no")
              << " key_id=" << static_cast<unsigned>(h.keyId)
              << " body_hash=" << toHex(std::span(h.bodyHash, 32)) << "\n";
    if (!keyPath.empty())
    {
        const auto key = fu::SigningKey::fromSeedHex(readText(keyPath));
        std::cout << "signature="
                  << (package.isSignedBy(key.publicKey) ? "valid" : "invalid")
                  << "\n";
    }
    return 0;
}

int
cmdInfo
(
    fu::BootloaderClient &client
)
{
    const auto reply = client.getInfo();
    if (!reply.ok())
    {
        std::cout << "status=" << fu::Updater::statusName(reply.status) << "\n";
        return 1;
    }
    const auto &p = reply.value.prefix;
    std::cout << "protocol=" << p.protocolMajor << "." << p.protocolMinor
              << " bootloader="
              << fu::Package::formatVersion(p.bootloaderVersion) << std::hex
              << " board_id=0x" << p.boardId << " slot=0x" << p.slotAddress
              << std::dec << " slot_size=" << p.slotSize
              << " state=" << stateName(p.state)
              << " reason=" << reasonName(p.entryReason)
              << " app_status=" << (p.appStatus & 0x0FU)
              << " trials_used=" << (p.appStatus >> 4U)
              << " upload_status=" << static_cast<unsigned>(p.uploadStatus)
              << " app_version=" << fu::Package::formatVersion(p.appVersion)
              << " crash_count="
              << static_cast<unsigned>(reply.value.crashCount) << std::hex
              << " last_fault=0x" << reply.value.lastFault << " option_bytes=0x"
              << p.optionBytes << std::dec
              << " uid=" << toHex(std::span(p.uid, sizeof p.uid)) << "\n";
    return 0;
}

int
cmdUpdate
(
    fu::BootloaderClient     &client,
    const std::string        &packagePath,
    const fu::UpdaterOptions &options
)
{
    const auto  package = fu::Package::load(packagePath);
    fu::Updater updater(client, options);
    std::string lastStage;
    int         lastPercent = -1;
    const auto  result      = updater.run(
        package,
        [&](const fu::UpdateProgress &progress)
        {
            const std::string stage = stageName(progress.stage);
            const int         percent =
                progress.total
                    ? static_cast<int>(100ULL * progress.done / progress.total)
                    : 0;
            if (stage != lastStage || percent / 10 != lastPercent / 10)
            {
                std::cout << "progress stage=" << stage
                          << " percent=" << percent << "\n"
                          << std::flush;
                lastStage   = stage;
                lastPercent = percent;
            }
        }
    );
    std::cout << "result=" << (result.ok() ? "ok" : "error")
              << " error=" << fu::Updater::errorName(result.error)
              << " device_status="
              << fu::Updater::statusName(result.deviceStatus)
              << " resumed=" << (result.bResumed ? "yes" : "no")
              << " consented=" << (result.bConsented ? "yes" : "no")
              << " message=\"" << result.message << "\"\n";
    return result.ok() ? 0 : 1;
}

/** @brief Parses the command line and runs the command. */
int
run
(
    int                argc,
    const char *const *ppArgv
)
{
    CLI::App cli{
        "VMX Deck firmware tool: keys, packages and bootloader updates"};
    cli.require_subcommand(1);

    std::string keyOut;
    auto       *pKeygen = cli.add_subcommand(
        "keygen", "Make an Ed25519 signing key (a 32-byte seed)"
    );
    pKeygen->add_option(
        "--out", keyOut, "Write the seed (hex) here instead of printing it"
    );

    std::string keyIn;
    auto       *pPub =
        cli.add_subcommand("pubkey", "Print the public key of a seed file");
    pPub->add_option("--key", keyIn, "Seed file (64 hex digits)")->required();

    PackArgs pack;
    auto    *pPack = cli.add_subcommand(
        "pack", "Make a .vxfw package from an app's raw binary"
    );
    pPack
        ->add_option(
            "--in", pack.input, "The app's .bin, linked at the load address"
        )
        ->required();
    pPack->add_option("--out", pack.output, "The package to write")->required();
    pPack->add_option("--version", pack.version, "major.minor.patch");
    pPack->add_option(
        "--key", pack.keyPath, "Seed file to sign with (unsigned without)"
    );
    pPack->add_option("--key-id", pack.keyId, "The bootloader key slot's id");
    pPack->add_option(
        "--board-id", pack.boardId, "Board id (default: the Black Pill)"
    );
    pPack->add_option(
        "--load-address", pack.loadAddress, "Where the body runs"
    );
    pPack->add_option(
        "--git-sha", pack.gitSha, "Commit (hex), recorded in the header"
    );

    std::string inspectPath;
    std::string inspectKey;
    auto       *pInspect =
        cli.add_subcommand("inspect", "Check a package and print its header");
    pInspect->add_option("package", inspectPath)->required();
    pInspect->add_option(
        "--key", inspectKey, "Also check the signature against this seed's key"
    );

    std::string port;
    int         openWaitMs = 5000;
    const auto  addPort    = [&](CLI::App *pSub)
    {
        pSub->add_option("--port", port, "Serial port, or tcp:HOST:PORT")
            ->required();
        pSub->add_option(
            "--open-wait-ms", openWaitMs,
            "Keep trying to open the port this long"
        );
    };

    auto *pInfo =
        cli.add_subcommand("info", "Ask the bootloader what it holds");
    addPort(pInfo);

    std::string        updatePath;
    fu::UpdaterOptions updateOptions;
    bool               bNoReboot      = false;
    int                consentSeconds = 70;
    auto              *pUpdate =
        cli.add_subcommand("update", "Update a deck in update mode");
    addPort(pUpdate);
    pUpdate->add_option("package", updatePath)->required();
    pUpdate->add_flag(
        "--force-erase", updateOptions.bForceErase,
        "Erase even if the upload could resume"
    );
    pUpdate->add_flag(
        "--no-reboot", bNoReboot, "Stay in the bootloader afterwards"
    );
    pUpdate->add_option(
        "--consent-seconds", consentSeconds,
        "How long to wait for the knob press"
    );

    bool  bStay   = false;
    auto *pReboot = cli.add_subcommand(
        "reboot", "Restart the deck (into the app, or --stay)"
    );
    addPort(pReboot);
    pReboot->add_flag("--stay", bStay, "Restart into the bootloader");

    std::string touchPort;
    auto       *pEnter = cli.add_subcommand(
        "enter", "Ask a running app to restart into its bootloader"
    );
    pEnter->add_option("--port", touchPort, "The app's serial port")
        ->required();

    try
    {
        cli.parse(argc, ppArgv);
    }
    catch (const CLI::ParseError &e)
    {
        return cli.exit(e);
    }

    try
    {
        if (pKeygen->parsed())
        {
            return cmdKeygen(keyOut);
        }
        if (pPub->parsed())
        {
            return cmdPublicKey(keyIn);
        }
        if (pPack->parsed())
        {
            return cmdPack(pack);
        }
        if (pInspect->parsed())
        {
            return cmdInspect(inspectPath, inspectKey);
        }
        if (pEnter->parsed())
        {
            fu::StreamTransport::touch1200(touchPort);
            std::cout << "result=ok\n";
            return 0;
        }
        auto                 pTransport = openWithRetry(port, openWaitMs);
        fu::BootloaderClient client(*pTransport);
        if (pInfo->parsed())
        {
            return cmdInfo(client);
        }
        if (pUpdate->parsed())
        {
            updateOptions.bReboot        = !bNoReboot;
            updateOptions.consentTimeout = std::chrono::seconds(consentSeconds);
            return cmdUpdate(client, updatePath, updateOptions);
        }
        if (pReboot->parsed())
        {
            const auto status = client.reboot(
                bStay ? VMXDECK_BL_REBOOT_STAY : VMXDECK_BL_REBOOT_APP
            );
            std::cout << "status=" << fu::Updater::statusName(status) << "\n";
            return status == VMXDECK_BL_OK ? 0 : 1;
        }
    }
    catch (const std::exception &e)
    {
        std::cerr << "error: " << e.what() << "\n";
        std::cout << "result=error message=\"" << e.what() << "\"\n";
        return 1;
    }
    return 1;
}

} // namespace

/* ==== Public Function Implementations ===================================== */

/** @brief Process entry point: 0 on success, 1 on any failure. */
int
main
(
    int   argc,
    char *ppArgv[]
)
{
    try
    {
        return run(argc, ppArgv);
    }
    catch (...)
    {
        std::cerr << "error: unexpected failure\n";
    }
    return 1;
}
