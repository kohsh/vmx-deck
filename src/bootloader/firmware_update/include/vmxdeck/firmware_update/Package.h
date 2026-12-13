/**
 * @file Package.h
 * @ingroup vmxdeck_firmware_update
 * @brief A firmware package (`.vxfw`): the 256-byte header and the body.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmxdeck/firmware_image/image_header.h>

/* ==== Standard Library Includes =========================================== */
#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace vmxdeck::firmware_update
{

/** @brief A package failed a check; the message says which. */
class PackageError : public std::runtime_error
{
  public:
    using std::runtime_error::runtime_error;
};

/** @brief A checked firmware package. */
class Package
{
  public:
    /** @brief An Ed25519 public key. */
    using PublicKey = std::array<uint8_t, 32>;

    /**
     * @brief Checks and keeps @p bytes: the header (magic, CRC, fields), the
     *        body size, the body CRC and the body hash. The signature is
     *        checked separately (isSignedBy()).
     * @throws PackageError naming the first failed check.
     */
    static Package parse(std::span<const uint8_t> bytes);

    /** @brief Reads and parses the file at @p path. */
    static Package load(const std::filesystem::path &path);

    /** @brief The header's fields. */
    [[nodiscard]] const vmxDeckFwHeader_t &header() const
    {
        return m_header;
    }

    /** @brief The header as sent to `BEGIN`. */
    [[nodiscard]] const std::array<uint8_t, VMXDECK_FW_HEADER_SIZE> &
    headerBytes() const
    {
        return m_headerBytes;
    }

    /** @brief The body. */
    [[nodiscard]] std::span<const uint8_t> body() const
    {
        return m_body;
    }

    /** @brief The whole package. */
    [[nodiscard]] std::vector<uint8_t> bytes() const;

    /** @brief True if the header claims an Ed25519 signature. */
    [[nodiscard]] bool isSigned() const;

    /** @brief True if the header's signature checks against @p key. */
    [[nodiscard]] bool isSignedBy(const PublicKey &key) const;

    /** @brief The version as `major.minor.patch`. */
    [[nodiscard]] std::string versionString() const;

    /** @brief Formats a packed version as `major.minor.patch`. */
    static std::string formatVersion(uint32_t version);

  private:
    vmxDeckFwHeader_t                           m_header{};
    std::array<uint8_t, VMXDECK_FW_HEADER_SIZE> m_headerBytes{};
    std::vector<uint8_t>                        m_body;
};

} // namespace vmxdeck::firmware_update
