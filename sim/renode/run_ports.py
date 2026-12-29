"""The ports of a run, chosen by the programs themselves, so that runs can go side by side.

Renode's models listen on any free port when given -1 (the panel bridge, the UART
socket, the emulated computer's USB sockets), and the server on `--tcp 0`. Each says
on its output which port it took; Listening reads that as the lines come, before
embr.e2e.Processes keeps only its tail.

uart_socket_script() is the monitor script that puts the board's UART on a free port
(Embr's EmbrUartSocket.cs), for $uartResc in vmxdeck_client.resc.
"""

from __future__ import annotations

import re
import threading
import time
from pathlib import Path
from typing import IO, TYPE_CHECKING

if TYPE_CHECKING:  # Not at run time: tools/media runs this without Embr's Python.
    from embr.e2e import Processes

#: A Renode model's line for a port it listens on: EmbrPanelBridge.cs, EmbrUartSocket.cs
#: ("EmbrUartSocket for <uart> listening on ..."), EmbrUsbHostServer.cs (EmbrUsbData, EmbrUsbCommand).
RENODE = re.compile(r"(EmbrPanelBridge|EmbrUartSocket|EmbrUsbData|EmbrUsbCommand)(?: for \S+)? listening on "
                    r"127\.0\.0\.1:(\d+)")
#: The server's line for its TCP port (src/server/main.cpp).
SERVER = re.compile(r"^(LISTENING) tcp://127\.0\.0\.1:(\d+)")
#: Any port: what Renode's models and the server take for it.
ANY_PORT = -1


class Listening:
    """The ports that a program's output reports, by the first group of @p pattern: from
    embr.e2e.Processes's @p name (follow()) or from a stream of its own (read())."""

    def __init__(self, pattern: re.Pattern[str]) -> None:
        self.ports: dict[str, int] = {}
        self.changed = threading.Condition()
        self.pattern = pattern

    def follow(self, run: Processes, name: str) -> Listening:
        """Reads @p name's output in @p run: the lines it already has, then each as it comes,
        ahead of the tap that was there (RenodeClock's). The tap first, so that no line falls
        between the two; one seen twice says the same."""
        previous = run.taps.get(name)

        def take(line: str) -> bool:
            self._see(line)
            return previous(line) if previous is not None else False

        run.tap(name, take)
        for line in run.tail(name, run.keep_lines):
            self._see(line)
        return self

    def read(self, stream: IO[str]) -> Listening:
        """Reads @p stream (a program's output, as text) to its end, in a thread of its own."""
        def drain() -> None:
            for line in stream:
                self._see(line)
        threading.Thread(target=drain, daemon=True).start()
        return self

    def _see(self, line: str) -> None:
        found = self.pattern.search(line)
        if found is not None:
            with self.changed:
                self.ports[found.group(1)] = int(found.group(2))
                self.changed.notify_all()

    def wait(self, what: str, timeout_s: float) -> int:
        """The port @p what listens on, once it says so; 0 if it hasn't within @p timeout_s (host time:
        how long a program takes to start, which no emulated clock decides)."""
        deadline = time.monotonic() + timeout_s
        with self.changed:
            while what not in self.ports:
                left = deadline - time.monotonic()
                if left <= 0:
                    return 0
                self.changed.wait(left)
            return self.ports[what]


def uart_socket_script(work: Path, uart: str) -> Path:
    """A monitor script, in @p work, that serves @p uart (as `sysbus.usart1`) on a free TCP port."""
    name = uart.removeprefix("sysbus.")
    script = work / f"uart_socket_{name}.resc"
    script.write_text(
        "include @renode/models/EmbrUartSocket.cs\n"
        f'machine LoadPlatformDescriptionFromString "uart_socket: Miscellaneous.EmbrUartSocket @ none '
        f'{{ uart: {name}; port: {ANY_PORT}; name: \\"{name}\\" }}"\n',
        encoding="utf-8",
    )
    return script
