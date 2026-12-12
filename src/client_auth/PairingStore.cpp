/**
 * @file PairingStore.cpp
 * @brief Pairing codes, paired devices, and their persistence.
 *
 * The file is text, one device per line after a header:
 *
 *     vmxdeck-pairing 1
 *     <id>\t<sha256 of token, hex>\t<paired, unix s>\t<last seen, unix s>\t<name>
 *
 * Names are stored with tabs and control characters replaced by spaces. The
 * file is replaced atomically (written beside it, then renamed).
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_auth/PairingStore.h>
#include <vmxdeck/client_auth/SecureRandom.h>
#include <vmxdeck/client_auth/Sha256.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <fstream>
#include <mutex>
#include <sstream>
#include <system_error>

namespace vmxdeck::client_auth
{

/* ==== Internal Types ====================================================== */

namespace
{

constexpr std::string_view kFileHeader       = "vmxdeck-pairing 1";
constexpr uint32_t         kCodeRange        = 1000000U;
constexpr size_t           kDeviceIdBytes    = 8U;
constexpr size_t           kMaxStoredNameLen = VMXDECK_MAX_NAME_LEN;

/** @brief A device as stored: its record and its token's hash. */
struct StoredDevice
{
    PairedDevice device;
    Sha256Digest tokenHash{};
};

std::string
toHex
(
    std::span<const uint8_t> bytes
)
{
    constexpr std::string_view kDigits = "0123456789abcdef";
    std::string                out;
    out.reserve(bytes.size() * 2U);
    for (const uint8_t byte : bytes)
    {
        out.push_back(kDigits[byte >> 4U]);
        out.push_back(kDigits[byte & 0x0FU]);
    }
    return out;
}

bool
fromHex
(
    std::string_view   text,
    std::span<uint8_t> out
)
{
    if (text.size() != (out.size() * 2U))
    {
        return false;
    }
    const auto nibble = [](char c) -> int
    {
        if ((c >= '0') && (c <= '9'))
        {
            return c - '0';
        }
        if ((c >= 'a') && (c <= 'f'))
        {
            return (c - 'a') + 10;
        }
        return -1;
    };
    for (size_t i = 0U; i < out.size(); ++i)
    {
        const int high = nibble(text[i * 2U]);
        const int low  = nibble(text[(i * 2U) + 1U]);
        if ((high < 0) || (low < 0))
        {
            return false;
        }
        out[i] = static_cast<uint8_t>(
            (static_cast<unsigned>(high) << 4U) | static_cast<unsigned>(low)
        );
    }
    return true;
}

/** @brief @p name without control characters, trimmed to the wire limit
 *         (on a UTF-8 boundary); "Unnamed device" if nothing is left. */
std::string
cleanName
(
    std::string_view name
)
{
    std::string out;
    for (const char c : name)
    {
        const auto byte = static_cast<unsigned char>(c);
        out.push_back(((byte < 0x20U) || (byte == 0x7FU)) ? ' ' : c);
    }
    if (out.size() > kMaxStoredNameLen)
    {
        size_t cut = kMaxStoredNameLen;
        while ((cut > 0U) &&
               ((static_cast<unsigned char>(out[cut]) & 0xC0U) == 0x80U))
        {
            --cut;
        }
        out.resize(cut);
    }
    const auto first = out.find_first_not_of(' ');
    if (first == std::string::npos)
    {
        return "Unnamed device";
    }
    const auto last = out.find_last_not_of(' ');
    return out.substr(first, (last - first) + 1U);
}

int64_t
toUnix
(
    std::chrono::system_clock::time_point time
)
{
    return std::chrono::duration_cast<std::chrono::seconds>(
               time.time_since_epoch()
    )
        .count();
}

std::chrono::system_clock::time_point
fromUnix
(
    int64_t seconds
)
{
    return std::chrono::system_clock::time_point(std::chrono::seconds(seconds));
}

} // namespace

/* ==== Private Types ======================================================= */

struct PairingStore::Impl
{
    mutable std::mutex         mutex;
    std::filesystem::path      file;
    Clock                      clock;
    std::vector<StoredDevice>  devices;
    std::optional<PairingCode> code;
    uint32_t                   codeAttempts = 0U;
    std::function<void()>      onChange;
    std::string                lastError;

    [[nodiscard]] std::chrono::system_clock::time_point now() const
    {
        return clock ? clock() : std::chrono::system_clock::now();
    }

    void loadLocked();
    void saveLocked();
    void notify();
};

void
PairingStore::Impl::loadLocked()
{
    devices.clear();
    lastError.clear();
    if (file.empty())
    {
        return;
    }
    std::error_code ec;
    if (!std::filesystem::exists(file, ec))
    {
        return;
    }
    std::ifstream in(file);
    std::string   line;
    if (!in || !std::getline(in, line) || (line != kFileHeader))
    {
        lastError = "could not read " + file.string();
        return;
    }
    while (std::getline(in, line))
    {
        std::vector<std::string> fields;
        std::stringstream        ss(line);
        std::string              field;
        while (std::getline(ss, field, '\t'))
        {
            fields.push_back(field);
        }
        StoredDevice stored;
        if ((fields.size() != 5U) || fields[0].empty() ||
            !fromHex(fields[1], stored.tokenHash))
        {
            continue; // skip damaged lines, keep the rest
        }
        try
        {
            stored.device.pairedAt = fromUnix(std::stoll(fields[2]));
            stored.device.lastSeen = fromUnix(std::stoll(fields[3]));
        }
        catch (const std::exception &)
        {
            continue;
        }
        stored.device.id   = fields[0];
        stored.device.name = cleanName(fields[4]);
        devices.push_back(std::move(stored));
    }
}

void
PairingStore::Impl::saveLocked()
{
    if (file.empty())
    {
        return;
    }
    std::error_code ec;
    if (file.has_parent_path())
    {
        std::filesystem::create_directories(file.parent_path(), ec);
    }
    auto temp  = file;
    temp      += ".tmp";
    {
        std::ofstream out(temp, std::ios::trunc);
        if (!out)
        {
            lastError = "could not write " + temp.string();
            return;
        }
        // Readable only by the user (where the OS supports it).
        std::filesystem::permissions(
            temp,
            std::filesystem::perms::owner_read |
                std::filesystem::perms::owner_write,
            ec
        );
        out << kFileHeader << '\n';
        for (const auto &stored : devices)
        {
            out << stored.device.id << '\t' << toHex(stored.tokenHash) << '\t'
                << toUnix(stored.device.pairedAt) << '\t'
                << toUnix(stored.device.lastSeen) << '\t' << stored.device.name
                << '\n';
        }
        if (!out.flush())
        {
            lastError = "could not write " + temp.string();
            return;
        }
    }
    std::filesystem::rename(temp, file, ec);
    if (ec)
    {
        lastError = "could not replace " + file.string() + ": " + ec.message();
        std::filesystem::remove(temp, ec);
        return;
    }
    lastError.clear();
}

void
PairingStore::Impl::notify()
{
    std::function<void()> callback;
    {
        const std::scoped_lock lock(mutex);
        callback = onChange;
    }
    if (callback)
    {
        callback();
    }
}

/* ==== Public Function Implementations ===================================== */

PairingStore::PairingStore
(
    std::filesystem::path file,
    Clock                 clock
)
: m_pImpl(std::make_unique<Impl>())
{
    m_pImpl->file  = std::move(file);
    m_pImpl->clock = std::move(clock);
    const std::scoped_lock lock(m_pImpl->mutex);
    m_pImpl->loadLocked();
}

PairingStore::~PairingStore() = default;

void
PairingStore::setFile
(
    std::filesystem::path file
)
{
    {
        const std::scoped_lock lock(m_pImpl->mutex);
        if (file == m_pImpl->file)
        {
            return;
        }
        m_pImpl->file = std::move(file);
        m_pImpl->loadLocked();
    }
    m_pImpl->notify();
}

std::optional<PairingCode>
PairingStore::beginPairing()
{
    std::array<uint8_t, 4U> random{};
    if (!SecureRandom::fill(random))
    {
        return std::nullopt;
    }
    const uint32_t value = (static_cast<uint32_t>(random[0]) << 24U) |
                           (static_cast<uint32_t>(random[1]) << 16U) |
                           (static_cast<uint32_t>(random[2]) << 8U) |
                           static_cast<uint32_t>(random[3]);
    PairingCode    code;
    code.code = value % kCodeRange; // bias of < 0.03%, harmless here
    {
        const std::scoped_lock lock(m_pImpl->mutex);
        code.expiresAt        = m_pImpl->now() + kCodeLifetime;
        m_pImpl->code         = code;
        m_pImpl->codeAttempts = 0U;
    }
    m_pImpl->notify();
    return code;
}

void
PairingStore::cancelPairing()
{
    {
        const std::scoped_lock lock(m_pImpl->mutex);
        if (!m_pImpl->code)
        {
            return;
        }
        m_pImpl->code.reset();
    }
    m_pImpl->notify();
}

std::optional<PairingCode>
PairingStore::activeCode() const
{
    const std::scoped_lock lock(m_pImpl->mutex);
    if (m_pImpl->code && (m_pImpl->now() < m_pImpl->code->expiresAt))
    {
        return m_pImpl->code;
    }
    return std::nullopt;
}

std::optional<Pairing>
PairingStore::pair
(
    uint32_t         code,
    std::string_view name
)
{
    Pairing pairing;
    if (!SecureRandom::fill(pairing.token))
    {
        return std::nullopt;
    }
    std::array<uint8_t, kDeviceIdBytes> idBytes{};
    if (!SecureRandom::fill(idBytes))
    {
        return std::nullopt;
    }

    bool bChanged = false;
    {
        const std::scoped_lock lock(m_pImpl->mutex);
        const auto             now = m_pImpl->now();
        if (!m_pImpl->code || (now >= m_pImpl->code->expiresAt))
        {
            return std::nullopt;
        }
        if (m_pImpl->code->code != code)
        {
            if (++m_pImpl->codeAttempts >= kMaxCodeAttempts)
            {
                m_pImpl->code.reset(); // too many guesses: start over
                bChanged = true;
            }
        }
        else
        {
            m_pImpl->code.reset();
            pairing.device.id       = toHex(idBytes);
            pairing.device.name     = cleanName(name);
            pairing.device.pairedAt = now;
            pairing.device.lastSeen = now;

            auto &devices = m_pImpl->devices;
            if (devices.size() >= kMaxDevices)
            {
                const auto oldest = std::ranges::min_element(
                    devices, {}, [](const StoredDevice &stored)
                    { return stored.device.lastSeen; }
                );
                devices.erase(oldest);
            }
            devices.push_back(
                {
                    .device    = pairing.device,
                    .tokenHash = Sha256::digest(pairing.token),
                }
            );
            m_pImpl->saveLocked();
            bChanged = true;
        }
    }
    if (bChanged)
    {
        m_pImpl->notify();
    }
    if (pairing.device.id.empty())
    {
        return std::nullopt;
    }
    return pairing;
}

std::optional<PairedDevice>
PairingStore::authenticate
(
    std::span<const uint8_t> token
)
{
    if (token.size() != VMXDECK_TOKEN_SIZE)
    {
        return std::nullopt;
    }
    const auto                  hash = Sha256::digest(token);
    std::optional<PairedDevice> found;
    {
        const std::scoped_lock lock(m_pImpl->mutex);
        for (auto &stored : m_pImpl->devices)
        {
            // Compare every entry, so timing doesn't reveal which matched.
            if (Sha256::equalConstantTime(stored.tokenHash, hash))
            {
                stored.device.lastSeen = m_pImpl->now();
                found                  = stored.device;
            }
        }
        if (found)
        {
            m_pImpl->saveLocked();
        }
    }
    if (found)
    {
        m_pImpl->notify();
    }
    return found;
}

std::vector<PairedDevice>
PairingStore::devices() const
{
    std::vector<PairedDevice> out;
    {
        const std::scoped_lock lock(m_pImpl->mutex);
        for (const auto &stored : m_pImpl->devices)
        {
            out.push_back(stored.device);
        }
    }
    std::ranges::stable_sort(
        out, std::ranges::greater{}, &PairedDevice::pairedAt
    );
    return out;
}

bool
PairingStore::revoke
(
    const std::string &id
)
{
    {
        const std::scoped_lock lock(m_pImpl->mutex);
        const auto             erased = std::erase_if(
            m_pImpl->devices,
            [&id](const StoredDevice &stored) { return stored.device.id == id; }
        );
        if (erased == 0U)
        {
            return false;
        }
        m_pImpl->saveLocked();
    }
    m_pImpl->notify();
    return true;
}

void
PairingStore::revokeAll()
{
    {
        const std::scoped_lock lock(m_pImpl->mutex);
        if (m_pImpl->devices.empty())
        {
            return;
        }
        m_pImpl->devices.clear();
        m_pImpl->saveLocked();
    }
    m_pImpl->notify();
}

void
PairingStore::setChangeCallback
(
    std::function<void()> callback
)
{
    const std::scoped_lock lock(m_pImpl->mutex);
    m_pImpl->onChange = std::move(callback);
}

std::string
PairingStore::lastError() const
{
    const std::scoped_lock lock(m_pImpl->mutex);
    return m_pImpl->lastError;
}

} // namespace vmxdeck::client_auth
