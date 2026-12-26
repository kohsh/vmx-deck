/**
 * @file DesktopService.cpp
 * @ingroup vmxdeck_server
 * @brief Text of the systemd user service and the udev rules.
 */

/* ==== Application Includes ================================================ */
#include "DesktopService.h"

/* ==== Library Includes ==================================================== */
#include <fmt/format.h>
#include <vmxdeck/wire_protocol/usb_identity.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <initializer_list>
#include <iterator>

namespace vmxdeck::server
{

/* ==== Static Function Implementations ===================================== */

namespace
{

bool
hasOption
(
    const std::vector<std::string>         &arguments,
    std::initializer_list<std::string_view> names
)
{
    return std::ranges::any_of(
        arguments,
        [&names](const std::string &argument)
        {
            return std::ranges::any_of(
                names,
                [&argument](std::string_view name)
                {
                    return (argument == name) ||
                           argument.starts_with(std::string(name) + "=");
                }
            );
        }
    );
}

} // namespace

/* ==== Public Function Implementations ===================================== */

std::vector<std::string>
desktopServiceArguments
(
    const std::vector<std::string> &given,
    const std::filesystem::path    &stateDir
)
{
    std::vector<std::string> arguments;
    std::ranges::copy_if(
        given, std::back_inserter(arguments),
        [](const std::string &argument) { return argument != "--install"; }
    );
    if (!hasOption(arguments, {"--web", "--tcp", "--serial", "-s"}))
    {
        arguments.insert(
            arguments.end(), {"--web", "8080", "--web-bind", "127.0.0.1"}
        );
    }
    if (!hasOption(arguments, {"--pairing-file"}))
    {
        arguments.insert(
            arguments.end(),
            {"--pairing-file", (stateDir / "pairing").generic_string()}
        );
    }
    if (!hasOption(arguments, {"--host-key-file"}))
    {
        arguments.insert(
            arguments.end(),
            {"--host-key-file", (stateDir / "host-key").generic_string()}
        );
    }
    if (!hasOption(arguments, {"-v", "--verbose", "-q", "--quiet"}))
    {
        arguments.emplace_back("--quiet");
    }
    return arguments;
}

std::string
quoteForSystemd
(
    std::string_view argument
)
{
    std::string quoted = "\"";
    for (const char c : argument)
    {
        switch (c)
        {
            case '"':
            case '\\': quoted += '\\'; break;
            case '%': quoted += '%'; break;
            case '$': quoted += '$'; break;
            default: break;
        }
        if (c == '\n')
        {
            quoted += "\\n";
        }
        else
        {
            quoted += c;
        }
    }
    return quoted + '"';
}

std::string
desktopServiceUnit
(
    const std::filesystem::path    &program,
    const std::vector<std::string> &arguments
)
{
    std::string command = quoteForSystemd(program.string());
    for (const std::string &argument : arguments)
    {
        command += ' ' + quoteForSystemd(argument);
    }
    return fmt::format(
        "# Written by `server --install`, which writes it anew each time.\n"
        "[Unit]\n"
        "Description=VMX Deck host\n"
        "Documentation=https://github.com/kohsh/vmx-deck\n"
        "After=pipewire-pulse.service pulseaudio.service\n"
        "StartLimitIntervalSec=300\n"
        "StartLimitBurst=5\n"
        "\n"
        "[Service]\n"
        "ExecStart={}\n"
        "Restart=on-failure\n"
        "RestartSec=5\n"
        "NoNewPrivileges=yes\n"
        "\n"
        "[Install]\n"
        "WantedBy=default.target\n",
        command
    );
}

std::string
deckAccessRules()
{
    std::string rules = "# VMX Deck: the logged-in user may open decks, and "
                        "ModemManager leaves\n"
                        "# them alone. Written by `server --install`.\n";
    for (const std::string_view manufacturer : {
             VMXDECK_USB_MANUFACTURER_STR,
             VMXDECK_USB_BOOTLOADER_MANUFACTURER_STR,
         })
    {
        rules += fmt::format(
            "ACTION!=\"remove\", SUBSYSTEM==\"usb\", "
            "ENV{{DEVTYPE}}==\"usb_device\", ATTR{{manufacturer}}==\"{0}\", "
            "ENV{{ID_MM_DEVICE_IGNORE}}=\"1\"\n"
            "ACTION!=\"remove\", SUBSYSTEM==\"tty\", "
            "ATTRS{{manufacturer}}==\"{0}\", TAG+=\"uaccess\"\n",
            manufacturer
        );
    }
    return rules;
}

} // namespace vmxdeck::server
