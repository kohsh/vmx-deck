/**
 * @file InstallCommand_other.cpp
 * @ingroup vmxdeck_server
 * @brief `server --install` where there is a desktop app for that.
 */

/* ==== Application Includes ================================================ */
#include "InstallCommand.h"

/* ==== Library Includes ==================================================== */
#include <fmt/core.h>

/* ==== Standard Library Includes =========================================== */
#include <cstdio>
#include <cstdlib>

namespace vmxdeck::server
{

/* ==== Public Function Implementations ===================================== */

int
runInstall
(
    const std::vector<std::string> & /*arguments*/
)
{
    fmt::print(
        stderr, "--install is for Linux. Here, the VMX Deck app starts at "
                "login and finds decks by itself.\n"
    );
    return EXIT_FAILURE;
}

int
runUninstall()
{
    return runInstall({});
}

} // namespace vmxdeck::server
