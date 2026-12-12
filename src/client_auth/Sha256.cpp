/**
 * @file Sha256.cpp
 * @brief SHA-256, after FIPS 180-4 section 6.2.
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_auth/Sha256.h>

/* ==== Standard Library Includes =========================================== */
#include <bit>

namespace vmxdeck::client_auth
{

/* ==== Internal Constants ================================================== */

namespace
{

constexpr std::array<uint32_t, 64U> kRoundConstants = {
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU,
    0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U, 0xd807aa98U, 0x12835b01U,
    0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U,
    0xc19bf174U, 0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU,
    0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU, 0x983e5152U,
    0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U,
    0x06ca6351U, 0x14292967U, 0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU,
    0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U,
    0xd6990624U, 0xf40e3585U, 0x106aa070U, 0x19a4c116U, 0x1e376c08U,
    0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU,
    0x682e6ff3U, 0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U,
    0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U,
};

constexpr std::array<uint32_t, 8U> kInitialHash = {
    0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
    0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U,
};

constexpr size_t kBlockSize = 64U;

/** @brief Mixes one 64-byte block into @p state. */
void
compressBlock
(
    std::array<uint32_t, 8U> &state,
    const uint8_t            *pBlock
)
{
    std::array<uint32_t, 64U> words{};
    for (size_t i = 0U; i < 16U; ++i)
    {
        words[i] = (static_cast<uint32_t>(pBlock[(i * 4U)]) << 24U) |
                   (static_cast<uint32_t>(pBlock[(i * 4U) + 1U]) << 16U) |
                   (static_cast<uint32_t>(pBlock[(i * 4U) + 2U]) << 8U) |
                   static_cast<uint32_t>(pBlock[(i * 4U) + 3U]);
    }
    for (size_t i = 16U; i < 64U; ++i)
    {
        const uint32_t s0 = std::rotr(words[i - 15U], 7) ^
                            std::rotr(words[i - 15U], 18) ^
                            (words[i - 15U] >> 3U);
        const uint32_t s1 = std::rotr(words[i - 2U], 17) ^
                            std::rotr(words[i - 2U], 19) ^
                            (words[i - 2U] >> 10U);
        words[i]          = words[i - 16U] + s0 + words[i - 7U] + s1;
    }

    uint32_t a = state[0];
    uint32_t b = state[1];
    uint32_t c = state[2];
    uint32_t d = state[3];
    uint32_t e = state[4];
    uint32_t f = state[5];
    uint32_t g = state[6];
    uint32_t h = state[7];
    for (size_t i = 0U; i < 64U; ++i)
    {
        const uint32_t sum1 =
            std::rotr(e, 6) ^ std::rotr(e, 11) ^ std::rotr(e, 25);
        const uint32_t choose = (e & f) ^ (~e & g);
        const uint32_t temp1 =
            h + sum1 + choose + kRoundConstants[i] + words[i];
        const uint32_t sum0 =
            std::rotr(a, 2) ^ std::rotr(a, 13) ^ std::rotr(a, 22);
        const uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
        const uint32_t temp2    = sum0 + majority;
        h                       = g;
        g                       = f;
        f                       = e;
        e                       = d + temp1;
        d                       = c;
        c                       = b;
        b                       = a;
        a                       = temp1 + temp2;
    }
    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
    state[5] += f;
    state[6] += g;
    state[7] += h;
}

} // namespace

/* ==== Public Function Implementations ===================================== */

Sha256Digest
Sha256::digest
(
    std::span<const uint8_t> data
)
{
    std::array<uint32_t, 8U> state = kInitialHash;

    size_t offset = 0U;
    while ((data.size() - offset) >= kBlockSize)
    {
        compressBlock(state, data.subspan(offset, kBlockSize).data());
        offset += kBlockSize;
    }

    // The tail, a 1 bit, zeros, and the message length in bits (big-endian),
    // in one or two blocks.
    std::array<uint8_t, kBlockSize * 2U> tail{};
    const size_t                         rest = data.size() - offset;
    for (size_t i = 0U; i < rest; ++i)
    {
        tail[i] = data[offset + i];
    }
    tail[rest]                = 0x80U;
    const size_t   tailLength = (rest < 56U) ? kBlockSize : (kBlockSize * 2U);
    const uint64_t bitLength  = static_cast<uint64_t>(data.size()) * 8U;
    for (size_t i = 0U; i < 8U; ++i)
    {
        tail[tailLength - 1U - i] =
            static_cast<uint8_t>((bitLength >> (8U * i)) & 0xFFU);
    }
    for (size_t block = 0U; block < tailLength; block += kBlockSize)
    {
        compressBlock(state, &tail.at(block));
    }

    Sha256Digest out{};
    for (size_t i = 0U; i < state.size(); ++i)
    {
        out[(i * 4U)]      = static_cast<uint8_t>(state[i] >> 24U);
        out[(i * 4U) + 1U] = static_cast<uint8_t>(state[i] >> 16U);
        out[(i * 4U) + 2U] = static_cast<uint8_t>(state[i] >> 8U);
        out[(i * 4U) + 3U] = static_cast<uint8_t>(state[i]);
    }
    return out;
}

bool
Sha256::equalConstantTime
(
    const Sha256Digest &lhs,
    const Sha256Digest &rhs
)
{
    uint8_t diff = 0U;
    for (size_t i = 0U; i < lhs.size(); ++i)
    {
        diff = static_cast<uint8_t>(
            static_cast<unsigned>(diff) |
            (static_cast<unsigned>(lhs[i]) ^ static_cast<unsigned>(rhs[i]))
        );
    }
    return diff == 0U;
}

} // namespace vmxdeck::client_auth
