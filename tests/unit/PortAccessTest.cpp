/**
 * @file PortAccessTest.cpp
 * @brief Unit tests for finding decks that may not be opened.
 */

/* ==== Application Includes ================================================ */
#include "PortAccess.h"

/* ==== Library Includes ==================================================== */
#include <gtest/gtest.h>
#include <vmxdeck/wire_protocol/usb_identity.h>

/* ==== Standard Library Includes =========================================== */
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

/* ==== Tests =============================================================== */

TEST(
    PortAccessTest,
    ReportsOnlyDecksThatRefuse
)
{
    namespace fs = std::filesystem;
    const fs::path folder =
        fs::path(testing::TempDir()) / "vmxdeck_port_access";
    fs::remove_all(folder);
    fs::create_directories(folder);
    const auto port = [&folder](const char *pName, bool bDeck, bool bOpen)
    {
        const fs::path path = folder / pName;
        std::ofstream(path) << "port";
        fs::permissions(path, bOpen ? fs::perms::owner_all : fs::perms::none);
        embr::link::SerialPortInfo info;
        info.port         = path.string();
        info.manufacturer = bDeck ? VMXDECK_USB_MANUFACTURER_STR : "Other";
        info.product      = bDeck ? VMXDECK_USB_PRODUCT_STR : "Gadget";
        return info;
    };
    const auto refused = port("refused", true, false);
    if (std::ifstream(refused.port).is_open())
    {
        std::error_code ec;
        fs::permissions(refused.port, fs::perms::owner_all, ec);
        fs::remove_all(folder, ec);
        GTEST_SKIP() << "nothing refuses this user (root, or Windows)";
    }
    auto unplugged  = refused;
    unplugged.port += "-gone";

    EXPECT_EQ(
        vmxdeck::server::decksWithoutAccess(
            {
                port("open", true, true),
                refused,
                port("not a deck", false, false),
                unplugged,
            }
        ),
        std::vector<std::string>{refused.port}
    );

    std::error_code ec;
    fs::permissions(refused.port, fs::perms::owner_all, ec);
    fs::remove_all(folder, ec);
}

TEST(
    PortAccessTest,
    ReportsNothingWhenNoDeckRefuses
)
{
    namespace fs = std::filesystem;
    const fs::path folder =
        fs::path(testing::TempDir()) / "vmxdeck_port_access_open";
    fs::remove_all(folder);
    fs::create_directories(folder);
    const fs::path openPath = folder / "open";
    std::ofstream(openPath) << "port";

    embr::link::SerialPortInfo openDeck;
    openDeck.port         = openPath.string();
    openDeck.manufacturer = VMXDECK_USB_MANUFACTURER_STR;
    openDeck.product      = VMXDECK_USB_PRODUCT_STR;

    embr::link::SerialPortInfo other;
    other.port         = (folder / "other").string();
    other.manufacturer = "Other";
    other.product      = "Gadget";

    auto unplugged  = openDeck;
    unplugged.port += "-gone";

    EXPECT_TRUE(vmxdeck::server::decksWithoutAccess({}).empty());
    EXPECT_TRUE(
        vmxdeck::server::decksWithoutAccess({openDeck, other, unplugged})
            .empty()
    );

    std::error_code ec;
    fs::remove_all(folder, ec);
}
