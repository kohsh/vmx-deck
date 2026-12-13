/**
 * @file Package.cpp
 * @ingroup embr_boot_update
 * @brief Firmware package parsing and checks.
 */

/* ==== Library Includes ==================================================== */
#include <embr/boot/image/crc32.h>
#include <embr/boot/image/image_crypto.h>
#include <embr/boot/update/Package.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>

namespace embr::boot
{

/* ==== Forward Declarations ================================================ */

namespace
{

const char *
verdictText
(
    embrBootImageHeaderVerdict_t verdict
)
{
    switch (verdict)
    {
        case EMBR_BOOT_IMAGE_HEADER_OK: return "ok";
        case EMBR_BOOT_IMAGE_HEADER_BAD_MAGIC:
            return "not a firmware package (bad magic)";
        case EMBR_BOOT_IMAGE_HEADER_BAD_VERSION:
            return "unknown header version";
        case EMBR_BOOT_IMAGE_HEADER_BAD_SIZE: return "unknown header size";
        case EMBR_BOOT_IMAGE_HEADER_BAD_CRC: return "header CRC mismatch";
        case EMBR_BOOT_IMAGE_HEADER_WRONG_BOARD: return "wrong board";
        case EMBR_BOOT_IMAGE_HEADER_BAD_LOAD_ADDRESS:
            return "wrong load address";
        case EMBR_BOOT_IMAGE_HEADER_BODY_EMPTY: return "empty body";
        case EMBR_BOOT_IMAGE_HEADER_BODY_TOO_LARGE:
            return "body larger than the package";
        case EMBR_BOOT_IMAGE_HEADER_BODY_UNALIGNED:
            return "body size not a multiple of 4";
        case EMBR_BOOT_IMAGE_HEADER_NEEDS_NEWER_BOOTLOADER:
            return "needs a newer bootloader";
        case EMBR_BOOT_IMAGE_HEADER_UNKNOWN_SIGNATURE_SCHEME:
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
    if (bytes.size() < EMBR_BOOT_IMAGE_HEADER_SIZE)
    {
        throw PackageError("package shorter than its header");
    }
    Package package;
    std::copy_n(
        bytes.begin(), EMBR_BOOT_IMAGE_HEADER_SIZE,
        package.m_headerBytes.begin()
    );
    embrBootImageHeaderDecode(package.m_headerBytes.data(), &package.m_header);

    // Structural checks only: the device decides the board and limits.
    const embrBootImageLimits_t limits = {
        .boardId     = package.m_header.boardId,
        .loadAddress = package.m_header.loadAddress,
        .maxBodySize =
            static_cast<uint32_t>(bytes.size() - EMBR_BOOT_IMAGE_HEADER_SIZE),
        .protocolMinor = 0xFFFFU,
    };
    const auto verdict =
        embrBootImageHeaderCheck(package.m_headerBytes.data(), &limits, true);
    if (verdict != EMBR_BOOT_IMAGE_HEADER_OK)
    {
        throw PackageError(verdictText(verdict));
    }
    if (package.m_header.bodySize != bytes.size() - EMBR_BOOT_IMAGE_HEADER_SIZE)
    {
        throw PackageError("body size doesn't match the package size");
    }
    package.m_body.assign(
        bytes.begin() + EMBR_BOOT_IMAGE_HEADER_SIZE, bytes.end()
    );

    const uint32_t crc = embrBootImageCrc32Update(
        EMBR_BOOT_IMAGE_CRC32_INIT, package.m_body.data(), package.m_body.size()
    );
    if (crc != package.m_header.bodyCrc)
    {
        throw PackageError("body CRC mismatch");
    }
    embrBootImageHash_t hash;
    embrBootImageHashInit(&hash);
    embrBootImageHashUpdate(
        &hash, package.m_body.data(), package.m_body.size()
    );
    std::array<uint8_t, EMBR_BOOT_IMAGE_BODY_HASH_SIZE> digest{};
    embrBootImageHashFinal(&hash, digest.data());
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
    return m_header.signatureScheme == EMBR_BOOT_IMAGE_SIG_ED25519;
}

bool
Package::isSignedBy
(
    const PublicKey &key
) const
{
    return isSigned() &&
           embrBootImageSignatureCheck(m_headerBytes.data(), key.data());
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

} // namespace embr::boot
