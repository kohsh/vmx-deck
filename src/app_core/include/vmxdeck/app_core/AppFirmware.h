/**
 * @file AppFirmware.h
 * @ingroup vmxdeck_app_core
 * @brief What a host app shows to manage a deck's firmware: a package's
 *        details, and what installing it on a deck would be.
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <cstdint>
#include <string>
#include <vector>

namespace vmxdeck::app_core
{

/**
 * @brief A firmware package (`.embr`), as `AppCore::inspectFirmwarePackage()`
 *        reads it.
 *
 * Plain values only, so Swift and C++/CLI can read it directly.
 */
struct FirmwarePackageInfo
{
    bool        bValid  = false; /**< False if the file isn't a package. */
    uint32_t    version = 0U;    /**< major << 24 | minor << 16 | patch. */
    uint32_t    boardId = 0U;    /**< The board it is built for. */
    bool        bDebug  = false; /**< Built from a debug preset. */
    bool        bSigned = false; /**< Carries a signature. */
    std::string gitSha;          /**< The commit it was built from (hex,
                                      empty if not recorded). */
};

/** @brief What installing a package on a deck would do, by version. */
enum class FirmwareInstallKind : uint8_t
{
    Update,    /**< The package is newer than the deck's firmware (or the
                    deck's is unknown). */
    Reinstall, /**< The same version. */
    Downgrade, /**< The package is older: ask first. */
};

/**
 * @brief A published deck firmware package (`embr::boot::FirmwareRelease`),
 *        in plain values for Swift and C++/CLI.
 */
struct FirmwareReleaseInfo
{
    std::string version;          /**< `"0.5.0"`. */
    uint32_t    versionCode = 0U; /**< `major << 24 | minor << 16 | patch`. */
    std::string boardTag;         /**< Asset board tag (`"blackpill-f411"`). */
    std::string tag;              /**< Release tag (`"v0.5.0"`). */
    std::string assetName;        /**< Package asset file name. */
    std::string assetUrl;         /**< Package download URL. */
    std::string sumsUrl;          /**< `SHA256SUMS` download URL. */
    std::string publishedAt;      /**< ISO-8601 timestamp, or empty. */
};

/**
 * @brief Outcome of `AppCore::parseGitHubFirmwareReleases()`.
 */
struct FirmwareReleaseListResult
{
    bool bOk = false; /**< False if parsing failed. */
    std::vector<FirmwareReleaseInfo>
                releases; /**< Published packages, newest first. */
    std::string error;    /**< Failure description when `!bOk`. */
};

/**
 * @brief Outcome of `AppCore::verifyFirmwareDownload()`
 *        (`embr::boot::ChecksumStatus`).
 */
enum class FirmwareChecksumStatus : uint8_t
{
    Valid,     /**< Download matches `SHA256SUMS`. */
    NotListed, /**< The asset is not listed in `SHA256SUMS`. */
    Mismatch,  /**< The downloaded bytes do not match `SHA256SUMS`. */
};

} // namespace vmxdeck::app_core
