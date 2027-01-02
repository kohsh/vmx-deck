/**
 * @file ShutdownSignalTest_windows.cpp
 * @brief Unit tests for Windows shutdown signal and console control handling
 *        (`ShutdownSignal_windows.cpp`).
 */

/* ==== Application Includes ================================================ */
#include "ShutdownSignal.h"
#include "ShutdownSignal_windows.h"

/* ==== Library Includes ==================================================== */
#include <gtest/gtest.h>

/* ==== Standard Library Includes =========================================== */
#include <array>
#include <csignal>

/* ==== Types =============================================================== */

namespace
{

class ShutdownSignalTest : public ::testing::Test
{
  protected:
    using SignalHandler = void (*)(int);

    void SetUp() override
    {
        m_pPrevSigInt  = std::signal(SIGINT, SIG_DFL);
        m_pPrevSigTerm = std::signal(SIGTERM, SIG_DFL);
    }

    void TearDown() override
    {
        vmxdeck::server::installShutdownHandlers();
        vmxdeck::server::removeShutdownHandlers();
        if (m_pPrevSigInt != SIG_ERR)
        {
            (void)std::signal(SIGINT, m_pPrevSigInt);
        }
        if (m_pPrevSigTerm != SIG_ERR)
        {
            (void)std::signal(SIGTERM, m_pPrevSigTerm);
        }
    }

    SignalHandler m_pPrevSigInt  = SIG_DFL;
    SignalHandler m_pPrevSigTerm = SIG_DFL;
};

} // namespace

/* ==== Tests =============================================================== */

TEST_F(
    ShutdownSignalTest,
    ConsoleCtrlEventsRequestShutdown
)
{
    constexpr std::array<DWORD, 5U> kHandledEvents = {
        CTRL_C_EVENT,      CTRL_BREAK_EVENT,    CTRL_CLOSE_EVENT,
        CTRL_LOGOFF_EVENT, CTRL_SHUTDOWN_EVENT,
    };

    for (const DWORD ctrlEvent : kHandledEvents)
    {
        vmxdeck::server::installShutdownHandlers();
        EXPECT_FALSE(vmxdeck::server::isShutdownRequested())
            << "ctrlEvent=" << ctrlEvent;

        EXPECT_EQ(vmxdeck::server::handleConsoleCtrl(ctrlEvent), TRUE)
            << "ctrlEvent=" << ctrlEvent;
        EXPECT_TRUE(vmxdeck::server::isShutdownRequested())
            << "ctrlEvent=" << ctrlEvent;

        vmxdeck::server::removeShutdownHandlers();
    }
}

TEST_F(
    ShutdownSignalTest,
    UnknownConsoleCtrlEventIsIgnored
)
{
    constexpr DWORD kUnknownCtrlEvent = 99U;

    vmxdeck::server::installShutdownHandlers();
    EXPECT_FALSE(vmxdeck::server::isShutdownRequested());

    EXPECT_EQ(vmxdeck::server::handleConsoleCtrl(kUnknownCtrlEvent), FALSE);
    EXPECT_FALSE(vmxdeck::server::isShutdownRequested());

    vmxdeck::server::removeShutdownHandlers();
}

TEST_F(
    ShutdownSignalTest,
    SignalsRequestShutdown
)
{
    constexpr std::array<int, 2U> kHandledSignals = {SIGINT, SIGTERM};

    for (const int sig : kHandledSignals)
    {
        vmxdeck::server::installShutdownHandlers();
        EXPECT_FALSE(vmxdeck::server::isShutdownRequested()) << "sig=" << sig;

        ASSERT_EQ(std::raise(sig), 0) << "sig=" << sig;
        EXPECT_TRUE(vmxdeck::server::isShutdownRequested()) << "sig=" << sig;

        vmxdeck::server::removeShutdownHandlers();
    }
}
