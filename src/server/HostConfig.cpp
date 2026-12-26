/**
 * @file HostConfig.cpp
 * @ingroup vmxdeck_server
 * @brief Maps `server`'s options onto the `vmxdeck::host_service::ClientHost` it
 *        runs.
 */

/* ==== Application Includes ================================================ */
#include "HostConfig.h"

/* ==== Library Includes ==================================================== */
#include <vmxdeck/secure_identity/secure_identity.h>
#include <vmxdeck/web_assets/WebAssets.h>

/* ==== Standard Library Includes =========================================== */
#include <chrono>
#include <memory>
#include <utility>

namespace vmxdeck::server
{

/* ==== Public Function Implementations ===================================== */

vmxdeck::host_service::ClientHostConfig
makeClientHostConfig
(
    const ServerOptions                     &opts,
    std::function<void(const std::string &)> logFn
)
{
    vmxdeck::host_service::ClientHostConfig cfg;
    cfg.serial.bEnabled    = opts.bServeSerial;
    cfg.serial.port        = opts.serialPort;
    cfg.serial.baudRate    = opts.baudRate;
    cfg.tcp.bEnabled       = opts.bServeTcp;
    cfg.tcp.bindHost       = opts.bindAddr;
    cfg.tcp.port           = opts.tcpPort;
    cfg.tcp.maxConnections = opts.maxClients;
    cfg.web.bEnabled       = opts.bServeWeb;
    cfg.web.bindHost       = opts.webBindAddr;
    cfg.web.port           = opts.webPort;
    cfg.web.maxConnections = opts.maxClients;
    cfg.web.assets         = vmxdeck::web_assets::findWebAsset;
    cfg.defaultPeakPeriod =
        std::chrono::milliseconds(opts.peakSamplingPeriodMs);
    cfg.heartbeatTimeout = std::chrono::milliseconds(opts.heartbeatTimeoutMs);
    cfg.maxVolume        = static_cast<float>(opts.maxVolumePercent) / 100.0F;
    cfg.logCallback      = std::move(logFn);
    cfg.pPairing         = std::make_shared<embr::link::PairingStore>(
        VMXDECK_PAIRING_FILE_TAG, opts.pairingFile
    );
    cfg.bRequirePairing = opts.bRequirePairing;
    std::string keyError;
    cfg.pHostKey = embr::link::HostKey::loadOrCreate(
        opts.hostKeyFile, VMXDECK_HOST_KEY_FILE_TAG, keyError
    );
    if (!cfg.pHostKey)
    {
        throw std::runtime_error("Host key: " + keyError);
    }
    if (!keyError.empty() && cfg.logCallback)
    {
        cfg.logCallback("Host key: " + keyError);
    }
    return cfg;
}

} // namespace vmxdeck::server
