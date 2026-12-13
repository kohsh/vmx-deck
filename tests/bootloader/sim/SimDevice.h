/**
 * @file SimDevice.h
 * @brief A simulated Black Pill running the real bootloader core on FakeFlash,
 *        with model apps, simulated time, resets and power cuts.
 *
 * Model apps are chosen by a tag word at body offset 0x1C (a reserved vector
 * table entry), so the same packages drive the simulator and, later, the
 * firmware test apps:
 *
 * | Tag    | Behaviour                                                        |
 * |--------|------------------------------------------------------------------|
 * | `GOOD` | confirms, clears the crash count, honours "enter bootloader"     |
 * | `NUSB` | confirms, but no USB: only the button reaches the bootloader     |
 * | `HANG` | never confirms; the watchdog resets it after 1 s                 |
 * | `CRSH` | never confirms; faults after 100 ms (recorded in the mailbox)    |
 * | `LATE` | confirmed app that later crashes on every boot after 100 ms      |
 */
#pragma once

/* ==== Application Includes ================================================ */
#include "FakeFlash.h"

/* ==== Library Includes ==================================================== */
#include <vmxdeck/boot_contract/mailbox.h>
#include <vmxdeck/bootloader_core/bl_boot.h>
#include <vmxdeck/bootloader_core/bl_session.h>
#include <vmxdeck/firmware_update/ByteTransport.h>

/* ==== Standard Library Includes =========================================== */
#include <array>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>

namespace vmxdeck::bltest
{

/** @brief Model app behaviours (the body's tag word). */
enum class AppKind : uint32_t
{
    Good      = 0x444F4F47U, /**< "GOOD" */
    NoUsb     = 0x4253554EU, /**< "NUSB" */
    Hang      = 0x474E4148U, /**< "HANG" */
    Crash     = 0x48535243U, /**< "CRSH" */
    LateCrash = 0x4554414CU, /**< "LATE" */
};

/** @brief A body that boots (valid vectors) and behaves as @p kind. */
std::vector<uint8_t> makeAppBody(size_t size, AppKind kind, uint8_t salt = 0);

/** @brief The simulated device. */
class SimDevice
{
  public:
    enum class Mode : uint8_t
    {
        Off,
        Bootloader,
        App,
    };

    struct Options
    {
        uint32_t seed = 1;
        /** @brief Raw BOR_LEV bits (0 = level 3, what the install sets). */
        uint32_t borRaw      = 0;
        bool     bRequireBor = true;
        /** @brief Key slots: id and public key. */
        std::vector<std::pair<uint8_t, std::array<uint8_t, 32>>> keys;
        /** @brief Press the knob this long after consent is asked (none: never). */
        std::optional<uint32_t> consentPressAfterMs;
    };

    explicit SimDevice(Options options);
    ~SimDevice();

    SimDevice(const SimDevice &)            = delete;
    SimDevice &operator=(const SimDevice &) = delete;

    /** @brief Power on (first boot or after a cut): RAM is garbage. */
    void powerOn();

    /** @brief Resets with @p cause (a VMXDECK_RESET_* bit); runs the boot decision. */
    void reset(uint32_t cause);

    /** @brief Runs @p ms of simulated time. */
    void run(uint32_t ms);

    /** @brief The app's "enter bootloader" (the 1200-baud touch); false if it can't. */
    bool requestBootloader();

    /** @brief Holds the knob through a reset, entering update mode. */
    void resetWithButton();

    void setButton(
        bool bDown
    )
    {
        m_bButton = bDown;
    }

    /** @brief Host to device bytes (dropped unless in the bootloader). */
    void hostWrite(const uint8_t *pData, size_t len);

    /** @brief Device to host bytes waiting. */
    std::deque<uint8_t> &toHost()
    {
        return m_toHost;
    }

    [[nodiscard]] Mode mode() const
    {
        return m_mode;
    }
    [[nodiscard]] const vmxDeckBlBootResult_t &lastBoot() const
    {
        return m_lastBoot;
    }
    [[nodiscard]] AppKind runningApp() const
    {
        return m_app;
    }
    [[nodiscard]] uint32_t appVersion() const
    {
        return m_appVersion;
    }
    [[nodiscard]] uint32_t nowMs() const
    {
        return m_now;
    }
    [[nodiscard]] int boots() const
    {
        return m_boots;
    }
    [[nodiscard]] int appStarts() const
    {
        return m_appStarts;
    }
    [[nodiscard]] const vmxDeckBlView_t &view() const
    {
        return m_view;
    }
    [[nodiscard]] const vmxDeckBlSession_t &session() const
    {
        return m_session;
    }

    FakeFlash &flash()
    {
        return m_flash;
    }
    vmxDeckMailbox_t &mailbox()
    {
        return m_mailbox;
    }
    vmxDeckBlConfig_t &config()
    {
        return m_config;
    }
    Options &options()
    {
        return m_options;
    }

    /** @brief Writes a complete, confirmed image straight into flash (setup). */
    void install(const std::vector<uint8_t> &package, bool bConfirmed = true);

    /** @brief Device ticks the transport may run per ms (internal). */
    void tick();

  private:
    void startApp();
    void afterCore();

    static void
    halRead(void *pCtx, uint32_t address, uint8_t *pOut, size_t len);
    static bool halProgram(void *pCtx, uint32_t address, uint32_t value);
    static bool halEraseStart(void *pCtx, uint8_t sectorIndex);
    static vmxDeckBlEraseState_t halErasePoll(void *pCtx);
    static uint32_t halCrc(void *pCtx, uint32_t address, uint32_t len);
    static uint32_t halNow(void *pCtx);
    static void     halKick(void *pCtx);
    static bool     halButton(void *pCtx);
    static void     halWrite(void *pCtx, const uint8_t *pData, size_t len);
    static void     halDisplay(void *pCtx, const vmxDeckBlView_t *pView);
    static uint32_t halOptionBytes(void *pCtx);

    Options                 m_options;
    FakeFlash               m_flash;
    vmxDeckBlHal_t          m_hal{};
    vmxDeckBlConfig_t       m_config{};
    vmxDeckMailbox_t        m_mailbox{};
    vmxDeckBlSession_t      m_session{};
    vmxDeckBlBootResult_t   m_lastBoot{};
    vmxDeckBlView_t         m_view{};
    std::deque<uint8_t>     m_toHost;
    Mode                    m_mode       = Mode::Off;
    AppKind                 m_app        = AppKind::Good;
    uint32_t                m_appVersion = 0;
    uint32_t                m_now        = 0;
    uint32_t                m_appStartMs = 0;
    std::optional<uint32_t> m_consentSeenMs;
    bool                    m_bBooting  = false;
    bool                    m_bButton   = false;
    int                     m_boots     = 0;
    int                     m_appStarts = 0;
    std::mt19937            m_rng;
};

/** @brief A ByteTransport onto a SimDevice; time passes while it waits. */
class SimTransport : public vmxdeck::firmware_update::ByteTransport
{
  public:
    explicit SimTransport(
        SimDevice &device
    )
    : m_device(device)
    {
    }

    void write(std::span<const uint8_t> data) override;
    size_t
    read(std::span<uint8_t> buffer, std::chrono::milliseconds timeout) override;
    void sleep(std::chrono::milliseconds duration) override;

    /** @brief Drops every byte this transport sends while @p n is above 0 (counts down per write). */
    void dropWrites(
        int n
    )
    {
        m_dropWrites = n;
    }

  private:
    void checkAlive() const;

    SimDevice &m_device;
    int        m_dropWrites = 0;
};

} // namespace vmxdeck::bltest
