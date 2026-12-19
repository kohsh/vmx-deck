/**
 * @file SimDevice.cpp
 * @brief The simulated device: HAL glue, model apps, time and resets.
 */

/* ==== Application Includes ================================================ */
#include "SimDevice.h"

/* ==== Library Includes ==================================================== */
#include <embr/boot/contract/slot_layout.h>
#include <embr/boot/image/crc32.h>
#include <embr/boot/image/image_header.h>
#include <vmxdeck/bootloader_board/bl_board.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <cstring>

namespace vmxdeck::bltest
{

namespace
{
constexpr uint32_t kTagOffset      = 0x1C;
constexpr uint32_t kConfirmAfterMs = 500;
constexpr uint32_t kHangWatchdogMs = 1000;
constexpr uint32_t kCrashAfterMs   = 100;
constexpr uint32_t kConsentPressMs = 20;

SimDevice &
self
(
    void *pCtx
)
{
    return *static_cast<SimDevice *>(pCtx);
}

void
putU32
(
    std::vector<uint8_t> &bytes,
    size_t                offset,
    uint32_t              value
)
{
    for (size_t i = 0; i < 4; ++i)
    {
        bytes[offset + i] = static_cast<uint8_t>(value >> (8U * i));
    }
}
} // namespace

std::vector<uint8_t>
makeAppBody
(
    size_t  size,
    AppKind kind,
    uint8_t salt
)
{
    std::vector<uint8_t> body(std::max<size_t>(size, 0x200) & ~size_t{3});
    for (size_t i = 0; i < body.size(); ++i)
    {
        body[i] = static_cast<uint8_t>(((i * 29U) + salt) ^ (i >> 9U));
    }
    putU32(body, 0x00, VMXDECK_BL_RAM_START + 0x18000U); // initial SP
    putU32(
        body, 0x04, VMXDECK_BL_APP_LOAD_ADDRESS + 0x101U
    ); // reset handler (Thumb)
    putU32(body, kTagOffset, static_cast<uint32_t>(kind));
    return body;
}

/* ==== SimDevice =========================================================== */

SimDevice::SimDevice
(
    Options options
)
: m_options(std::move(options)),
  m_flash(*vmxDeckBlBoardLayout(), m_options.seed), m_rng(m_options.seed + 7U)
{
    m_hal.pCtx            = this;
    m_hal.flashRead       = &SimDevice::halRead;
    m_hal.flashProgram    = &SimDevice::halProgram;
    m_hal.flashEraseStart = &SimDevice::halEraseStart;
    m_hal.flashErasePoll  = &SimDevice::halErasePoll;
    m_hal.flashCrc        = &SimDevice::halCrc;
    m_hal.nowMs           = &SimDevice::halNow;
    m_hal.watchdogKick    = &SimDevice::halKick;
    m_hal.buttonDown      = &SimDevice::halButton;
    m_hal.transportWrite  = &SimDevice::halWrite;
    m_hal.display         = &SimDevice::halDisplay;
    m_hal.optionBytes     = &SimDevice::halOptionBytes;

    embrBootConfigDefaults(&m_config, vmxDeckBlBoardLayout());
    m_config.boardId           = VMXDECK_BL_BOARD_ID;
    m_config.bootloaderVersion = 0x01000000U;
    m_config.bRequireBor       = m_options.bRequireBor;
    for (size_t i = 0; i < sizeof m_config.uid; ++i)
    {
        m_config.uid[i] = static_cast<uint8_t>(0xA0U + i);
    }
    m_config.keyCount = static_cast<uint8_t>(
        std::min<size_t>(m_options.keys.size(), EMBR_BOOT_MAX_KEYS)
    );
    for (size_t i = 0; i < m_config.keyCount; ++i)
    {
        m_config.keyIds[i] = m_options.keys[i].first;
        std::memcpy(
            m_config.publicKeys[i], m_options.keys[i].second.data(), 32
        );
    }
}

SimDevice::~SimDevice() = default;

void
SimDevice::install
(
    const std::vector<uint8_t> &package,
    bool                        bConfirmed
)
{
    m_flash.poke(
        VMXDECK_BL_SLOT_ADDRESS,
        std::vector<uint8_t>(
            package.begin(), package.begin() + EMBR_BOOT_IMAGE_HEADER_SIZE
        )
    );
    m_flash.poke(
        VMXDECK_BL_SLOT_ADDRESS + EMBR_BOOT_SLOT_OFF_BODY,
        std::vector<uint8_t>(
            package.begin() + EMBR_BOOT_IMAGE_HEADER_SIZE, package.end()
        )
    );
    if (bConfirmed)
    {
        std::vector<uint8_t> word(4);
        putU32(word, 0, EMBR_BOOT_SLOT_SET_CONFIRMED);
        m_flash.poke(
            VMXDECK_BL_SLOT_ADDRESS + EMBR_BOOT_SLOT_OFF_CONFIRMED, word
        );
    }
}

void
SimDevice::powerOn()
{
    m_flash.powerOn();
    m_toHost.clear();
    auto *pWords = reinterpret_cast<uint32_t *>(&m_mailbox);
    for (size_t i = 0; i < sizeof m_mailbox / 4U; ++i)
    {
        pWords[i] = static_cast<uint32_t>(m_rng());
    }
    reset(EMBR_BOOT_RESET_POWER);
}

void
SimDevice::reset
(
    uint32_t cause
)
{
    if (m_flash.dead())
    {
        m_mode = Mode::Off;
        return;
    }
    ++m_boots;
    m_consentSeenMs.reset();
    embrBootMailboxOnReset(&m_mailbox, cause);
    m_bBooting       = true;
    const bool bHeld = embrBootButtonHeld(&m_hal, &m_config);
    embrBootBoot(&m_hal, &m_config, &m_mailbox, bHeld, &m_lastBoot);
    m_bBooting = false;
    if (m_flash.dead())
    {
        m_mode = Mode::Off;
        return;
    }
    if (m_lastBoot.action == EMBR_BOOT_BOOT_JUMP)
    {
        startApp();
    }
    else
    {
        embrBootSessionInit(
            &m_session, &m_hal, &m_config, &m_mailbox, &m_lastBoot
        );
        m_mode = Mode::Bootloader;
    }
}

void
SimDevice::startApp()
{
    uint8_t header[EMBR_BOOT_IMAGE_HEADER_SIZE];
    m_flash.read(VMXDECK_BL_SLOT_ADDRESS, header, sizeof header);
    m_appVersion = embrBootImageReadU32(&header[EMBR_BOOT_IMAGE_OFF_VERSION]);
    uint8_t tag[4];
    m_flash.read(VMXDECK_BL_APP_LOAD_ADDRESS + kTagOffset, tag, sizeof tag);
    m_app        = static_cast<AppKind>(embrBootImageReadU32(tag));
    m_appStartMs = m_now;
    ++m_appStarts;
    m_mode = Mode::App;
}

void
SimDevice::afterCore()
{
    if (m_flash.dead())
    {
        m_mode = Mode::Off;
    }
}

void
SimDevice::resetWithButton()
{
    m_bButton = true;
    reset(EMBR_BOOT_RESET_PIN);
    m_bButton = false;
}

bool
SimDevice::requestBootloader()
{
    if (m_mode != Mode::App || m_app == AppKind::NoUsb)
    {
        return false;
    }
    m_mailbox.requests |= EMBR_BOOT_MAILBOX_REQ_ENTER_BOOTLOADER;
    embrBootMailboxSeal(&m_mailbox);
    reset(EMBR_BOOT_RESET_SOFTWARE);
    return true;
}

void
SimDevice::hostWrite
(
    const uint8_t *pData,
    size_t         len
)
{
    if (m_mode != Mode::Bootloader)
    {
        return;
    }
    embrBootSessionFeed(&m_session, pData, len);
    afterCore();
}

void
SimDevice::tick()
{
    ++m_now;
    switch (m_mode)
    {
        case Mode::Off: return;

        case Mode::Bootloader:
        {
            if (m_session.state == EMBR_BOOT_STATE_CONSENT &&
                m_options.consentPressAfterMs)
            {
                if (!m_consentSeenMs)
                {
                    m_consentSeenMs = m_now;
                }
                const uint32_t waited = m_now - *m_consentSeenMs;
                m_bButton =
                    waited >= *m_options.consentPressAfterMs &&
                    waited < *m_options.consentPressAfterMs + kConsentPressMs;
            }
            else if (m_consentSeenMs)
            {
                m_consentSeenMs.reset();
                m_bButton = false;
            }
            const auto action = embrBootSessionPoll(&m_session);
            afterCore();
            if (m_mode == Mode::Bootloader && action == EMBR_BOOT_SESSION_RESET)
            {
                reset(EMBR_BOOT_RESET_SOFTWARE);
            }
            return;
        }

        case Mode::App:
        {
            const uint32_t ran       = m_now - m_appStartMs;
            const bool     bConfirms = m_app == AppKind::Good ||
                                       m_app == AppKind::NoUsb ||
                                       m_app == AppKind::LateCrash;
            const uint32_t confirmAt = m_app == AppKind::LateCrash
                                           ? kCrashAfterMs / 2U
                                           : kConfirmAfterMs;
            if (bConfirms && ran == confirmAt)
            {
                uint8_t word[4];
                m_flash.read(
                    VMXDECK_BL_SLOT_ADDRESS + EMBR_BOOT_SLOT_OFF_CONFIRMED,
                    word, 4
                );
                if (embrBootImageReadU32(word) != EMBR_BOOT_SLOT_SET_CONFIRMED)
                {
                    (void)m_flash.programWord(
                        VMXDECK_BL_SLOT_ADDRESS + EMBR_BOOT_SLOT_OFF_CONFIRMED,
                        EMBR_BOOT_SLOT_SET_CONFIRMED
                    );
                }
                if (m_app != AppKind::LateCrash)
                {
                    m_mailbox.crashCount = 0;
                }
                m_mailbox.requests &=
                    ~EMBR_BOOT_MAILBOX_REQ_FIRST_BOOT_AFTER_UPDATE;
                embrBootMailboxSeal(&m_mailbox);
                afterCore();
            }
            if ((m_app == AppKind::Crash || m_app == AppKind::LateCrash) &&
                ran >= kCrashAfterMs)
            {
                m_mailbox.faultRecorded = 1;
                m_mailbox.lastFault     = 0x0BADC0DEU;
                embrBootMailboxSeal(&m_mailbox);
                reset(EMBR_BOOT_RESET_SOFTWARE);
            }
            else if (!bConfirms && m_app != AppKind::Crash &&
                     ran >= kHangWatchdogMs)
            {
                // HANG, or an unknown tag: it doesn't feed the watchdog.
                reset(EMBR_BOOT_RESET_WATCHDOG);
            }
            return;
        }
    }
}

void
SimDevice::run
(
    uint32_t ms
)
{
    for (uint32_t i = 0; i < ms; ++i)
    {
        tick();
    }
}

/* ==== HAL ================================================================= */

void
SimDevice::halRead
(
    void    *pCtx,
    uint32_t address,
    uint8_t *pOut,
    size_t   len
)
{
    self(pCtx).m_flash.read(address, pOut, len);
}

bool
SimDevice::halProgram
(
    void          *pCtx,
    uint32_t       address,
    const uint8_t *pData,
    size_t         len
)
{
    return self(pCtx).m_flash.program(address, pData, len);
}

bool
SimDevice::halEraseStart
(
    void    *pCtx,
    uint32_t eraseUnitIndex
)
{
    return self(pCtx).m_flash.eraseStart(eraseUnitIndex);
}

embrBootEraseState_t
SimDevice::halErasePoll
(
    void *pCtx
)
{
    return self(pCtx).m_flash.erasePoll();
}

uint32_t
SimDevice::halCrc
(
    void    *pCtx,
    uint32_t address,
    uint32_t len
)
{
    std::vector<uint8_t> bytes(len);
    self(pCtx).m_flash.read(address, bytes.data(), len);
    return embrBootImageCrc32Update(
        EMBR_BOOT_IMAGE_CRC32_INIT, bytes.data(), bytes.size()
    );
}

uint32_t
SimDevice::halNow
(
    void *pCtx
)
{
    SimDevice &device = self(pCtx);
    // While booting, time passes with each look at the clock (the hold loop).
    return device.m_bBooting ? device.m_now++ : device.m_now;
}

void
SimDevice::halKick
(
    void * /*pCtx*/
)
{
}

bool
SimDevice::halButton
(
    void *pCtx
)
{
    return self(pCtx).m_bButton;
}

void
SimDevice::halWrite
(
    void          *pCtx,
    const uint8_t *pData,
    size_t         len
)
{
    SimDevice &device = self(pCtx);
    if (!device.m_flash.dead())
    {
        device.m_toHost.insert(device.m_toHost.end(), pData, pData + len);
    }
}

void
SimDevice::halDisplay
(
    void                 *pCtx,
    const embrBootView_t *pView
)
{
    self(pCtx).m_view = *pView;
}

uint32_t
SimDevice::halOptionBytes
(
    void *pCtx
)
{
    return static_cast<uint32_t>(
        (self(pCtx).m_options.borRaw & EMBR_BOOT_OPT_BOR_MASK)
        << EMBR_BOOT_OPT_BOR_SHIFT
    );
}

/* ==== SimTransport ======================================================== */

void
SimTransport::checkAlive() const
{
    if (m_device.mode() == SimDevice::Mode::Off)
    {
        throw embr::boot::TransportClosed("the device lost power");
    }
}

void
SimTransport::write
(
    std::span<const uint8_t> data
)
{
    checkAlive();
    if (m_dropWrites > 0)
    {
        --m_dropWrites;
        return;
    }
    m_device.hostWrite(data.data(), data.size());
}

size_t
SimTransport::read
(
    std::span<uint8_t>        buffer,
    std::chrono::milliseconds timeout
)
{
    auto &queue = m_device.toHost();
    for (int64_t waited = 0;; ++waited)
    {
        if (!queue.empty())
        {
            const size_t n = std::min(buffer.size(), queue.size());
            std::copy_n(queue.begin(), n, buffer.begin());
            queue.erase(
                queue.begin(), queue.begin() + static_cast<std::ptrdiff_t>(n)
            );
            return n;
        }
        checkAlive();
        if (waited >= timeout.count())
        {
            return 0;
        }
        m_device.tick();
    }
}

void
SimTransport::sleep
(
    std::chrono::milliseconds duration
)
{
    checkAlive();
    m_device.run(static_cast<uint32_t>(duration.count()));
}

} // namespace vmxdeck::bltest
