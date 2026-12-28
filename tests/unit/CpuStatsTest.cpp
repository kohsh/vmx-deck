/**
 * @file CpuStatsTest.cpp
 * @brief The moving averages behind the Diagnostics page's CPU shares.
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_core/cpu_stats.h>

#include <gtest/gtest.h>

/* ==== Standard Library Includes =========================================== */
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace
{

constexpr std::uint32_t kMinute =
    VMXDECK_CPU_SHORT_SAMPLES * VMXDECK_CPU_LONG_WINDOWS;

/** @brief Task @p number, which has had @p permille of a core. */
vmxDeckCpuSample_t
sample
(
    std::size_t   number,
    const char   *pName,
    std::uint16_t permille
)
{
    static const std::array<char, 64U> kTasks{};
    return {
        .pTask          = &kTasks.at(number),
        .pName          = pName,
        .corePermille   = permille,
        .stackLeftBytes = 1000U + static_cast<std::uint32_t>(number),
    };
}

void
add
(
    vmxDeckCpuStats_t                     &stats,
    const std::vector<vmxDeckCpuSample_t> &samples,
    std::uint32_t                          times = 1U
)
{
    for (std::uint32_t i = 0U; i < times; ++i)
    {
        vmxDeckCpuStatsAdd(&stats, samples.data(), samples.size());
    }
}

struct Page
{
    std::array<vmxDeckCpuRow_t, 6U> rows{};
    std::size_t                     count = 0U;
    vmxDeckCpuRow_t                 load{};
};

Page
page
(
    const vmxDeckCpuStats_t &stats
)
{
    Page shown;
    shown.count = vmxDeckCpuStatsRows(
        &stats, shown.rows.data(), shown.rows.size(), &shown.load
    );
    return shown;
}

} // namespace

/* ==== Tests =============================================================== */

TEST(
    CpuStats,
    NothingIsKnownBeforeTheFirstSample
)
{
    const vmxDeckCpuStats_t stats{};
    EXPECT_EQ(page(stats).count, 0U);
    EXPECT_EQ(vmxDeckCpuStatsRows(nullptr, nullptr, 0U, nullptr), 0U);
}

TEST(
    CpuStats,
    TheFirstSampleCountsInFullRatherThanBeingDilutedByZeros
)
{
    vmxDeckCpuStats_t stats{};
    add(stats, {sample(0U, "display", 400U), sample(1U, "IDLE", 600U)});
    const Page shown = page(stats);
    ASSERT_EQ(shown.count, 1U);
    EXPECT_EQ(std::string(shown.rows[0].pName), "display");
    EXPECT_EQ(shown.rows[0].shortPermille, 400U);
    EXPECT_EQ(shown.rows[0].longPermille, 400U);
    EXPECT_EQ(shown.rows[0].stackLeftBytes, 1000U);
    EXPECT_EQ(shown.load.shortPermille, 400U) << "all but the idle task";
}

TEST(
    CpuStats,
    TheShortWindowForgetsAfterFourSecondsAndTheLongOneAfterAMinute
)
{
    vmxDeckCpuStats_t stats{};
    add(stats, {sample(0U, "proto", 100U)}, kMinute);
    EXPECT_EQ(page(stats).rows[0].longPermille, 100U);

    add(stats, {sample(0U, "proto", 500U)}, VMXDECK_CPU_SHORT_SAMPLES / 2U);
    EXPECT_EQ(page(stats).rows[0].shortPermille, 300U) << "half of the window";
    EXPECT_EQ(page(stats).rows[0].longPermille, 100U);

    add(stats, {sample(0U, "proto", 500U)}, VMXDECK_CPU_SHORT_SAMPLES / 2U);
    EXPECT_EQ(page(stats).rows[0].shortPermille, 500U);
    EXPECT_EQ(
        page(stats).rows[0].longPermille,
        ((100U * (VMXDECK_CPU_LONG_WINDOWS - 1U)) + 500U) /
            VMXDECK_CPU_LONG_WINDOWS
    );

    add(stats, {sample(0U, "proto", 500U)}, kMinute);
    EXPECT_EQ(page(stats).rows[0].longPermille, 500U);
}

TEST(
    CpuStats,
    AHistoryStaysWithItsTaskWhenTheKernelListsThemInAnotherOrder
)
{
    vmxDeckCpuStats_t stats{};
    for (std::uint32_t i = 0U; i < kMinute; ++i)
    {
        const auto proto   = sample(0U, "proto", 100U);
        const auto input   = sample(1U, "input", 20U);
        const auto display = sample(2U, "display", 300U);
        switch (i % 3U)
        {
            case 0U: add(stats, {proto, input, display}); break;
            case 1U: add(stats, {display, proto, input}); break;
            default: add(stats, {input, display, proto}); break;
        }
    }
    const Page shown = page(stats);
    ASSERT_EQ(shown.count, 3U);
    EXPECT_EQ(std::string(shown.rows[0].pName), "display");
    EXPECT_EQ(shown.rows[0].longPermille, 300U);
    EXPECT_EQ(shown.rows[1].longPermille, 100U);
    EXPECT_EQ(shown.rows[2].longPermille, 20U);
    EXPECT_EQ(shown.load.longPermille, 420U);
}

TEST(
    CpuStats,
    ATaskThatEndsIsForgottenAndANewOneStartsAtNothing
)
{
    vmxDeckCpuStats_t stats{};
    add(stats, {sample(0U, "old", 800U), sample(1U, "input", 100U)}, kMinute);
    add(stats, {sample(1U, "input", 100U), sample(2U, "new", 400U)});
    const Page shown = page(stats);
    ASSERT_EQ(shown.count, 2U);
    EXPECT_EQ(std::string(shown.rows[0].pName), "input");
    EXPECT_EQ(shown.rows[0].longPermille, 100U);
    EXPECT_EQ(std::string(shown.rows[1].pName), "new");
    EXPECT_EQ(shown.rows[1].shortPermille, 400U / VMXDECK_CPU_SHORT_SAMPLES);
    EXPECT_EQ(shown.rows[1].longPermille, 0U);
}

TEST(
    CpuStats,
    OnTwoCoresTheSharesAreOfTheWholeChip
)
{
    vmxDeckCpuStats_t stats{};
    stats.cores = 2U;
    add(stats, {
                   sample(0U, "display", 1000U),
                   sample(1U, "IDLE0", 0U),
                   sample(2U, "IDLE1", 1000U),
               });
    const Page shown = page(stats);
    ASSERT_EQ(shown.count, 1U);
    EXPECT_EQ(shown.rows[0].shortPermille, 500U);
    EXPECT_EQ(shown.load.shortPermille, 500U);
}

TEST(
    CpuStats,
    TasksThatDontFitAreAddedUpAsOther
)
{
    vmxDeckCpuStats_t               stats{};
    std::vector<vmxDeckCpuSample_t> samples;
    samples.reserve(9U);
    for (std::size_t i = 0U; i < 9U; ++i)
    {
        samples.push_back(
            sample(i, "task", static_cast<std::uint16_t>((i + 1U) * 10U))
        );
    }
    add(stats, samples);
    const Page shown = page(stats);
    ASSERT_EQ(shown.count, 6U);
    EXPECT_EQ(shown.rows[0].longPermille, 90U);
    EXPECT_EQ(shown.rows[4].longPermille, 50U);
    EXPECT_EQ(std::string(shown.rows[5].pName), "other");
    EXPECT_EQ(shown.rows[5].longPermille, 10U + 20U + 30U + 40U);
    EXPECT_EQ(shown.load.longPermille, 450U);
}

TEST(
    CpuStats,
    MoreTasksThanItFollowsAndALongNameDoNoHarm
)
{
    vmxDeckCpuStats_t               stats{};
    std::vector<vmxDeckCpuSample_t> samples;
    samples.reserve(VMXDECK_CPU_TASKS_MAX + 4U);
    for (std::size_t i = 0U; i < VMXDECK_CPU_TASKS_MAX + 4U; ++i)
    {
        samples.push_back(sample(i, "a name that is too long", 10U));
    }
    add(stats, samples, kMinute);
    EXPECT_EQ(stats.taskCount, VMXDECK_CPU_TASKS_MAX);
    EXPECT_EQ(page(stats).load.longPermille, VMXDECK_CPU_TASKS_MAX * 10U);
    EXPECT_EQ(
        std::string(page(stats).rows[0].pName).size(),
        VMXDECK_CPU_NAME_SIZE - 1U
    );
}
