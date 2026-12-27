"""Read a deck board's wiring from its board package's sources.

The board package's ``board_config.c`` (its family's, in
``src/client/boards/<package>/``) holds the one ``vmxDeckBoardConfig_t``
descriptor, which names each signal's pin with ``EMBR_HAL_PIN(<number>)``,
``EMBR_HAL_STM32_PIN(<port>, <number>)`` or ``EMBR_HAL_STM32_PIN_AF(...)``; the
number may be a macro from the board's ``board_params.h``. This reads them
back, so the wiring diagrams (tools/docs/generate_wiring.py) draw the pins
the firmware drives instead of a copy of them.

  python3 tools/board/board_pins.py <board>   print the board's nets and pins
"""

from __future__ import annotations

import re
import sys
from dataclasses import dataclass
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
BOARDS_DIR = REPO / "src/client/boards"

#: net -> the descriptor field that wires it (vmxDeckBoardConfig_t)
NET_FIELDS: dict[str, str] = {
    "tx": "uart.pinTx",
    "rx": "uart.pinRx",
    "e1a": "encNavTimer.pinA",
    "e1b": "encNavTimer.pinB",
    "e1sw": "encNavButton",
    "e2a": "encVolTimer.pinA",
    "e2b": "encVolTimer.pinB",
    "e2sw": "encVolButton",
    "bl": "backlightPwm.pin",
    "cs": "lcdCs",
    "dc": "lcdDc",
    "rst": "lcdRst",
    "sck": "lcdSpi.pinSck",
    "mosi": "lcdSpi.pinMosi",
    "led": "ledGpio",
}


@dataclass(frozen=True)
class BoardPin:
    """One signal's GPIO: its port letter (None on a flat GPIO space) and pin."""

    port: str | None
    pin: int


def _package(board: str) -> Path:
    """The board package directory (VMXDECK_BOARD_PACKAGE in board.cmake or
    the family.cmake it includes)."""
    text = (BOARDS_DIR / board / "board.cmake").read_text()
    family = re.search(r'include\("\$\{CMAKE_CURRENT_LIST_DIR\}/\.\./(\w+)/family\.cmake"\)', text)
    if family:
        text = (BOARDS_DIR / family.group(1) / "family.cmake").read_text()
    package = re.search(r'set\(VMXDECK_BOARD_PACKAGE "(\w+)"\)', text)
    if not package:
        raise ValueError(f"{board}: no VMXDECK_BOARD_PACKAGE")
    return BOARDS_DIR / package.group(1)


def _macros(board: str) -> dict[str, str]:
    """The board's board_params.h macros (name -> value), if it has one."""
    params = BOARDS_DIR / board / "board_params.h"
    if not params.is_file():
        return {}
    return dict(re.findall(r"^#define (\w+)\s+(.+?)\s*$", params.read_text(), re.M))


def _int(value: str, macros: dict[str, str]) -> int:
    for _ in range(4):
        value = macros.get(value.strip(), value).strip()
    return int(re.fullmatch(r"\(?\s*(\d+)U?\s*\)?", value).group(1))


# clang-format may put each argument on a line of its own.
_PIN = re.compile(
    r"EMBR_HAL_(?:PIN\(\s*(?P<flat>\w+)\s*\)|STM32_PIN(?:_AF)?\(\s*(?P<port>[A-Z]),\s*(?P<number>\w+)[^)]*\))"
)


def _fields(source: str) -> dict[str, re.Match[str]]:
    """Every designated initialiser that is a pin, by its field path."""
    source = re.sub(r"/\*.*?\*/|//[^\n]*", "", source, flags=re.S)
    out: dict[str, re.Match[str]] = {}
    path: list[str] = []
    pending: str | None = None
    for token in re.finditer(r"\.(\w+)\s*=\s*(EMBR_HAL_\w*PIN\w*\([^)]*\)|[^,{}]*)|([{}])", source):
        name, value, brace = token.groups()
        if brace == "{":
            path.append(pending or "")
            pending = None
        elif brace == "}":
            if path:
                path.pop()
        elif not value.strip():
            pending = name
        elif pin := _PIN.fullmatch(value.strip()):
            out[".".join(p for p in [*path, name] if p)] = pin
    return out


def read_pins(board: str) -> dict[str, BoardPin]:
    """``board``'s nets (NET_FIELDS) and the pins its firmware drives them on."""
    macros = _macros(board)
    fields = _fields((_package(board) / "board_config.c").read_text())
    pins: dict[str, BoardPin] = {}
    for net, field in NET_FIELDS.items():
        # A plain GPIO's own field, `lcdCs.pin`, or a peripheral's, `uart.pinTx`.
        pin = next((v for k, v in fields.items() if k.endswith((field, f"{field}.pin"))), None)
        if pin is None:
            raise ValueError(f"{board}: board_config.c names no pin for {field}")
        pins[net] = BoardPin(pin["port"], _int(pin["flat"] or pin["number"], macros))
    return pins


def main(argv: list[str]) -> int:
    for net, pin in read_pins(argv[0]).items():
        print(f"{net:5} {pin.port or '-'} {pin.pin}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
