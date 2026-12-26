/**
 * @file DesktopServiceTest.cpp
 * @brief Unit tests for what `server --install` writes.
 */

/* ==== Application Includes ================================================ */
#include "DesktopService.h"

/* ==== Library Includes ==================================================== */
#include <gtest/gtest.h>

/* ==== Standard Library Includes =========================================== */
#include <string>
#include <vector>

using vmxdeck::server::deckAccessRules;
using vmxdeck::server::desktopServiceArguments;
using vmxdeck::server::desktopServiceUnit;
using vmxdeck::server::quoteForSystemd;

using Arguments = std::vector<std::string>;

/* ==== Tests =============================================================== */

TEST(
    DesktopServiceTest,
    DefaultsStayOnThisComputer
)
{
    EXPECT_EQ(
        desktopServiceArguments({"--install"}, "/state"), (Arguments{
                                                              "--web",
                                                              "8080",
                                                              "--web-bind",
                                                              "127.0.0.1",
                                                              "--pairing-file",
                                                              "/state/pairing",
                                                              "--host-key-file",
                                                              "/state/host-key",
                                                              "--quiet",
                                                          })
    );
}

TEST(
    DesktopServiceTest,
    KeepsWhatTheUserAskedFor
)
{
    const Arguments given = {
        "--install", "--web=9000",           "--max-volume",    "150",
        "-v",        "--pairing-file=/mine", "--host-key-file", "/key",
    };
    EXPECT_EQ(
        desktopServiceArguments(given, "/state"),
        Arguments(given.begin() + 1, given.end())
    );
    // An option that isn't about what to serve leaves the default in place
    const Arguments loud =
        desktopServiceArguments({"--max-volume", "150", "--install"}, "/state");
    EXPECT_EQ(loud.at(0), "--max-volume");
    EXPECT_EQ(loud.at(2), "--web");
}

TEST(
    DesktopServiceTest,
    QuotesArgumentsForSystemd
)
{
    EXPECT_EQ(quoteForSystemd("--web"), R"("--web")");
    EXPECT_EQ(quoteForSystemd(""), R"("")");
    EXPECT_EQ(
        quoteForSystemd("/home/a b/100% \"$x\"\\"),
        R"("/home/a b/100%% \"$$x\"\\")"
    );
    EXPECT_EQ(quoteForSystemd("a\nExecStart=b"), R"("a\nExecStart=b")");
}

TEST(
    DesktopServiceTest,
    WritesOneExecStartLine
)
{
    const std::string unit =
        desktopServiceUnit("/home/me/server", {"--tcp", "9000\nUser=root"});
    EXPECT_NE(
        unit.find(
            "\nExecStart=\"/home/me/server\" \"--tcp\" "
            "\"9000\\nUser=root\"\n"
        ),
        std::string::npos
    );
    EXPECT_NE(unit.find("WantedBy=default.target"), std::string::npos);
}

TEST(
    DesktopServiceTest,
    AccessRulesCoverTheDeckAndItsBootloaderOnly
)
{
    const std::string rules = deckAccessRules();
    EXPECT_NE(
        rules.find(
            R"(SUBSYSTEM=="tty", ATTRS{manufacturer}=="VMX Deck", TAG+="uaccess")"
        ),
        std::string::npos
    );
    EXPECT_NE(
        rules.find(
            R"(SUBSYSTEM=="tty", ATTRS{manufacturer}=="VMXD", TAG+="uaccess")"
        ),
        std::string::npos
    );
    EXPECT_EQ(rules.find("MODE"), std::string::npos) << "not for everybody";
}
