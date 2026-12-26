/**
 * @file InstallCommand_linux.cpp
 * @ingroup vmxdeck_server
 * @brief `server --install` with a systemd user service and udev rules.
 */

/* ==== Application Includes ================================================ */
#include "InstallCommand.h"

#include "DesktopService.h"

/* ==== Library Includes ==================================================== */
#include <fmt/core.h>

/* ==== System Includes ===================================================== */
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

/* ==== Standard Library Includes =========================================== */
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace vmxdeck::server
{

/* ==== Static Function Implementations ===================================== */

namespace
{

namespace fs = std::filesystem;

constexpr const char *kService   = "vmxdeck.service";
constexpr const char *kRulesFile = "/etc/udev/rules.d/70-vmxdeck.rules";

/** @brief Where everything goes, by the XDG base directory rules. */
struct InstallPaths
{
    fs::path folder;  /**< Ours alone: the program and a copy of the rules. */
    fs::path program; /**< In `folder`. */
    fs::path rules;   /**< In `folder`. */
    fs::path state;   /**< Ours alone: pairings and the host key. */
    fs::path link;    /**< In the user's `~/.local/bin`. */
    fs::path unit;    /**< The service. */
};

fs::path
baseDirectory
(
    const char     *pVariable,
    const fs::path &fallback
)
{
    // NOLINTNEXTLINE(concurrency-mt-unsafe): nothing else runs yet
    const char *pValue = std::getenv(pVariable);
    if ((pValue != nullptr) && fs::path(pValue).is_absolute())
    {
        return pValue;
    }
    // NOLINTNEXTLINE(concurrency-mt-unsafe): nothing else runs yet
    const char *pHome = std::getenv("HOME");
    if ((pHome == nullptr) || !fs::path(pHome).is_absolute())
    {
        throw std::runtime_error("HOME isn't set");
    }
    return fs::path(pHome) / fallback;
}

InstallPaths
installPaths()
{
    InstallPaths paths;
    paths.folder  = baseDirectory("XDG_DATA_HOME", ".local/share") / "vmxdeck";
    paths.program = paths.folder / "server";
    paths.rules   = paths.folder / "70-vmxdeck.rules";
    paths.state   = baseDirectory("XDG_STATE_HOME", ".local/state") / "vmxdeck";
    paths.link    = baseDirectory("", ".local/bin") / "vmxdeck-server";
    paths.unit =
        baseDirectory("XDG_CONFIG_HOME", ".config") / "systemd/user" / kService;
    return paths;
}

/** @brief Runs a program with this terminal; its exit code, or -1. */
int
run
(
    const std::vector<std::string> &command
)
{
    std::vector<char *> argv;
    argv.reserve(command.size() + 1U);
    for (const std::string &argument : command)
    {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast): POSIX's type
        argv.push_back(const_cast<char *>(argument.c_str()));
    }
    argv.push_back(nullptr);
    (void)std::fflush(nullptr);
    pid_t pid = 0;
    if (posix_spawnp(
            &pid, argv.front(), nullptr, nullptr, argv.data(), environ
        ) != 0)
    {
        return -1;
    }
    int status = 0;
    if (waitpid(pid, &status, 0) != pid)
    {
        return -1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

/** @brief Replaces a file in one step, so a running program isn't disturbed. */
void
writeFile
(
    const fs::path    &path,
    const std::string &content
)
{
    fs::create_directories(path.parent_path());
    const fs::path temporary = path.string() + ".new";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        out << content;
        out.close();
        if (!out)
        {
            throw std::runtime_error("can't write " + temporary.string());
        }
    }
    fs::rename(temporary, path);
}

std::string
readFile
(
    const fs::path &path
)
{
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

void
installProgram
(
    const InstallPaths &paths
)
{
    const fs::path self = fs::read_symlink("/proc/self/exe");
    fs::create_directories(paths.folder);
    if (!fs::exists(paths.program) || !fs::equivalent(self, paths.program))
    {
        const fs::path temporary = paths.program.string() + ".new";
        fs::copy_file(self, temporary, fs::copy_options::overwrite_existing);
        fs::permissions(
            temporary, fs::perms::owner_all | fs::perms::group_read |
                           fs::perms::group_exec | fs::perms::others_read |
                           fs::perms::others_exec
        );
        fs::rename(temporary, paths.program);
    }
    fs::create_directories(paths.link.parent_path());
    if (fs::is_symlink(paths.link))
    {
        fs::remove(paths.link);
    }
    if (!fs::exists(paths.link)) // Never over someone's own file
    {
        fs::create_symlink(paths.program, paths.link);
    }
}

bool
ask
(
    const char *pQuestion
)
{
    if ((isatty(STDIN_FILENO) == 0) || (isatty(STDOUT_FILENO) == 0))
    {
        return false;
    }
    fmt::print("{} [Y/n] ", pQuestion);
    (void)std::fflush(stdout);
    std::string answer;
    if (!std::getline(std::cin, answer))
    {
        return false;
    }
    return answer.empty() || (answer.front() == 'y') || (answer.front() == 'Y');
}

/** @brief Runs a fixed script as root, after sudo or the desktop asked for the
 *         password. @p argument is its `$1`. */
bool
runAsRoot
(
    const char     *pScript,
    const fs::path &argument
)
{
    int code = run({"sudo", "sh", "-c", pScript, "sh", argument.string()});
    if (code == -1) // No sudo
    {
        code = run({"pkexec", "sh", "-c", pScript, "sh", argument.string()});
    }
    return code == 0;
}

void
installAccessRules
(
    const InstallPaths &paths
)
{
    const std::string rules = deckAccessRules();
    writeFile(paths.rules, rules);
    if (readFile(kRulesFile) == rules)
    {
        fmt::print("USB access: already set up.\n");
        return;
    }
    fmt::print(
        "\nUSB access: on many systems only administrators may open a deck. "
        "This rule lets\nthe logged-in user do it, for VMX Deck devices "
        "only:\n\n{}\n",
        rules
    );
    constexpr const char *kScript =
        "install -m 644 \"$1\" /etc/udev/rules.d/70-vmxdeck.rules && "
        "udevadm control --reload && "
        "udevadm trigger --action=change --subsystem-match=usb "
        "--subsystem-match=tty";
    if (ask("Install it? This asks for your administrator password.") &&
        runAsRoot(kScript, paths.rules))
    {
        fmt::print("USB access: set up.\n");
        return;
    }
    fmt::print(
        "USB access: not set up. To do it later:\n"
        "  sudo install -m 644 '{}' {}\n"
        "  sudo udevadm control --reload && sudo udevadm trigger\n",
        paths.rules.string(), kRulesFile
    );
}

} // namespace

/* ==== Public Function Implementations ===================================== */

int
runInstall
(
    const std::vector<std::string> &arguments
)
{
    if (geteuid() == 0)
    {
        fmt::print(
            stderr, "Run --install as yourself, not as root: sound belongs to "
                    "the user who is logged in.\n"
        );
        return EXIT_FAILURE;
    }
    const InstallPaths paths = installPaths();
    installProgram(paths);
    fs::create_directories(paths.state);
    fs::permissions(paths.state, fs::perms::owner_all);
    writeFile(
        paths.unit,
        desktopServiceUnit(
            paths.program, desktopServiceArguments(arguments, paths.state)
        )
    );
    fmt::print(
        "Installed {}\nService   {}\n", paths.program.string(),
        paths.unit.string()
    );
    installAccessRules(paths);

    if ((run({"systemctl", "--user", "daemon-reload"}) != 0) ||
        (run({"systemctl", "--user", "enable", kService}) != 0) ||
        (run({"systemctl", "--user", "restart", kService}) != 0))
    {
        fmt::print(
            stderr,
            "\nCan't start the service: systemd's user services aren't "
            "available here. Start\n{} yourself when you log in.\n",
            paths.program.string()
        );
        return EXIT_FAILURE;
    }
    fmt::print(
        "\nVMX Deck is running, and starts when you log in.\n"
        "  Its state:  systemctl --user status {0}\n"
        "  Its log:    journalctl --user -u {0}\n"
        "  Undo:       {1} --uninstall\n",
        kService, paths.link.string()
    );
    return EXIT_SUCCESS;
}

int
runUninstall()
{
    if (geteuid() == 0)
    {
        fmt::print(stderr, "Run --uninstall as yourself, not as root.\n");
        return EXIT_FAILURE;
    }
    const InstallPaths paths = installPaths();
    if (fs::exists(paths.unit))
    {
        (void)run({"systemctl", "--user", "disable", "--now", kService});
        fs::remove(paths.unit);
        (void)run({"systemctl", "--user", "daemon-reload"});
    }
    if (fs::is_symlink(paths.link) &&
        (fs::read_symlink(paths.link) == paths.program))
    {
        fs::remove(paths.link);
    }
    fs::remove_all(paths.folder);
    fs::remove_all(paths.state);
    fmt::print("Removed the service, the program and its paired devices.\n");

    if (fs::exists(kRulesFile))
    {
        constexpr const char *kScript =
            "rm -f \"$1\" && udevadm control --reload";
        if (!ask(
                "Remove the USB access rule too? This asks for your "
                "administrator password."
            ) ||
            !runAsRoot(kScript, kRulesFile))
        {
            fmt::print("The USB access rule stays: {}\n", kRulesFile);
        }
    }
    return EXIT_SUCCESS;
}

} // namespace vmxdeck::server
