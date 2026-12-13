/**
 * @file PowerCutTest.cpp
 * @brief X-*: a power cut at every flash operation of an update (and of the
 *        first boot after it) never runs a broken image, and running the
 *        update again always converges (plan invariants I-1 to I-6).
 */

/* ==== Application Includes ================================================ */
#include "sim/SimHelpers.h"

/* ==== Library Includes ==================================================== */
#include <vmxdeck/boot_contract/slot_layout.h>
#include <vmxdeck/firmware_image/crc32.h>

/* ==== Standard Library Includes =========================================== */
#include <gtest/gtest.h>

using namespace vmxdeck::bltest;

namespace
{

constexpr uint32_t kV1 = 0x01000000;
constexpr uint32_t kV2 = 0x02000000;

struct Scenario
{
    fu::Package        v1;
    fu::Package        v2;
    SimDevice::Options options;
};

/** @brief Old app installed and confirmed, now running; the update starts. */
void
begin
(
    SimDevice      &device,
    const Scenario &scenario
)
{
    device.install(scenario.v1.bytes());
    device.powerOn();
    device.run(1000);
    enterBootloader(device);
}

/** @brief Ops in a clean update plus the first boot and confirm. */
uint64_t
cleanRunOps
(
    const Scenario &scenario
)
{
    SimDevice device(scenario.options);
    begin(device, scenario);
    const uint64_t start = device.flash().ops();
    EXPECT_TRUE(runUpdate(device, scenario.v2).ok());
    device.run(1000);
    EXPECT_EQ(device.appVersion(), kV2);
    return device.flash().ops() - start;
}

/** @brief Whatever runs after power returns is a complete, checked image. */
void
expectSafe
(
    SimDevice      &device,
    const Scenario &scenario,
    uint64_t        cut
)
{
    if (device.mode() != SimDevice::Mode::App)
    {
        return;
    }
    const auto &expected =
        device.appVersion() == kV1 ? scenario.v1 : scenario.v2;
    ASSERT_TRUE(device.appVersion() == kV1 || device.appVersion() == kV2)
        << "cut " << cut;
    std::vector<uint8_t> body(expected.body().size());
    device.flash().read(VMXDECK_BL_APP_LOAD_ADDRESS, body.data(), body.size());
    ASSERT_TRUE(std::equal(body.begin(), body.end(), expected.body().begin()))
        << "cut " << cut << ": the app started from a body that isn't whole";
}

/**
 * @brief Cut at op @p cut, power on, check, then update again until v2 runs.
 * @return True if the cut happened (the run reached op @p cut).
 */
bool
cutAndRecover
(
    const Scenario &scenario,
    uint64_t        cut,
    uint32_t        seed
)
{
    auto options = scenario.options;
    options.seed = seed;
    SimDevice device(options);
    begin(device, scenario);
    device.flash().armCut(device.flash().ops() + cut);

    (void)runUpdate(device, scenario.v2);
    device.run(1000);
    const bool bCut = device.flash().dead();

    device.powerOn();
    device.run(200);
    expectSafe(device, scenario, cut);
    if (::testing::Test::HasFatalFailure())
    {
        return bCut;
    }

    // The update converges: run it again (it may resume) unless v2 already runs.
    for (int attempt = 0;
         attempt < 2 &&
         (device.mode() != SimDevice::Mode::App || device.appVersion() != kV2);
         ++attempt)
    {
        device.run(1000);
        if (device.mode() == SimDevice::Mode::App && device.appVersion() == kV2)
        {
            break;
        }
        enterBootloader(device);
        const auto result = runUpdate(device, scenario.v2);
        EXPECT_TRUE(result.ok())
            << "cut " << cut << " (" << (bCut ? "cut" : "no cut")
            << "): " << result.message;
        if (!result.ok())
        {
            return bCut;
        }
    }
    device.run(1000);
    EXPECT_EQ(device.mode(), SimDevice::Mode::App) << "cut " << cut;
    EXPECT_EQ(device.appVersion(), kV2) << "cut " << cut;
    EXPECT_EQ(device.flash().violations(), 0) << "cut " << cut;
    return bCut;
}

void
sweep
(
    const Scenario &scenario,
    uint32_t        seed,
    uint64_t        stride = 1
)
{
    const uint64_t ops = cleanRunOps(scenario);
    ASSERT_GT(ops, 100U);
    uint64_t runs = 0;
    uint64_t cuts = 0;
    for (uint64_t cut = 0; cut <= ops; cut += stride)
    {
        ++runs;
        cuts += cutAndRecover(scenario, cut, seed + static_cast<uint32_t>(cut))
                    ? 1U
                    : 0U;
        if (::testing::Test::HasFailure())
        {
            return;
        }
    }
    // Every op of the clean run was cut at; only the one past the end isn't.
    EXPECT_GE(cuts + 1, runs) << ops << " ops";
}

} // namespace

TEST(
    PowerCut,
    X01_SignedUpdateEveryOperation
)
{
    sweep(
        {
            .v1      = makePackage(AppKind::Good, kV1),
            .v2      = makePackage(AppKind::Good, kV2, testKey(), 2048, 5),
            .options = deviceOptions(),
        },
        100
    );
}

TEST(
    PowerCut,
    X02_SignedUpdateEveryOperationOtherNoise
)
{
    sweep(
        {
            .v1      = makePackage(AppKind::Good, kV1),
            .v2      = makePackage(AppKind::Good, kV2, testKey(), 2048, 5),
            .options = deviceOptions(),
        },
        9000
    );
}

TEST(
    PowerCut,
    X03_UnsignedUpdateWithConsentEveryOperation
)
{
    auto options                = deviceOptions();
    options.consentPressAfterMs = 50;
    sweep(
        {
            .v1      = makePackage(AppKind::Good, kV1),
            .v2      = makePackage(AppKind::Good, kV2, std::nullopt, 2048, 5),
            .options = options,
        },
        300
    );
}

TEST(
    PowerCut,
    X04_MultiSectorUpdateSampled
)
{
    // 70 KB: sectors 4 and 5. Every op near the erases, then a stride.
    const Scenario scenario{
        .v1 = makePackage(AppKind::Good, kV1, testKey(), size_t{200} * 1024),
        .v2 = makePackage(AppKind::Good, kV2, testKey(), size_t{70} * 1024, 5),
        .options = deviceOptions(),
    };
    for (uint64_t cut = 0; cut < 12; ++cut)
    {
        cutAndRecover(scenario, cut, 500 + static_cast<uint32_t>(cut));
    }
    sweep(scenario, 700, 97);
}
