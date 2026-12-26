#!/usr/bin/env python3
"""End-to-end test on Linux: a client changes a real sound server's volumes through `server`.

Runs inside vmx's `sound_server.sh run`, which starts a private PipeWire or PulseAudio with no
sound card. A virtual device stands in for the speakers, `pacat` for an app and `pactl` for
another mixer.

  1. Without --max-volume, a volume another program raised to 130 % shows, and the client can only
     set up to 100 %.
  2. With --max-volume 150, it can set up to 150 %.
  3. An app appears, changes its volume and disappears.
"""

import re
import subprocess
import sys
import time

from test_tcp_lifecycle import start_reader, wait_for_line

SINK = "vmxdeck_test"


def pactl(*args):
    return subprocess.run(["pactl", *args], check=True, capture_output=True, text=True, env=None).stdout


def sink_volume():
    return int(re.search(r"(\d+)%", pactl("get-sink-volume", SINK))[1])


def make_default():
    """Makes the device the default one. PipeWire refuses until its session manager is up,
    which can be a moment after the server itself answers."""
    for _ in range(50):
        if subprocess.run(["pactl", "set-default-sink", SINK], capture_output=True).returncode == 0:
            return
        time.sleep(0.2)
    raise AssertionError("the sound server doesn't accept a default device")


def settle_volume(percent):
    """Sets the device's volume and makes sure it lasts: on a busy machine PipeWire can
    replace a volume set right after the device appeared with the device's default."""
    for _ in range(10):
        pactl("set-sink-volume", SINK, f"{percent}%")
        time.sleep(0.5)
        if sink_volume() == percent:
            return
    raise AssertionError(f"the sound server doesn't keep {percent} %")


class Session:
    """A server and one client connected to it."""

    def __init__(self, server, client, *options):
        self.server = subprocess.Popen([server, "--tcp", "0", "--quiet", *options], stdout=subprocess.PIPE,
                                       stderr=subprocess.STDOUT, text=True)
        _, match = wait_for_line(start_reader(self.server.stdout), r"LISTENING tcp://(\S+)", label="server")
        self.client = subprocess.Popen([client, "--tcp", match[1], "--headless"], stdin=subprocess.PIPE,
                                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        self.lines = start_reader(self.client.stdout)

    def expect(self, pattern):
        return wait_for_line(self.lines, pattern, timeout=10.0, label="client")[1]

    def send(self, command):
        self.client.stdin.write(command + "\n")
        self.client.stdin.flush()

    def __enter__(self):
        return self

    def __exit__(self, *_):
        for process in (self.client, self.server):
            process.terminate()
            process.wait(timeout=10)


def main():
    server, client = sys.argv[1:3]
    pactl("load-module", "module-null-sink", f"sink_name={SINK}", "sink_properties=device.description=Test-Speakers")
    make_default()
    time.sleep(0.5)
    settle_volume(130)

    with Session(server, client) as session:
        device = session.expect(r'DEVICE_ADDED #(\d+) "Test-Speakers" vol=130\.0% \[DEFAULT\]')[1]
        session.expect("SNAPSHOT_COMPLETE")
        session.send(f"set-dev-vol {device} 1.4")
        session.expect(rf"DEVICE_UPDATED #{device} vol=100\.0%")
        assert sink_volume() == 100, sink_volume()
        session.send(f"set-dev-mute {device} 1")
        session.expect(rf"DEVICE_UPDATED #{device} .*mute")
        assert "yes" in pactl("get-sink-mute", SINK)
        pactl("set-sink-mute", SINK, "0")

    with Session(server, client, "--max-volume", "150") as session:
        device = session.expect(r'DEVICE_ADDED #(\d+) "Test-Speakers"')[1]
        session.expect("SNAPSHOT_COMPLETE")
        session.send(f"set-dev-vol {device} 1.9")
        session.expect(rf"DEVICE_UPDATED #{device} vol=150\.0%")
        assert sink_volume() == 150, sink_volume()

        with open("/dev/zero", "rb") as silence:
            app = subprocess.Popen(["pacat", f"--device={SINK}", "--client-name=Test App"], stdin=silence)
            number = session.expect(r'SESSION_ADDED #(\d+) \(dev#\d+\) "Test App"')[1]
            session.send(f"set-sess-vol {number} 0.4")
            session.expect(rf"SESSION_UPDATED #{number} vol=40\.0%")
            assert " 40%" in pactl("list", "sink-inputs")
            app.terminate()
            app.wait(timeout=10)
        session.expect(rf"SESSION_REMOVED #{number}")

    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
