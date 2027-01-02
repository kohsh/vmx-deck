/**
 * @file InstallCommandTest_other.cpp
 * @brief Unit tests for the non-Linux `server --install` / `--uninstall`
 *        stand-in (`InstallCommand_other.cpp`).
 */

/* ==== Application Includes ================================================ */
#include "InstallCommand.h"

/* ==== Library Includes ==================================================== */
#include <gtest/gtest.h>

/* ==== Standard Library Includes =========================================== */
#include <cstdio>
#include <cstdlib>
#include <string>

/* ==== Tests =============================================================== */

TEST(
    InstallCommandTest,
    RunInstallExplainsLinuxOnlyAndFails
)
{
    testing::internal::CaptureStderr();
    const int exitCode = vmxdeck::server::runInstall({"--install", "--web"});
    (void)std::fflush(stderr);
    const std::string output = testing::internal::GetCapturedStderr();

    EXPECT_EQ(exitCode, EXIT_FAILURE);
    EXPECT_NE(output.find("--install is for Linux."), std::string::npos)
        << output;
    EXPECT_NE(output.find("VMX Deck app"), std::string::npos) << output;
}

TEST(
    InstallCommandTest,
    RunUninstallExplainsLinuxOnlyAndFails
)
{
    testing::internal::CaptureStderr();
    const int exitCode = vmxdeck::server::runUninstall();
    (void)std::fflush(stderr);
    const std::string output = testing::internal::GetCapturedStderr();

    EXPECT_EQ(exitCode, EXIT_FAILURE);
    EXPECT_NE(output.find("--install is for Linux."), std::string::npos)
        << output;
    EXPECT_NE(output.find("VMX Deck app"), std::string::npos) << output;
}
