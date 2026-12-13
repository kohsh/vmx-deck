/**
 * @file Package.cpp
 * @ingroup vmxdeck_firmware_update
 * @brief Firmware package parsing and checks.
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/firmware_image/crc32.h>
#include <vmxdeck/firmware_image/image_crypto.h>
#include <vmxdeck/firmware_update/Package.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>

namespace vmxdeck::firmware_update
{

/* ==== Forward Declarations ================================================ */

namespace
{

const char *
verdictText
(
    vmxDeckFwHeaderVerdict_t verdict
)
{
    switch (verdict)
    {
        case VMXDECK_FW_HEADER_OK: return "ok";
        case VMXDECK_FW_HEADER_BAD_MAGIC:
            return "not a firmware package (bad magic)";
        case VMXDECK_FW_HEADER_BAD_VERSION: return "unknown header version";
        case VMXDECK_FW_HEADER_BAD_SIZE: return "unknown header size";
        case VMXDECK_FW_HEADER_BAD_CRC: return "header CRC mismatch";
        case VMXDECK_FW_HEADER_WRONG_BOARD: return "wrong board";
        case VMXDECK_FW_HEADER_BAD_LOAD_ADDRESS: return "wrong load address";
        case VMXDECK_FW_HEADER_BODY_EMPTY: return "empty body";
        case VMXDECK_FW_HEADER_BODY_TOO_LARGE:
            return "body larger than the package";
        case VMXDECK_FW_HEADER_BODY_UNALIGNED:
            return "body size not a multiple of 4";
        case VMXDECK_FW_HEADER_NEEDS_NEWER_BOOTLOADER:
            return "needs a newer bootloader";
        case VMXDECK_FW_HEADER_UNKNOWN_SIGNATURE_SCHEME:
            return "unknown signature scheme";
    }
    return "unknown header problem";
}

} // namespace

/* ==== Public Function Implementations ===================================== */

Package
Package::parse
(
    std::span<const uint8_t> bytes
)
{
    if (bytes.size() < VMXDECK_FW_HEADER_SIZE)
    {
        throw PackageError("package shorter than its header");
    }
    Package package;
    std::copy_n(
        bytes.begin(), VMXDECK_FW_HEADER_SIZE, package.m_headerBytes.begin()
    );
    vmxDeckFwHeaderDecode(package.m_headerBytes.data(), &package.m_header);

    // Structural checks only: the device decides the board and limits.
    const vmxDeckFwLimits_t limits = {
        .boardId     = package.m_header.boardId,
        .loadAddress = package.m_header.loadAddress,
        .maxBodySize =
            static_cast<uint32_t>(bytes.size() - VMXDECK_FW_HEADER_SIZE),
        .protocolMinor = 0xFFFFU,
    };
    const auto verdict =
        vmxDeckFwHeaderCheck(package.m_headerBytes.data(), &limits, true);
    if (verdict != VMXDECK_FW_HEADER_OK)
    {
        throw PackageError(verdictText(verdict));
    }
    if (package.m_header.bodySize != bytes.size() - VMXDECK_FW_HEADER_SIZE)
    {
        throw PackageError("body size doesn't match the package size");
    }
    package.m_body.assign(bytes.begin() + VMXDECK_FW_HEADER_SIZE, bytes.end());

    const uint32_t crc = vmxDeckFwCrc32Update(
        VMXDECK_FW_CRC32_INIT, package.m_body.data(), package.m_body.size()
    );
    if (crc != package.m_header.bodyCrc)
    {
        throw PackageError("body CRC mismatch");
    }
    vmxDeckFwHash_t hash;
    vmxDeckFwHashInit(&hash);
    vmxDeckFwHashUpdate(&hash, package.m_body.data(), package.m_body.size());
    std::array<uint8_t, VMXDECK_FW_BODY_HASH_SIZE> digest{};
    vmxDeckFwHashFinal(&hash, digest.data());
    if (std::memcmp(digest.data(), package.m_header.bodyHash, digest.size()) !=
        0)
    {
        throw PackageError("body hash mismatch");
    }
    return package;
}

Package
Package::load
(
    const std::filesystem::path &path
)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
    {
        throw PackageError("cannot open " + path.string());
    }
    const std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(in),
                                     std::istreambuf_iterator<char>()};
    return parse(bytes);
}

std::vector<uint8_t>
Package::bytes() const
{
    std::vector<uint8_t> out(m_headerBytes.begin(), m_headerBytes.end());
    out.insert(out.end(), m_body.begin(), m_body.end());
    return out;
}

bool
Package::isSigned() const
{
    return m_header.signatureScheme == VMXDECK_FW_SIG_ED25519;
}

bool
Package::isSignedBy
(
    const PublicKey &key
) const
{
    return isSigned() &&
           vmxDeckFwSignatureCheck(m_headerBytes.data(), key.data());
}

std::string
Package::versionString() const
{
    return formatVersion(m_header.version);
}

std::string
Package::formatVersion
(
    uint32_t version
)
{
    return std::to_string(version >> 24U) + "." +
           std::to_string((version >> 16U) & 0xFFU) + "." +
           std::to_string(version & 0xFFFFU);
}

} // namespace vmxdeck::firmware_update
