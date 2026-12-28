/**
 * @file PerfStatsTest.cpp
 * @brief The windows behind the Diagnostics page's performance figures.
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_core/perf_stats.h>

#include <gtest/gtest.h>

/* ==== Standard Library Includes =========================================== */
#include <cstdint>

/* ==== Tests =============================================================== */

TEST(
    PerfStats,
    NothingIsKnownAtFirst
)
{
    const vmxDeckPerfStats_t   stats{};
    const vmxDeckPerfSummary_t none = vmxDeckPerfGet(&stats);
    EXPECT_FALSE(none.bKnob || none.bFrames || none.bIdle || none.bAsleep);
    EXPECT_FALSE(vmxDeckPerfGet(nullptr).bKnob);
}

TEST(
    PerfStats,
    TheKnobsAverageForgetsButTheWorstStays
)
{
    vmxDeckPerfStats_t stats{};
    vmxDeckPerfAddKnob(&stats, 90U);
    vmxDeckPerfAddKnob(&stats, 30U);
    EXPECT_EQ(vmxDeckPerfGet(&stats).knobMs, 60U);
    EXPECT_EQ(vmxDeckPerfGet(&stats).slowestKnobMs, 90U);
    for (std::uint32_t i = 0U; i < VMXDECK_PERF_KNOBS; ++i)
    {
        vmxDeckPerfAddKnob(&stats, 20U + (i % 2U));
    }
    EXPECT_EQ(vmxDeckPerfGet(&stats).knobMs, 20U);
    EXPECT_EQ(vmxDeckPerfGet(&stats).slowestKnobMs, 21U);
    EXPECT_EQ(vmxDeckPerfGet(&stats).worstKnobMs, 90U);
    vmxDeckPerfAddKnob(&stats, 1000000U);
    EXPECT_EQ(vmxDeckPerfGet(&stats).worstKnobMs, UINT16_MAX);
}

TEST(
    PerfStats,
    FramesAreCountedOverTheLastTenSeconds
)
{
    vmxDeckPerfStats_t stats{};
    vmxDeckPerfAddFrame(&stats, 80U); // Once, at the start
    for (std::uint32_t i = 0U; i < 200U; ++i)
    {
        vmxDeckPerfAddTime(&stats, 25U);
        if (i % 2U == 0U)
        {
            vmxDeckPerfAddFrame(&stats, 12U);
        }
    }
    vmxDeckPerfSummary_t shown = vmxDeckPerfGet(&stats);
    EXPECT_TRUE(shown.bFrames);
    EXPECT_EQ(shown.framesPer10s, 202U) << "101 frames in 5 seconds";
    EXPECT_EQ(shown.slowestFrameMs, 80U);

    for (std::uint32_t i = 0U; i < 1000U; ++i)
    {
        vmxDeckPerfAddTime(&stats, 25U);
        vmxDeckPerfAddFrame(&stats, 10U);
    }
    shown = vmxDeckPerfGet(&stats);
    EXPECT_EQ(shown.framesPer10s, 400U);
    EXPECT_EQ(shown.frameMs, 10U);
    EXPECT_EQ(shown.slowestFrameMs, 10U) << "the slow one is long ago";

    for (std::uint32_t i = 0U; i < 1000U; ++i)
    {
        vmxDeckPerfAddTime(&stats, 25U);
    }
    EXPECT_FALSE(vmxDeckPerfGet(&stats).bFrames) << "nothing moved";
}

TEST(
    PerfStats,
    IdleFiguresAreDifferencesAlsoWhenACounterStartsOver
)
{
    vmxDeckPerfStats_t stats{};
    vmxDeckPerfIdle_t  now{.atMs     = UINT32_MAX - 1000U,
                           .wakeUps  = UINT32_MAX - 100U,
                           .asleepUs = 5U};
    vmxDeckPerfAddIdle(&stats, &now, true);
    EXPECT_FALSE(vmxDeckPerfGet(&stats).bIdle) << "one look says nothing";
    for (std::uint32_t i = 0U; i < 20U; ++i)
    {
        now.atMs     += 500U;
        now.wakeUps  += 400U;
        now.asleepUs += 300000U;
        vmxDeckPerfAddIdle(&stats, &now, true);
        const vmxDeckPerfSummary_t shown = vmxDeckPerfGet(&stats);
        ASSERT_TRUE(shown.bIdle && shown.bAsleep);
        EXPECT_EQ(shown.wakeUpsPerSecond, 800U);
        EXPECT_EQ(shown.asleepPermille, 600U);
        EXPECT_EQ(shown.sleepUs, 750U);
    }
}

TEST(
    PerfStats,
    AKernelThatCantTellHowLongItSleptStillCounts
)
{
    vmxDeckPerfStats_t      stats{};
    const vmxDeckPerfIdle_t first{.atMs = 0U, .wakeUps = 0U, .asleepUs = 0U};
    const vmxDeckPerfIdle_t then{.atMs = 500U, .wakeUps = 50U, .asleepUs = 0U};
    vmxDeckPerfAddIdle(&stats, &first, false);
    vmxDeckPerfAddIdle(&stats, &then, false);
    EXPECT_EQ(vmxDeckPerfGet(&stats).wakeUpsPerSecond, 100U);
    EXPECT_FALSE(vmxDeckPerfGet(&stats).bAsleep);
}
