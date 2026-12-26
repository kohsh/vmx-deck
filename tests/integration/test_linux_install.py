#!/usr/bin/env python3
"""`server --install` and `--uninstall` in a home folder of their own.

`systemctl` and `sudo` are stand-ins that write down how they were called, so nothing outside the
temporary folder changes. A pseudo-terminal answers the question about USB access.
"""

import os
import pty
import stat
import subprocess
import sys
import tempfile
from pathlib import Path

RULES = "/etc/udev/rules.d/70-vmxdeck.rules"


class Desktop:
    """A user's home, and what was run in it."""

    def __init__(self, folder, server):
        self.home = Path(folder) / "home"
        self.server = server
        self.calls_file = Path(folder) / "calls"
        self.program = self.home / ".local/share/vmxdeck/server"
        self.rules = self.home / ".local/share/vmxdeck/70-vmxdeck.rules"
        self.state = self.home / ".local/state/vmxdeck"
        self.link = self.home / ".local/bin/vmxdeck-server"
        self.unit = self.home / ".config/systemd/user/vmxdeck.service"
        tools = Path(folder) / "tools"
        tools.mkdir()
        self.home.mkdir()
        for name in ("systemctl", "sudo", "pkexec"):
            tool = tools / name
            tool.write_text(f'#!/bin/sh\necho "{name} $*" >>"{self.calls_file}"\nexit ${{FAKE_{name.upper()}_EXIT:-0}}\n')
            tool.chmod(0o755)
        self.env = {"HOME": str(self.home), "PATH": f"{tools}:/usr/bin:/bin", "LC_ALL": "C"}

    def run(self, *options, answer=None, **env):
        """Runs the server; (exit code, output, what it called). With @p answer, on a terminal."""
        self.calls_file.write_text("")
        command = [str(options[0]) if isinstance(options[0], Path) else self.server,
                   *(options[1:] if isinstance(options[0], Path) else options)]
        environment = {**self.env, **env}
        if answer is None:
            done = subprocess.run(command, env=environment, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, text=True, timeout=30)
            return done.returncode, done.stdout, self.calls_file.read_text().splitlines()
        master, slave = pty.openpty()
        process = subprocess.Popen(command, env=environment, stdin=slave, stdout=slave, stderr=slave)
        os.close(slave)
        os.write(master, answer.encode())
        output = b""
        while True:
            try:
                data = os.read(master, 4096)
            except OSError:  # Linux: the other side closed
                break
            if not data:
                break
            output += data
        os.close(master)
        return process.wait(timeout=30), output.decode(), self.calls_file.read_text().splitlines()


def check(condition, *details):
    if not condition:
        raise AssertionError("\n".join(map(str, details)))


def install(desktop):
    code, output, calls = desktop.run("--install")
    check(code == 0, output)
    check(desktop.program.read_bytes() == Path(desktop.server).read_bytes(), "another program")
    check(stat.S_IMODE(desktop.program.stat().st_mode) == 0o755, oct(desktop.program.stat().st_mode))
    check(desktop.link.resolve() == desktop.program.resolve(), desktop.link)
    check(stat.S_IMODE(desktop.state.stat().st_mode) == 0o700, "others can read the pairings")
    unit = desktop.unit.read_text()
    check(f'ExecStart="{desktop.program}" "--web" "8080" "--web-bind" "127.0.0.1"' in unit, unit)
    check(f'"--pairing-file" "{desktop.state}/pairing"' in unit, unit)
    check(calls == ["systemctl --user daemon-reload", "systemctl --user enable vmxdeck.service",
                    "systemctl --user restart vmxdeck.service"], calls)
    if not Path(RULES).exists():
        check(f"sudo install -m 644 '{desktop.rules}' {RULES}" in output, output)
        check('ATTRS{manufacturer}=="VMX Deck"' in desktop.rules.read_text(), "no rule")


def install_again(desktop):
    """Another set of options, started from the installed program itself."""
    code, output, _ = desktop.run(desktop.link, "--install", "--tcp", "9000", "--max-volume", "150")
    check(code == 0, output)
    unit = desktop.unit.read_text()
    check('"--tcp" "9000" "--max-volume" "150"' in unit and "--web" not in unit, unit)
    check(not list(desktop.program.parent.glob("*.new")), "leftovers")


def usb_access(desktop):
    if Path(RULES).exists():  # This computer has the rule already
        return
    code, output, calls = desktop.run("--install", answer="n\n")
    check(code == 0 and "not set up" in output, output)
    check(not any(call.startswith("sudo") for call in calls), calls)
    code, output, calls = desktop.run("--install", answer="\n")
    check(code == 0 and "USB access: set up." in output, output)
    asked = [call for call in calls if call.startswith("sudo")]
    check(len(asked) == 1 and "udevadm control --reload" in asked[0] and asked[0].endswith(str(desktop.rules)), calls)
    code, output, _ = desktop.run("--install", answer="y\n", FAKE_SUDO_EXIT="1")
    check(code == 0 and "not set up" in output, "a wrong password isn't the end", output)


def without_systemd(desktop):
    code, output, _ = desktop.run("--install", FAKE_SYSTEMCTL_EXIT="1")
    check(code == 1 and "Can't start the service" in output, output)


def uninstall(desktop):
    (desktop.state / "pairing").write_text("a paired phone")
    code, output, calls = desktop.run(desktop.link, "--uninstall")
    check(code == 0, output)
    check(calls[:2] == ["systemctl --user disable --now vmxdeck.service", "systemctl --user daemon-reload"], calls)
    for path in (desktop.program.parent, desktop.state, desktop.unit):
        check(not path.exists(), f"{path} is still there")
    check(not desktop.link.is_symlink(), "the link is still there")
    code, output, calls = desktop.run("--uninstall")
    check(code == 0 and not calls, "nothing to remove isn't an error", output, calls)


def leaves_other_files_alone(desktop):
    desktop.link.parent.mkdir(parents=True, exist_ok=True)
    desktop.link.write_text("someone's own script")
    check(desktop.run("--install")[0] == 0, "refused")
    check(desktop.run("--uninstall")[0] == 0, "refused")
    check(desktop.link.read_text() == "someone's own script", "overwrote or removed it")


def needs_a_home(desktop):
    code, output, _ = desktop.run("--install", HOME="")
    check(code == 1 and "HOME" in output, output)


def main():
    if os.geteuid() == 0:
        done = subprocess.run([sys.argv[1], "--install"], capture_output=True, text=True)
        check(done.returncode == 1 and "not as root" in done.stderr, done)
        print("PASS (as root: only that it refuses)")
        return 0
    for step in ((install, install_again, usb_access, without_systemd, uninstall),
                 (leaves_other_files_alone, needs_a_home)):
        with tempfile.TemporaryDirectory(prefix="vmxdeck install ") as folder:  # With a blank, on purpose
            desktop = Desktop(folder, sys.argv[1])
            for part in step:
                part(desktop)
                print("ok", part.__name__)
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
