#!/usr/bin/env python3
"""Deterministic generator for the per-board wiring schematics and breadboard
diagrams in docs/.

Every board gets the same picture: the MCU board on the left with its real
physical header pinout (top view, USB at the top), the GMT020-02 ST7789 LCD to
its right, the two rotary encoders below the LCD, and the debug UART adapter
(or onboard USB-C UART note on ESP32-P4-Pico) below the board, on a dark canvas
with one colour per wire.

Every pin comes from the board packages themselves (each board's
`board_config.c` and `board_params.h`, read by tools/board/board_pins.py), and
`check_header()` verifies every physical header row against the firmware's pins,
so a board whose pins change gets a stale diagram, which `--check` reports.

Usage (from anywhere):

  python3 tools/docs/generate_wiring.py           write every docs/wiring_*.svg & docs/breadboard_*.svg
  python3 tools/docs/generate_wiring.py --check   fail if any is out of date
"""

from __future__ import annotations

import argparse
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path
from xml.sax.saxutils import escape as xml_escape

REPO_ROOT = Path(__file__).resolve().parents[2]
DOCS = REPO_ROOT / "docs"

sys.path.insert(0, str(REPO_ROOT / "tools/board"))
from board_pins import read_pins  # noqa: E402

# ==== Layout (the canvas of the original Black Pill schematic) ===============

W, H = 1520, 1154
BG = "#0d1117"
PIN_L_X, PIN_R_X = 252, 492  # header pin columns
LCD_PIN_X, LCD_PIN_Y0, LCD_PIN_DY = 704, 234, 32
LCD_ORDER = ["gnd", "3v3", "sck", "mosi", "rst", "dc", "cs", "bl"]
LCD_TRUNK_X0, LCD_TRUNK_DX = 532, 24
ENC_TRUNK_X0, ENC_TRUNK_DX = 212, 20  # innermost trunk, then outwards
ENC_BUS_Y0, ENC_BUS_DY = 768, 20
ENC_PIN_Y = 742
ENC_PIN_X = {"e1sw": 772, "e1b": 868, "e1a": 964, "e2b": 1134, "e2a": 1230, "e2sw": 1326}
ENC_POWER_X = {"enc1": (810, 920), "enc2": (1176, 1286)}  # (3V3, GND) drops from the right rails
UART_TRUNK_X0, UART_TRUNK_DX = 90, 22
UART_PIN_X = 148
UART_PIN_Y = {"rx": 918, "tx": 944, "gnd": 970}

#: net -> (colour, stroke width, dashed)
NETS: dict[str, tuple[str, float, bool]] = {
    "gnd": ("#94a3b8", 3.0, False),
    "3v3": ("#ef4444", 3.0, False),
    "mosi": ("#84cc16", 2.6, False),
    "sck": ("#f97316", 2.6, False),
    "rst": ("#ec4899", 2.6, False),
    "dc": ("#a855f7", 2.6, False),
    "cs": ("#38bdf8", 2.6, False),
    "bl": ("#facc15", 2.6, True),
    "e1sw": ("#e879f9", 2.6, False),
    "e1b": ("#2dd4bf", 2.6, False),
    "e1a": ("#22c55e", 2.6, False),
    "e2b": ("#a78bfa", 2.6, False),
    "e2a": ("#3b82f6", 2.6, False),
    "e2sw": ("#fb923c", 2.6, False),
    "rx": ("#06b6d4", 2.6, False),
    "tx": ("#fbbf24", 2.6, False),
}
LCD_NETS = ("mosi", "sck", "rst", "dc", "cs", "bl")
ENC_NETS = ("e1sw", "e1b", "e1a", "e2b", "e2a", "e2sw")
UART_NETS = ("tx", "rx")
LED_BLUE = "#38bdf8"

SANS = '-apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, Helvetica, Arial, sans-serif'
MONO = "ui-monospace, SFMono-Regular, Menlo, Consolas, monospace"


# ==== Board Tables ===========================================================


@dataclass
class Pin:
    """One physical header row: its label, and the net wired to it (None: unused)."""

    label: str
    net: str | None = None
    led: bool = False  # an unused/status pin drawn in the LED colour


@dataclass
class Board:
    out: str
    title: str
    subtitle: str
    aria: str
    name: str
    usb: str
    chip: tuple[str, str, str]
    left: list[Pin | None]
    right: list[Pin | None]
    #: the pin name each net's wire ends on, for the modules and the legend
    pins: dict[str, str]
    bottom_box: str
    lcd_sub: str
    bl_note: str
    enc1_sub: str
    enc2_sub: str
    uart: str  # "USART1" or "UART0"
    legend_tag: dict[str, str]  # net -> peripheral after the pin in the legend
    footer: str
    footnote: str
    row_y0: int = 158
    row_dy: int = 28
    led_mark: tuple[int, int] | None = None  # onboard LED marker (x, y)
    notes: list[str] = field(default_factory=list)  # lines inside the board
    legend_pins: dict[str, str] | None = None  # the legend's pin names, if not `pins`
    onboard_uart_note: tuple[str, str, str] | None = None  # replaces external USB-TTL wiring when onboard


def source_pins(board: str, prefix: str) -> dict[str, str]:
    """`board`'s nets and pin names, from its board package: `prefix`, the
    port letter (STM32) and the pin number, e.g. PA7, GP3, GPIO29."""
    return {net: f"{prefix}{p.port or ''}{p.pin}" for net, p in read_pins(board).items()}


def pull_ups(pins: dict[str, str]) -> str:
    """The encoder pins' list/span for the pull-up footnote."""
    def key(name: str) -> tuple[str, int]:
        return re.sub(r"\d+", "", name), int(re.sub(r"\D+", "", name))
    names = sorted((pins[n] for n in ENC_NETS), key=key)
    nums = [int(re.sub(r"\D+", "", nm)) for nm in names]
    prefixes = {re.sub(r"\d+", "", nm) for nm in names}
    if len(prefixes) == 1 and nums == list(range(nums[0], nums[0] + len(nums))):
        return f"{names[0]}–{names[-1]}"
    return ", ".join(names)


def check_header(
    board: str,
    rows: list[Pin | None],
    pins: dict[str, str],
    *,
    skip_nets: set[str] | None = None,
    led_on_header: bool = True,
) -> None:
    """Fail if any physical header row's net doesn't match the firmware's pin,
    or if any signal is missing from the physical header."""
    skip = skip_nets or set()
    seen: set[str] = set()
    saw_led = False
    for row in rows:
        if not row:
            continue
        tokens = re.findall(r"[A-Za-z0-9_]+", row.label)
        if row.net in pins:
            if pins[row.net] not in tokens:
                raise SystemExit(f"{board}: header row {row.label!r} is not {row.net} ({pins[row.net]})")
            seen.add(row.net)
        if row.led:
            if pins["led"] not in tokens:
                raise SystemExit(f"{board}: LED row {row.label!r} is not LED ({pins['led']})")
            saw_led = True
    expected = set(LCD_NETS) | set(ENC_NETS) | (set(UART_NETS) - skip)
    missing = expected - seen
    if missing:
        raise SystemExit(f"{board}: physical header missing nets: {', '.join(sorted(missing))}")
    if led_on_header and not saw_led:
        raise SystemExit(f"{board}: physical header missing LED marker ({pins['led']})")


SUB_TAIL = "Dual 5-Pin Rotary Encoders + Debug UART"


def black_pill() -> Board:
    # WeAct Black Pill STM32F411CEU6 physical 2x20 headers, top view, USB-C at top.
    left = [
        Pin("PB12"), Pin("PB13"), Pin("PB14"), Pin("PB15"), Pin("PA8"),
        Pin("PA9    U1_TX", "tx"), Pin("PA10   U1_RX", "rx"),
        Pin("PA11 (USB-)"), Pin("PA12 (USB+)"), Pin("PA15"),
        Pin("PB3  ENC2_SW", "e2sw"), Pin("PB4   T3_CH1", "e2a"), Pin("PB5   T3_CH2", "e2b"),
        Pin("PB6   T4_CH1", "e1a"), Pin("PB7   T4_CH2", "e1b"), Pin("PB8  ENC1_SW", "e1sw"),
        Pin("PB9"), Pin("5V"), Pin("GND"), Pin("3V3"),
    ]
    right = [
        Pin("5V"), Pin("GND", "gnd"), Pin("3V3", "3v3"), Pin("PB10"), Pin("PB2"), Pin("PB1"), Pin("PB0"),
        Pin("MOSI PA7", "mosi"), Pin("PA6"), Pin("SCK  PA5", "sck"), Pin("RST  PA4", "rst"),
        Pin("DC   PA3", "dc"), Pin("CS   PA2", "cs"), Pin("BL   PA1", "bl"), Pin("(KEY) PA0"),
        Pin("NRST"), Pin("PC15"), Pin("PC14"), Pin("PC13", led=True), Pin("VBAT"),
    ]
    pins = source_pins("stm32f411ce_blackpill", "P")
    check_header("stm32f411ce_blackpill", left + right, pins)
    return Board(
        out="wiring_diagram.svg",
        title="VMX Deck — STM32F411CE Hardware Wiring Schematic",
        subtitle="WeAct Black Pill (STM32F411CEU6, 3.3 V logic, top view) + GMT020-02 2.0-inch IPS LCD (ST7789VW, 320×240) + Dual 5-Pin Rotary Encoders + USART1 Debug UART",
        aria="STM32F411CE Black Pill to GMT020-02 ST7789 LCD, Dual Rotary Encoders, and USART1 Wiring Diagram",
        name="WeAct Black Pill",
        usb="USB-C",
        chip=("STM32F411", "CEU6 · 96MHz", "512K / 128K"),
        left=left,
        right=right,
        pins=pins,
        bottom_box="SWD: PA13/14",
        lcd_sub="ST7789VW · 320×240 Landscape · 3.3 V SPI1 (24 MHz DMA)",
        bl_note="TIM2_CH2 20 kHz PWM",
        enc1_sub="TIM4 (AF2) · K1 (Left Knob)",
        enc2_sub="TIM3 (AF2) · K2 (Right Knob)",
        uart="USART1",
        legend_tag={"bl": "TIM2", "e1a": "TIM4", "e1b": "TIM4", "e2a": "TIM3", "e2b": "TIM3"},
        footer="DMA2: Str2/7=USART1 · Str3=SPI1 | Timers: SysTick · TIM11 · TIM2 · TIM3 · TIM4",
        footnote=f"*Omit encoder +3.3V wire if using bare EC11 switches without pull-up breakout boards (STM32 internal pull-ups enabled on {pull_ups(pins)}).",
        led_mark=(386, 662),
    )


def weact_g474() -> Board:
    # WeAct STM32G474CEU6 Core Board Long V1.0 physical 2x24 headers, top view, USB-C at top.
    # PB8 is BOOT0 (10k pull-down, button only), so ENC1_SW sits on PB9 right below PB7.
    left = [
        Pin("GND"), Pin("GND"), Pin("5V"), Pin("5V"),
        Pin("PB12"), Pin("PB13"), Pin("PB14"), Pin("PB15"),
        Pin("PC6", led=True), Pin("PA8"),
        Pin("PA9  U1_TX", "tx"), Pin("PA10 U1_RX", "rx"),
        Pin("PA11 (USB-)"), Pin("PA12 (USB+)"), Pin("PA15"), Pin("PC10"), Pin("PC11"),
        Pin("PB3  ENC2_SW", "e2sw"), Pin("PB4  T3_CH1", "e2a"), Pin("PB5  T3_CH2", "e2b"),
        Pin("PB6  T4_CH1", "e1a"), Pin("PB7  T4_CH2", "e1b"), Pin("PB9  ENC1_SW", "e1sw"),
        Pin("GND"),
    ]
    right = [
        Pin("GND", "gnd"), Pin("GND"), Pin("3V3", "3v3"), Pin("3V3"),
        Pin("PB11"), Pin("PB10"), Pin("VREF+"), Pin("PB2"), Pin("PB1"), Pin("PB0"), Pin("PC4"),
        Pin("MOSI PA7", "mosi"), Pin("PA6"), Pin("SCK  PA5", "sck"), Pin("RST  PA4", "rst"),
        Pin("DC   PA3", "dc"), Pin("CS   PA2", "cs"), Pin("BL   PA1", "bl"),
        Pin("PA0"), Pin("NRST"), Pin("(KEY) PC13"), Pin("VBAT"), Pin("3V3"), Pin("GND"),
    ]
    pins = source_pins("stm32g474ce_weact", "P")
    check_header("stm32g474ce_weact", left + right, pins)
    return Board(
        out="wiring_stm32g474ce_weact.svg",
        title="VMX Deck — STM32G474CE Hardware Wiring Schematic",
        subtitle=f"WeAct STM32G474CE Long (STM32G474CEU6, 3.3 V logic, top view) + GMT020-02 2.0-inch IPS LCD (ST7789VW, 320×240) + {SUB_TAIL}",
        aria="WeAct STM32G474CE to GMT020-02 ST7789 LCD, Dual Rotary Encoders, and USART1 Wiring Diagram",
        name="WeAct STM32G474CE",
        usb="USB-C",
        chip=("STM32G474", "CEU6 · 170MHz", "512K / 128K"),
        left=left,
        right=right,
        pins=pins,
        bottom_box="SWD: PA13/14",
        lcd_sub="ST7789VW · 320×240 Landscape · 3.3 V SPI1 (21.25 MHz DMA)",
        bl_note="TIM2_CH2 20 kHz PWM",
        enc1_sub="TIM4 (AF2) · K1 (Left Knob)",
        enc2_sub="TIM3 (AF2) · K2 (Right Knob)",
        uart="USART1",
        legend_tag={"bl": "TIM2", "e1a": "TIM4", "e1b": "TIM4", "e2a": "TIM3", "e2b": "TIM3"},
        footer="DMA1 Ch1=SPI1 TX | TIM6 tick · TIM2 · TIM3 · TIM4 · PB9 avoids BOOT0",
        footnote=f"*Omit encoder +3.3V wire if using bare EC11 switches without pull-up breakout boards (STM32 internal pull-ups enabled on {pull_ups(pins)}).",
        row_y0=154,
        row_dy=23,
        notes=["LED PC6 (hi)"],
    )


def pico2() -> Board:
    # Raspberry Pi Pico 2 (RP2350) physical 2x20 DIP headers, top view, micro-USB at top.
    # Left header: pins 1..20 (UART0 at top, encoders on GP10..GP15).
    # Right header: pins 40..21 (GND/3V3 at top, LCD SPI1 + ctrl on GP27/26/21/20/19/18).
    left = [
        Pin("GP0  U0_TX", "tx"), Pin("GP1  U0_RX", "rx"), Pin("GND"),
        Pin("GP2"), Pin("GP3"), Pin("GP4"), Pin("GP5"), Pin("GND"),
        Pin("GP6"), Pin("GP7"), Pin("GP8"), Pin("GP9"), Pin("GND"),
        Pin("GP10 ENC2_SW", "e2sw"), Pin("GP11 ENC2_A", "e2a"), Pin("GP12 ENC2_B", "e2b"),
        Pin("GP13 ENC1_A", "e1a"), Pin("GND"), Pin("GP14 ENC1_B", "e1b"), Pin("GP15 ENC1_SW", "e1sw"),
    ]
    right = [
        Pin("VBUS"), Pin("VSYS"), Pin("GND", "gnd"), Pin("3V3_EN"), Pin("3V3", "3v3"),
        Pin("ADC_VREF"), Pin("GP28"), Pin("AGND"),
        Pin("MOSI GP27", "mosi"), Pin("SCK  GP26", "sck"), Pin("RUN"), Pin("GP22"), Pin("GND"),
        Pin("RST  GP21", "rst"), Pin("DC   GP20", "dc"), Pin("CS   GP19", "cs"),
        Pin("BL   GP18", "bl"), Pin("GND"), Pin("GP17"), Pin("GP16"),
    ]
    pins = source_pins("rp2350_pico2_arm", "GP")
    check_header("rp2350_pico2_arm", left + right, pins, led_on_header=False)
    return Board(
        out="wiring_rp2350_pico2.svg",
        title="VMX Deck — RP2350 Pico 2 Hardware Wiring Schematic",
        subtitle=f"Raspberry Pi Pico 2 (RP2350, ARM or RISC-V build, 3.3 V logic, top view) + GMT020-02 2.0-inch IPS LCD (ST7789VW, 320×240) + {SUB_TAIL}",
        aria="Raspberry Pi Pico 2 to GMT020-02 ST7789 LCD, Dual Rotary Encoders, and UART0 Wiring Diagram",
        name="Raspberry Pi Pico 2",
        usb="micro-USB",
        chip=("RP2350", "A · 150MHz", "4M / 520K"),
        left=left,
        right=right,
        pins=pins,
        bottom_box="SWD: 3-pin DEBUG header",
        lcd_sub="ST7789VW · 320×240 Landscape · 3.3 V SPI1 (18.75 MHz DMA)",
        bl_note="PWM1 A 20 kHz PWM",
        enc1_sub="PIO0 SM0 · K1 (Left Knob)",
        enc2_sub="PIO0 SM1 · K2 (Right Knob)",
        uart="UART0",
        legend_tag={"bl": "PWM1", "e1a": "PIO0", "e1b": "PIO0", "e2a": "PIO0", "e2b": "PIO0"},
        footer="DMA ch0=SPI1 TX | TIMER0 · PWM1A · PIO0 SM0/1 (ARM & RISC-V)",
        footnote=f"*Omit encoder +3.3V wire if using bare EC11 switches without pull-up breakout boards (RP2350 internal pull-ups enabled on {pull_ups(pins)}).",
        notes=[f"LED {pins['led']}"],
    )


def esp32p4_pico() -> Board:
    # Waveshare ESP32-P4-Pico physical 2x20 headers, top view, USB-C (CH343P UART0) at top.
    # Left header: pins 1..20 (GPIO54 LED, encoders on GPIO18/17/16/15/14/6).
    # Right header: pins 40..21 (GND/3V3, LCD in exact 1:1 order on GPIO20/21/22/23/26/27).
    left = [
        Pin("GPIO54", led=True), Pin("GPIO19"), Pin("GND"),
        Pin("GPIO18 E2_SW", "e2sw"), Pin("GPIO17 E2_A", "e2a"), Pin("GPIO16 E2_B", "e2b"),
        Pin("GPIO15 E1_A", "e1a"), Pin("GND"), Pin("GPIO14 E1_B", "e1b"), Pin("GPIO6  E1_SW", "e1sw"),
        Pin("GPIO5 (JTAG)"), Pin("GPIO4 (JTAG)"), Pin("GND"),
        Pin("GPIO3 (JTAG)"), Pin("GPIO2 (JTAG)"),
        Pin("GPIO8 (SCL)"), Pin("GPIO7 (SDA)"), Pin("GND"),
        Pin("GPIO24 (DM)"), Pin("GPIO25 (DP)"),
    ]
    right = [
        Pin("VBUS"), Pin("VSYS"), Pin("GND", "gnd"), Pin("EN"), Pin("3V3", "3v3"),
        Pin("SCK  GPIO20", "sck"), Pin("MOSI GPIO21", "mosi"), Pin("GND"),
        Pin("RST  GPIO22", "rst"), Pin("DC   GPIO23", "dc"), Pin("RUN"),
        Pin("CS   GPIO26", "cs"), Pin("GND"), Pin("BL   GPIO27", "bl"),
        Pin("GPIO32"), Pin("GPIO33"), Pin("GPIO46"), Pin("GND"), Pin("GPIO47"), Pin("GPIO48"),
    ]
    pins = source_pins("esp32p4_pico", "GPIO")
    check_header("esp32p4_pico", left + right, pins, skip_nets={"tx", "rx"})
    return Board(
        out="wiring_esp32p4_pico.svg",
        title="VMX Deck — ESP32-P4-Pico Hardware Wiring Schematic",
        subtitle="Waveshare ESP32-P4-Pico (ESP32-P4, 3.3 V logic, top view) + GMT020-02 2.0-inch IPS LCD (ST7789VW, 320×240) + Dual 5-Pin Rotary Encoders + Onboard USB-C UART0",
        aria="Waveshare ESP32-P4-Pico to GMT020-02 ST7789 LCD, Dual Rotary Encoders, and Onboard UART0 Wiring Diagram",
        name="Waveshare ESP32-P4-Pico",
        usb="USB-C (UART0)",
        chip=("ESP32-P4", "2× RISC-V", "16 MB flash"),
        left=left,
        right=right,
        pins=pins,
        bottom_box="USB-HS OTG: 4-pin MX1.25",
        lcd_sub="ST7789VW · 320×240 Landscape · 3.3 V SPI2 (20 MHz GDMA)",
        bl_note="LEDC ch 0 20 kHz PWM",
        enc1_sub="PCNT · K1 (Left Knob)",
        enc2_sub="PCNT · K2 (Right Knob)",
        uart="UART0",
        legend_tag={"bl": "LEDC", "e1a": "PCNT", "e1b": "PCNT", "e2a": "PCNT", "e2b": "PCNT"},
        footer="GDMA=SPI2 TX | esp_timer · LEDC · PCNT | UART0 on top USB-C",
        footnote=f"*Omit encoder +3.3V wire if using bare EC11 switches without pull-up breakout boards (ESP32-P4 internal pull-ups enabled on {pull_ups(pins)}).",
        notes=["LED GPIO54"],
        onboard_uart_note=(
            "Onboard USB-C UART0 (CH343P)",
            "GPIO37 (TX) / GPIO38 (RX) · 115200 8N1",
            "No USB-TTL adapter needed; deck link uses bottom USB-HS",
        ),
    )


def esp32s3_feather() -> Board:
    # Adafruit ESP32-S3 Feather physical headers (16 left + 12 right bottom-aligned), top view, USB-C at top.
    # Left (16 pins, rows 0..15): RST, 3V, 3V, GND, A0..A5 (encoders), SCK, MO, MI, RX, TX, D8/NC.
    # Right (12 pins, rows 4..15): VBAT, EN, USB, D13 (LED), D12..D5 (LCD in exact 1:1 order!), SCL, SDA.
    gpio = source_pins("esp32s3_feather", "GPIO")
    left: list[Pin | None] = [
        Pin("RST"),
        Pin("3V", "3v3"),
        Pin("3V"),
        Pin("GND", "gnd"),
        Pin("A0/18 E2_SW", "e2sw"),
        Pin("A1/17 E2_A", "e2a"),
        Pin("A2/16 E2_B", "e2b"),
        Pin("A3/15 E1_A", "e1a"),
        Pin("A4/14 E1_B", "e1b"),
        Pin("A5/8  E1_SW", "e1sw"),
        Pin("SCK  GPIO36"),
        Pin("MO   GPIO35"),
        Pin("MI   GPIO37"),
        Pin("RX/38 U0_RX", "rx"),
        Pin("TX/39 U0_TX", "tx"),
        Pin("TXD0"),
    ]
    right: list[Pin | None] = [
        None, None, None, None,
        Pin("VBAT"),
        Pin("EN"),
        Pin("USB"),
        Pin("D13 GPIO13", led=True),
        Pin("SCK  D12/12", "sck"),
        Pin("MOSI D11/11", "mosi"),
        Pin("RST  D10/10", "rst"),
        Pin("DC   D9/9", "dc"),
        Pin("CS   D6/6", "cs"),
        Pin("BL   D5/5", "bl"),
        Pin("SCL  GPIO4"),
        Pin("SDA  GPIO3"),
    ]
    # Validate every net against board_pins.py (labels use shorthand digits like A0/18, D12/12).
    for col in (left, right):
        for row in col:
            if not row:
                continue
            nums = re.findall(r"\d+", row.label)
            if row.net in gpio:
                expected_num = gpio[row.net].removeprefix("GPIO")
                if expected_num not in nums:
                    raise SystemExit(f"esp32s3_feather: row {row.label!r} does not match {row.net} ({gpio[row.net]})")
            if row.led:
                expected_num = gpio["led"].removeprefix("GPIO")
                if expected_num not in nums:
                    raise SystemExit(f"esp32s3_feather: LED row {row.label!r} does not match {gpio['led']}")

    silk = {
        "GPIO18": "A0", "GPIO17": "A1", "GPIO16": "A2", "GPIO15": "A3", "GPIO14": "A4", "GPIO8": "A5",
        "GPIO12": "D12", "GPIO11": "D11", "GPIO10": "D10", "GPIO9": "D9", "GPIO6": "D6", "GPIO5": "D5",
        "GPIO39": "TX", "GPIO38": "RX",
    }
    pins = {n: f"{silk[g]}/{g}" if g in silk else g for n, g in gpio.items() if n != "led"}
    short = {n: silk.get(g, g) for n, g in gpio.items() if n != "led"}
    legend = {n: f"{silk[g]} {g}" if g in silk else g for n, g in gpio.items() if n != "led"}
    return Board(
        out="wiring_esp32s3_feather.svg",
        title="VMX Deck — ESP32-S3 Feather Hardware Wiring Schematic",
        subtitle=f"Adafruit ESP32-S3 Feather (ESP32-S3, 3.3 V logic, top view) + GMT020-02 2.0-inch IPS LCD (ST7789VW, 320×240) + {SUB_TAIL}",
        aria="Adafruit ESP32-S3 Feather to GMT020-02 ST7789 LCD, Dual Rotary Encoders, and UART0 Wiring Diagram",
        name="Adafruit ESP32-S3 Feather",
        usb="USB-C",
        chip=("ESP32-S3", "Xtensa LX7", "4 MB flash"),
        left=left,
        right=right,
        pins=short,
        bottom_box="BOOT: GPIO0",
        lcd_sub="ST7789VW · 320×240 Landscape · 3.3 V SPI2 (20 MHz GDMA)",
        bl_note="LEDC ch 0 20 kHz PWM",
        enc1_sub="PCNT · K1 (Left Knob)",
        enc2_sub="PCNT · K2 (Right Knob)",
        uart="UART0",
        legend_tag={"bl": "LEDC", "e1a": "PCNT", "e1b": "PCNT", "e2a": "PCNT", "e2b": "PCNT"},
        footer="GDMA=SPI2 TX (D12/D11 native FSPI) | esp_timer · LEDC · PCNT",
        footnote=f"*Omit encoder +3.3V wire if using bare EC11 switches without pull-up breakout boards (ESP32-S3 internal pull-ups enabled on {pull_ups({n: silk[gpio[n]] for n in ENC_NETS})}).",
        row_y0=166,
        row_dy=33,
        notes=["LED D13 (red)"],
        legend_pins=legend,
    )


BOARDS = [black_pill, weact_g474, pico2, esp32p4_pico, esp32s3_feather]


# ==== Routing ================================================================


@dataclass
class Seg:
    net: str
    x1: float
    y1: float
    x2: float
    y2: float

    @property
    def vertical(self) -> bool:
        return self.x1 == self.x2


def row_y(board: Board, i: int) -> int:
    return board.row_y0 + board.row_dy * i


def net_rows(board: Board, col: list[Pin | None]) -> dict[str, int]:
    return {p.net: row_y(board, i) for i, p in enumerate(col) if p and p.net}


def route(board: Board) -> list[Seg]:
    left, right = net_rows(board, board.left), net_rows(board, board.right)
    required = set(NETS) - (set(UART_NETS) if board.onboard_uart_note else set())
    missing = [n for n in required if n not in left and n not in right]
    if missing:
        raise SystemExit(f"{board.out}: no header row for {', '.join(missing)}")
    lcd_y = {n: LCD_PIN_Y0 + LCD_PIN_DY * i for i, n in enumerate(LCD_ORDER)}
    segs: list[Seg] = []

    # Power: GND and 3V3 may sit on the right header (Black Pill, G474, Pico 2,
    # ESP32-P4-Pico) or on the left header (ESP32-S3 Feather).
    gnd_on_right = "gnd" in right
    v33_on_right = "3v3" in right

    # Right-side power trunk for LCD + encoders.
    gy = right["gnd"] if gnd_on_right else 90
    py = right["3v3"] if v33_on_right else 136

    if gnd_on_right:
        gnd_pts = sorted({90, 114, gy, lcd_y["gnd"]})
        for a, b in zip(gnd_pts, gnd_pts[1:]):
            segs.append(Seg("gnd", 616, a, 616, b))
        segs.append(Seg("gnd", PIN_R_X, gy, 616, gy))
    else:
        ly = left["gnd"]
        # Route from left GND out to dedicated outer GND rail (x=48) and up to top rail (y=90).
        segs.append(Seg("gnd", 48, ly, PIN_L_X, ly))
        gnd_pts = sorted({90, 114, lcd_y["gnd"]})
        for a, b in zip(gnd_pts, gnd_pts[1:]):
            segs.append(Seg("gnd", 616, a, 616, b))

    # Shared GND rails: left rail down to UART (when external), top bridge, right rail to encoders.
    left_gnd_bottom = UART_PIN_Y["gnd"] if not board.onboard_uart_note else (left["gnd"] if not gnd_on_right else 90)
    if left_gnd_bottom > 90:
        segs.append(Seg("gnd", 48, 90, 48, left_gnd_bottom))
        segs.append(Seg("gnd", 48, 90, 616, 90))
    if not board.onboard_uart_note:
        segs.append(Seg("gnd", 48, UART_PIN_Y["gnd"], UART_PIN_X, UART_PIN_Y["gnd"]))

    segs += [
        Seg("gnd", 1474, 114, 1474, 560),
        Seg("gnd", ENC_POWER_X["enc1"][1], 560, ENC_POWER_X["enc1"][1], 584),
        Seg("gnd", ENC_POWER_X["enc2"][1], 560, ENC_POWER_X["enc2"][1], 584),
        Seg("gnd", 616, 114, 1474, 114),
        Seg("gnd", ENC_POWER_X["enc1"][1], 560, 1474, 560),
        Seg("gnd", 616, lcd_y["gnd"], LCD_PIN_X, lcd_y["gnd"]),
    ]

    if v33_on_right:
        v33_pts = sorted({136, py, lcd_y["3v3"]})
        for a, b in zip(v33_pts, v33_pts[1:]):
            segs.append(Seg("3v3", 576, a, 576, b))
        segs.append(Seg("3v3", PIN_R_X, py, 576, py))
    else:
        ly = left["3v3"]
        # Route from left 3V pin out to x=226, up to y=94 (between GND at y=86 and USB-C at y=98) across to x=576.
        top_3v_y = 95
        segs += [
            Seg("3v3", 226, ly, PIN_L_X, ly),
            Seg("3v3", 226, top_3v_y, 226, ly),
            Seg("3v3", 226, top_3v_y, 576, top_3v_y),
            Seg("3v3", 576, top_3v_y, 576, lcd_y["3v3"]),
        ]

    segs += [
        Seg("3v3", 1446, 136, 1446, 538),
        Seg("3v3", ENC_POWER_X["enc1"][0], 538, ENC_POWER_X["enc1"][0], 584),
        Seg("3v3", ENC_POWER_X["enc2"][0], 538, ENC_POWER_X["enc2"][0], 584),
        Seg("3v3", 576, 136, 1446, 136),
        Seg("3v3", ENC_POWER_X["enc1"][0], 538, 1446, 538),
        Seg("3v3", 576, lcd_y["3v3"], LCD_PIN_X, lcd_y["3v3"]),
    ]

    # LCD: one trunk per wire between the board and the LCD, in header order.
    # Sort trunks so signals matching LCD order top->bottom get clean non-crossing trunks!
    ordered_lcd = sorted(LCD_NETS, key=lambda n: right[n])
    for rank, net in enumerate(ordered_lcd):
        ym, yl = right[net], lcd_y[net]
        # If ym >= yl (pins below LCD pins), lower pin goes further right -> rank ascending works;
        # if ym < yl, higher pin goes further right -> pick trunk x cleanly.
        x = LCD_TRUNK_X0 + LCD_TRUNK_DX * rank
        segs += [Seg(net, x, min(ym, yl), x, max(ym, yl)), Seg(net, PIN_R_X, ym, x, ym), Seg(net, x, yl, LCD_PIN_X, yl)]

    # Encoders: nested down the left side, the lowest header pin innermost.
    for rank, net in enumerate(sorted(ENC_NETS, key=lambda n: -left[n])):
        x, y, bus, ex = ENC_TRUNK_X0 - ENC_TRUNK_DX * rank, left[net], ENC_BUS_Y0 + ENC_BUS_DY * rank, ENC_PIN_X[net]
        segs += [Seg(net, x, y, x, bus), Seg(net, ex, ENC_PIN_Y, ex, bus), Seg(net, x, y, PIN_L_X, y), Seg(net, x, bus, ex, bus)]

    # UART: outside the encoder wires, down to the external adapter (if used).
    if not board.onboard_uart_note:
        for rank, net in enumerate(sorted(UART_NETS, key=lambda n: -left[n])):
            x, y, ay = UART_TRUNK_X0 - UART_TRUNK_DX * rank, left[net], UART_PIN_Y[net]
            segs += [Seg(net, x, y, x, ay), Seg(net, x, y, PIN_L_X, y), Seg(net, x, ay, UART_PIN_X, ay)]
    return segs


def crossings(h: Seg, segs: list[Seg]) -> list[float]:
    """X of every other net's vertical a horizontal wire crosses."""
    x1, x2 = sorted((h.x1, h.x2))
    return sorted(
        v.x1 for v in segs
        if v.vertical and v.net != h.net and x1 < v.x1 < x2 and min(v.y1, v.y2) < h.y1 < max(v.y1, v.y2)
    )


def junctions(segs: list[Seg]) -> list[tuple[str, float, float]]:
    """Points where three or more wire ends of one net meet (T-nodes)."""
    found = []
    for net in NETS:
        mine = [s for s in segs if s.net == net]
        ends = [(s.x1, s.y1) for s in mine] + [(s.x2, s.y2) for s in mine]
        for pt in dict.fromkeys(ends):
            degree = ends.count(pt)
            for s in mine:
                inside_v = s.vertical and s.x1 == pt[0] and min(s.y1, s.y2) < pt[1] < max(s.y1, s.y2)
                inside_h = not s.vertical and s.y1 == pt[1] and min(s.x1, s.x2) < pt[0] < max(s.x1, s.x2)
                degree += 2 if inside_v or inside_h else 0
            if degree >= 3:
                found.append((net, *pt))
    return found


# ==== SVG ====================================================================


def n(v: float) -> str:
    return f"{v:g}"


def wire_attrs(net: str) -> str:
    colour, width, dashed = NETS[net]
    dash = ' stroke-dasharray="8 4"' if dashed else ""
    return f'class="wire" stroke="{colour}" stroke-width="{width:.1f}"{dash}'


def render(board: Board) -> str:
    segs = route(board)
    verts = [s for s in segs if s.vertical]
    horiz = [s for s in segs if not s.vertical]
    jumps = sum(len(crossings(h, segs)) for h in horiz)
    signal_jumps = sum(
        1 for h in horiz for x in crossings(h, segs)
        if h.net not in ("gnd", "3v3") and any(v.x1 == x and v.vertical and v.net not in ("gnd", "3v3") for v in verts)
    )
    o: list[str] = []
    add = o.append
    add(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}" role="img" aria-label="{board.aria}">')
    add("  <defs>\n    <style>")
    add(f"      .bg {{ fill: {BG}; }}")
    add(f"      .title {{ font-family: {SANS}; font-size: 22px; font-weight: 700; fill: #f0f6fc; }}")
    add(f"      .subtitle {{ font-family: {SANS}; font-size: 13px; fill: #8b949e; }}")
    add(f"      .mod-title {{ font-family: {SANS}; font-size: 14px; font-weight: 700; fill: #f0f6fc; }}")
    add(f"      .mod-sub {{ font-family: {MONO}; font-size: 11px; fill: #8b949e; }}")
    add(f"      .pin-lbl {{ font-family: {MONO}; font-size: 10.5px; font-weight: 600; fill: #e6edf3; }}")
    add(f"      .pin-dim {{ font-family: {MONO}; font-size: 10px; fill: #6e7681; }}")
    add(f"      .rail-lbl {{ font-family: {MONO}; font-size: 10px; font-weight: 700; letter-spacing: 1px; }}")
    add(f"      .legend-txt {{ font-family: {SANS}; font-size: 12px; fill: #e6edf3; }}")
    add("      .board-body { fill: #161b22; stroke: #30363d; stroke-width: 2; }")
    add("      .mcu-body { fill: #121821; stroke: #388bfd; stroke-width: 2; }")
    add("      .pcb-ic { fill: #1f2937; stroke: #484f58; stroke-width: 1.5; }")
    add("      .wire { fill: none; stroke-linecap: round; stroke-linejoin: round; }")
    add("    </style>")
    add('    <pattern id="smallGrid" width="20" height="20" patternUnits="userSpaceOnUse">')
    add('      <path d="M 20 0 L 0 0 0 20" fill="none" stroke="#161b22" stroke-width="1"/>')
    add("    </pattern>\n  </defs>\n")
    add("  <!-- Canvas Background -->")
    add(f'  <rect width="{W}" height="{H}" class="bg" rx="12"/>')
    add(f'  <rect width="{W}" height="{H}" fill="url(#smallGrid)" rx="12"/>\n')
    add("  <!-- Header -->")
    add(f'  <text x="36" y="42" class="title">{board.title}</text>')
    add(f'  <text x="36" y="64" class="subtitle">{board.subtitle}</text>')
    add('  <line x1="36" y1="80" x2="1484" y2="80" stroke="#30363d" stroke-width="1"/>\n')
    add("  <!-- Dedicated Outer Power Rail Zone Shading & Labels -->")
    if not board.onboard_uart_note or "gnd" not in net_rows(board, board.right):
        add('  <rect x="20" y="80" width="38" height="904" rx="6" fill="#94a3b8" fill-opacity="0.04" stroke="#94a3b8" stroke-opacity="0.16" stroke-dasharray="4 4"/>')
        add('  <text x="34" y="545" text-anchor="middle" transform="rotate(-90 34 545)" class="rail-lbl" fill="#94a3b8">DEDICATED GND RAIL</text>\n')
    add('  <rect x="1418" y="102" width="82" height="474" rx="6" fill="#ef4444" fill-opacity="0.04" stroke="#94a3b8" stroke-opacity="0.18" stroke-dasharray="4 4"/>')
    add('  <text x="1433" y="340" text-anchor="middle" transform="rotate(-90 1433 340)" class="rail-lbl" fill="#ef4444">3.3V RAIL</text>')
    add('  <text x="1489" y="340" text-anchor="middle" transform="rotate(-90 1489 340)" class="rail-lbl" fill="#94a3b8">GND RAIL</text>\n')

    add(f"  <!-- ======================== WIRE ROUTING LAYER ({jumps} total jumps; {signal_jumps} signal crossing{'s' if signal_jumps != 1 else ''}) == -->")
    add("  <!-- Layer 1: Vertical wire trunks -->")
    for s in verts:
        add(f'  <path d="M {n(s.x1)} {n(s.y1)} L {n(s.x2)} {n(s.y2)}" {wire_attrs(s.net)}/>')
    add("  <!-- Layer 2: Horizontal wires with automatic semicircular jump bridges -->")
    for s in horiz:
        attrs = wire_attrs(s.net)
        xs = crossings(s, segs)
        x1, x2 = sorted((s.x1, s.x2)) if xs else (s.x1, s.x2)
        y = n(s.y1)
        d = f"M {n(x1)} {y}"
        for x in xs:
            add(f'  <path d="M {n(x - 8)} {y} L {n(x - 6)} {y} A 6 6 0 0 1 {n(x + 6)} {y} L {n(x + 8)} {y}" fill="none" stroke="{BG}" stroke-width="{NETS[s.net][1] + 4.5:.1f}" stroke-linecap="round"/>')
            d += f" L {n(x - 6)} {y} A 6 6 0 0 1 {n(x + 6)} {y}"
        add(f'  <path d="{d} L {n(x2)} {y}" {attrs}/>')
    add("  <!-- Layer 3: Electrical junction dots (connected T-nodes only) -->")
    for net, x, y in junctions(segs):
        add(f'  <circle cx="{n(x)}" cy="{n(y)}" r="5" fill="{NETS[net][0]}" stroke="{BG}" stroke-width="2"/>')
    add("")
    o += mcu_group(board)
    o += lcd_group(board)
    o += encoder_groups(board)
    o += uart_group(board)
    o += legend(board)
    add("</svg>")
    return "\n".join(o) + "\n"


def pin_dot(x: int, y: int, net: str | None, led: bool = False) -> str:
    if net:
        return f'<circle cx="{x}" cy="{y}" r="5.5" fill="{NETS[net][0]}" stroke="{BG}" stroke-width="1.5"/>'
    return f'<circle cx="{x}" cy="{y}" r="4" fill="{LED_BLUE if led else "#30363d"}"/>'


def mcu_group(b: Board) -> list[str]:
    o = [f"  <!-- ======================== TOP-LEFT: {b.name.upper()} =========== -->", '  <g id="mcu-board">']
    o.append('    <rect x="240" y="112" width="264" height="624" rx="10" class="mcu-body"/>')
    usb_w = max(60, 12 + 6 * len(b.usb))
    o.append(f"    <!-- {b.usb} Port (Top) -->")
    o.append(f'    <rect x="{372 - usb_w // 2}" y="98" width="{usb_w}" height="24" rx="5" fill="#30363d" stroke="#8b949e" stroke-width="1.5"/>')
    o.append(f'    <text x="372" y="114" text-anchor="middle" font-family="ui-monospace, monospace" font-size="9.5" font-weight="700" fill="#e6edf3">{b.usb}</text>\n')
    o.append("    <!-- Board Title -->")
    o.append(f'    <text x="372" y="139" text-anchor="middle" class="mod-title">{b.name}</text>\n')
    o.append("    <!-- Center Chip Silhouette -->")
    o.append('    <g transform="translate(372, 224) rotate(45)">')
    o.append('      <rect x="-26" y="-26" width="52" height="52" rx="4" class="pcb-ic"/>')
    o.append("    </g>")
    o.append(f'    <text x="372" y="219" text-anchor="middle" font-family="ui-monospace, monospace" font-size="9.5" font-weight="700" fill="#f0f6fc">{b.chip[0]}</text>')
    o.append(f'    <text x="372" y="231" text-anchor="middle" font-family="ui-monospace, monospace" font-size="8.5" fill="#58a6ff">{b.chip[1]}</text>')
    o.append(f'    <text x="372" y="242" text-anchor="middle" font-family="ui-monospace, monospace" font-size="8" fill="#8b949e">{b.chip[2]}</text>\n')
    o.append("    <!-- Onboard LED & Debug Header (Bottom) -->")
    if b.led_mark:
        x, y = b.led_mark
        o.append(f'    <circle cx="{x}" cy="{y}" r="4" fill="{LED_BLUE}"/>')
        o.append(f'    <text x="{x + 10}" y="{y + 4}" font-family="ui-monospace, monospace" font-size="9.5" fill="{LED_BLUE}">LED</text>')
    for i, line in enumerate(b.notes):
        y = 696 - 16 * (len(b.notes) - 1 - i)
        if i == 0 and line.startswith("LED"):
            width = 5.7 * len(line)
            x0 = 372 - (width + 10) / 2
            o.append(f'    <circle cx="{n(round(x0 + 4))}" cy="{y - 4}" r="4" fill="{LED_BLUE}"/>')
            o.append(f'    <text x="{n(round(x0 + 14))}" y="{y}" font-family="ui-monospace, monospace" font-size="9.5" fill="{LED_BLUE}">{xml_escape(line)}</text>')
        else:
            o.append(f'    <text x="372" y="{y}" text-anchor="middle" font-family="ui-monospace, monospace" font-size="9.5" fill="#8b949e">{xml_escape(line)}</text>')
    box_w = max(96, 14 + round(5.8 * len(b.bottom_box)))
    o.append(f'    <rect x="{372 - box_w // 2}" y="708" width="{box_w}" height="20" rx="3" fill="#1f2937" stroke="#30363d"/>')
    o.append(f'    <text x="372" y="722" text-anchor="middle" font-family="ui-monospace, monospace" font-size="9.5" fill="#8b949e">{b.bottom_box}</text>\n')
    for side, col, x in (("left", b.left, PIN_L_X), ("right", b.right, PIN_R_X)):
        o.append(f"    <!-- {side.capitalize()} Physical Header (x = {x}, y = {b.row_y0} step {b.row_dy}) -->")
        o.append(f'    <g id="mcu-{side}-pins">')
        for i, p in enumerate(col):
            if p is None:
                continue
            y = row_y(b, i)
            cls = "pin-lbl" if (p.net or p.led) else "pin-dim"
            tx = f'<text x="263" y="{y + 3.5}" class="{cls}">' if side == "left" else f'<text x="481" y="{y + 3.5}" text-anchor="end" class="{cls}">'
            o.append(f"      {pin_dot(x, y, p.net, p.led)}{tx}{p.label}</text>")
        o.append("    </g>\n" if side == "left" else "    </g>")
    o.append("  </g>\n")
    return o


def lcd_group(b: Board) -> list[str]:
    labels = {"gnd": "1  GND", "3v3": "2  VCC (3.3V)", "sck": "3  SCL (SCK)", "mosi": "4  SDA (MOSI)",
              "rst": "5  RST", "dc": "6  DC / RS", "cs": "7  CS", "bl": "8  BL (PWM)"}
    o = ["  <!-- ======================== TOP-RIGHT: GMT020-02 LCD =================== -->", '  <g id="lcd-module">']
    o.append('    <rect x="704" y="160" width="692" height="352" rx="10" class="board-body"/>')
    o.append('    <text x="724" y="188" class="mod-title">GMT020-02 2.0-inch IPS TFT LCD</text>')
    o.append(f'    <text x="1374" y="188" text-anchor="end" class="mod-sub">{b.lcd_sub}</text>')
    o.append('    <line x1="724" y1="200" x2="1374" y2="200" stroke="#262c36" stroke-width="1"/>\n')
    o.append("    <!-- 8-Pin Header on LCD Left Edge (exact physical GMT020-02 order) -->")
    o.append('    <g id="lcd-pins">')
    for i, net in enumerate(LCD_ORDER):
        y = LCD_PIN_Y0 + LCD_PIN_DY * i
        o.append(f'      {pin_dot(LCD_PIN_X, y, net)}<text x="718" y="{y + 4}" class="pin-lbl">{labels[net]}</text>')
    o.append("    </g>")
    o.append(f'    <text x="722" y="484" class="mod-sub">{b.bl_note}</text>')
    o.append('    <text x="722" y="499" class="mod-sub">7-pin: omit BL (3.3V)</text>\n')
    o.append(LCD_PREVIEW)
    o.append("  </g>\n")
    return o


# The mock UI on the LCD card: the same on every board.
LCD_PREVIEW = """    <!-- Authentic Landscape Screen Bezel & UI Preview (Right Half of LCD Card) -->
    <rect x="894" y="216" width="480" height="278" rx="8" fill="#090d13" stroke="#30363d" stroke-width="2"/>
    <rect x="904" y="226" width="460" height="28" rx="3" fill="#16213e"/>
    <text x="916" y="245" font-family="ui-monospace, monospace" font-size="13" font-weight="700" fill="#38bdf8">VMX DECK</text>
    <rect x="1282" y="231" width="72" height="18" rx="4" fill="#065f46"/>
    <text x="1318" y="244" text-anchor="middle" font-family="ui-monospace, monospace" font-size="10.5" font-weight="700" fill="#6ee7b7">SYNCED</text>

    <!-- Mock Mixer Rows inside Preview -->
    <rect x="910" y="266" width="448" height="44" rx="4" fill="#1e293b" stroke="#38bdf8" stroke-width="1.4"/>
    <text x="924" y="293" font-family="ui-monospace, monospace" font-size="12.5" font-weight="700" fill="#f8fafc">Speakers</text>
    <rect x="1032" y="278" width="248" height="16" rx="3" fill="#0f172a"/>
    <rect x="1032" y="278" width="181" height="16" rx="3" fill="#38bdf8"/>
    <rect x="1032" y="290" width="142" height="4" fill="#34d399"/>
    <text x="1344" y="293" text-anchor="end" font-family="ui-monospace, monospace" font-size="12.5" font-weight="700" fill="#e2e8f0">73%</text>

    <rect x="910" y="320" width="448" height="44" rx="4" fill="#111827"/>
    <text x="924" y="347" font-family="ui-monospace, monospace" font-size="12.5" fill="#cbd5e1">Spotify</text>
    <rect x="1032" y="332" width="248" height="16" rx="3" fill="#0f172a"/>
    <rect x="1032" y="332" width="211" height="16" rx="3" fill="#818cf8"/>
    <rect x="1032" y="344" width="176" height="4" fill="#34d399"/>
    <text x="1344" y="347" text-anchor="end" font-family="ui-monospace, monospace" font-size="12.5" fill="#94a3b8">85%</text>

    <rect x="910" y="374" width="448" height="44" rx="4" fill="#111827"/>
    <text x="924" y="401" font-family="ui-monospace, monospace" font-size="12.5" fill="#94a3b8">Discord</text>
    <rect x="1032" y="386" width="248" height="16" rx="3" fill="#0f172a"/>
    <rect x="1032" y="386" width="112" height="16" rx="3" fill="#ef4444"/>
    <text x="1344" y="401" text-anchor="end" font-family="ui-monospace, monospace" font-size="12" font-weight="700" fill="#f87171">MUTE</text>

    <rect x="910" y="428" width="448" height="32" rx="3" fill="#0d1526"/>
    <text x="924" y="448" font-family="ui-monospace, monospace" font-size="11" fill="#94a3b8">Browser Audio</text>
    <rect x="1032" y="438" width="248" height="12" rx="2" fill="#0f172a"/>
    <rect x="1032" y="438" width="154" height="12" rx="2" fill="#38bdf8" fill-opacity="0.7"/>
    <text x="1344" y="448" text-anchor="end" font-family="ui-monospace, monospace" font-size="11" fill="#64748b">62%</text>

    <text x="1134" y="482" text-anchor="middle" font-family="ui-monospace, monospace" font-size="10.5" fill="#64748b">MODE 1/5: MIXER LIST      [K1: SEL / MODE   ·   K2: VOL / MUTE]</text>"""


def encoder_groups(b: Board) -> list[str]:
    o: list[str] = []
    specs = (
        ("enc1", "BOTTOM-RIGHT 1: ENCODER 1 (SELECT / MODE)", 704, "#22c55e", "756 644", "Encoder 1 — Select / Mode",
         b.enc1_sub, "Sel · Push: Mode · Hold: Sleep", (("e1sw", "SW"), ("e1b", "DT"), ("e1a", "CLK"))),
        ("enc2", "BOTTOM-RIGHT 2: ENCODER 2 (VOLUME / MUTE)", 1066, "#3b82f6", "1132 651", "Encoder 2 — Volume / Mute",
         b.enc2_sub, "Turn: Volume · Push: Mute", (("e2b", "DT"), ("e2a", "CLK"), ("e2sw", "SW"))),
    )
    for gid, banner, x0, colour, tip, title, sub, sub2, sigs in specs:
        kx = x0 + 52
        tx, ty = tip.split()
        o.append(f"  <!-- ======================== {banner} == -->")
        o.append(f'  <g id="{gid}-module">')
        o.append(f'    <rect x="{x0}" y="584" width="330" height="158" rx="10" class="board-body"/>\n')
        o.append("    <!-- Top Power Pins -->")
        vx, gx = ENC_POWER_X[gid]
        o.append(f'    {pin_dot(vx, 584, "3v3")}')
        o.append(f'    <text x="{vx}" y="602" text-anchor="middle" class="pin-lbl">+ 3.3V*</text>')
        o.append(f'    {pin_dot(gx, 584, "gnd")}')
        o.append(f'    <text x="{gx}" y="602" text-anchor="middle" class="pin-lbl">GND</text>\n')
        o.append("    <!-- Visual Knob & Card Info -->")
        o.append(f'    <circle cx="{kx}" cy="662" r="28" fill="#1f2937" stroke="{colour}" stroke-width="2.5"/>')
        o.append(f'    <circle cx="{kx}" cy="662" r="17" fill="#111827" stroke="#484f58" stroke-width="1.5"/>')
        o.append(f'    <line x1="{kx}" y1="662" x2="{tx}" y2="{ty}" stroke="{colour}" stroke-width="3" stroke-linecap="round"/>\n')
        o.append(f'    <text x="{x0 + 96}" y="644" class="mod-title">{title}</text>')
        o.append(f'    <text x="{x0 + 96}" y="663" class="mod-sub">{sub}</text>')
        o.append(f'    <text x="{x0 + 96}" y="681" class="mod-sub">{sub2}</text>\n')
        o.append("    <!-- Bottom 3 Signal Pins -->")
        for i, (net, name) in enumerate(sigs):
            x = ENC_PIN_X[net]
            o.append(f"    {pin_dot(x, ENC_PIN_Y, net)}")
            o.append(f'    <text x="{x}" y="730" text-anchor="middle" class="pin-lbl">{name} ({b.pins[net]})</text>' + ("\n" if i < 2 else ""))
        o.append("  </g>\n")
    return o


def uart_group(b: Board) -> list[str]:
    if b.onboard_uart_note:
        t1, t2, t3 = b.onboard_uart_note
        o = ["  <!-- ======================== BOTTOM-LEFT: ONBOARD USB-C UART =========== -->", '  <g id="uart-module">']
        o.append('    <rect x="148" y="892" width="440" height="98" rx="10" class="board-body"/>')
        o.append(f'    <text x="168" y="924" class="mod-title">{t1}</text>')
        o.append(f'    <text x="168" y="946" class="mod-sub">{t2}</text>')
        o.append(f'    <text x="168" y="968" class="mod-sub">{t3}</text>')
        o.append("  </g>\n")
        return o

    rx, tx = b.pins["rx"], b.pins["tx"]
    w = max(len(rx), len(tx))
    o = ["  <!-- ======================== BOTTOM-LEFT: USB-TTL SERIAL ADAPTER ======== -->", '  <g id="uart-module">']
    o.append('    <rect x="148" y="892" width="440" height="98" rx="10" class="board-body"/>\n')
    o.append("    <!-- Left Pins -->")
    o.append(f'    {pin_dot(148, 918, "rx")}')
    o.append(f'    <text x="162" y="922" class="pin-lbl">TXD → {rx:<{w}} ({b.uart}_RX)</text>\n')
    o.append(f'    {pin_dot(148, 944, "tx")}')
    o.append(f'    <text x="162" y="948" class="pin-lbl">RXD ← {tx:<{w}} ({b.uart}_TX)</text>\n')
    o.append(f'    {pin_dot(148, 970, "gnd")}')
    o.append('    <text x="162" y="974" class="pin-lbl">GND — Common Ground</text>\n')
    o.append("    <!-- Right Info Block -->")
    o.append('    <line x1="362" y1="906" x2="362" y2="976" stroke="#262c36" stroke-width="1"/>')
    o.append('    <text x="378" y="924" class="mod-title">USB-TTL Serial Adapter</text>')
    o.append('    <text x="378" y="944" class="mod-sub">3.3 V Logic · 115200 8N1</text>')
    o.append('    <text x="378" y="964" class="mod-sub">Set I/O jumper to 3.3 V</text>')
    o.append("  </g>\n")
    return o


def legend(b: Board) -> list[str]:
    pins = b.legend_pins or b.pins
    tag = {k: f" {v}" for k, v in b.legend_tag.items()}
    t = lambda net: tag.get(net, "")  # noqa: E731
    p = pins
    uart_tx_lbl = f"{b.uart} TX ({p['tx']} onboard)" if b.onboard_uart_note else f"{b.uart} TX ({p['tx']}→RXD)"
    uart_rx_lbl = f"{b.uart} RX ({p['rx']} onboard)" if b.onboard_uart_note else f"{b.uart} RX ({p['rx']}←TXD)"
    items = [
        ("sck", f"SCL / SCK ({p['sck']})"), ("mosi", f"SDA / MOSI ({p['mosi']})"), ("rst", f"LCD RST ({p['rst']})"),
        ("dc", f"LCD DC ({p['dc']})"), ("cs", f"LCD CS ({p['cs']})"), ("bl", f"BL PWM ({p['bl']}{t('bl')})"),
        ("e1a", f"Enc1 CLK ({p['e1a']}{t('e1a')})"), ("e1b", f"Enc1 DT ({p['e1b']}{t('e1b')})"), ("e1sw", f"Enc1 SW ({p['e1sw']})"),
        ("e2a", f"Enc2 CLK ({p['e2a']}{t('e2a')})"), ("e2b", f"Enc2 DT ({p['e2b']}{t('e2b')})"), ("e2sw", f"Enc2 SW ({p['e2sw']})"),
        ("tx", uart_tx_lbl), ("rx", uart_rx_lbl),
        ("3v3", "3.3 V Power Rail"), ("gnd", "GND Power Rail"),
    ]
    o = ["  <!-- ======================== LEGEND & SCHEMATIC SYMBOLS ================= -->"]
    o.append('  <rect x="36" y="1008" width="1448" height="130" rx="10" fill="#161b22" stroke="#30363d" stroke-width="1.5"/>')
    o.append('  <text x="56" y="1030" font-family="-apple-system, BlinkMacSystemFont, \'Segoe UI\', sans-serif" font-size="12" font-weight="700" fill="#8b949e">PER-WIRE COLOR KEY &amp; SCHEMATIC CONVENTIONS</text>\n')
    o.append("  <!-- Schematic Symbol Mini-Key -->")
    o.append('  <line x1="1030" y1="1014" x2="1030" y2="1036" stroke="#64748b" stroke-width="2.2"/>')
    o.append(f'  <path d="M 1014 1025 L 1024 1025 A 6 6 0 0 1 1036 1025 L 1046 1025" fill="none" stroke="{BG}" stroke-width="6"/>')
    o.append('  <path d="M 1014 1025 L 1024 1025 A 6 6 0 0 1 1036 1025 L 1046 1025" fill="none" stroke="#38bdf8" stroke-width="2.5" stroke-linecap="round"/>')
    o.append('  <text x="1054" y="1029" class="legend-txt">Crossing (No Connection)</text>\n')
    o.append('  <line x1="1260" y1="1014" x2="1260" y2="1036" stroke="#ef4444" stroke-width="2.5"/>')
    o.append('  <line x1="1260" y1="1025" x2="1278" y2="1025" stroke="#ef4444" stroke-width="2.5"/>')
    o.append(f'  <circle cx="1260" cy="1025" r="4.5" fill="#ef4444" stroke="{BG}" stroke-width="1.5"/>')
    o.append('  <text x="1286" y="1029" class="legend-txt">Connected Junction</text>\n')
    o.append('  <line x1="56" y1="1042" x2="1464" y2="1042" stroke="#262c36" stroke-width="1"/>\n')
    o.append("  <!-- Color Key Rows -->")
    for i, (net, text) in enumerate(items):
        x, y = 56 + 240 * (i % 6), 1062 + 24 * (i // 6)
        dash = ' stroke-dasharray="6 3"' if NETS[net][2] else ""
        o.append(f'  <line x1="{x}" y1="{y}" x2="{x + 26}" y2="{y}" class="wire" stroke="{NETS[net][0]}" stroke-width="3"{dash}/><text x="{x + 34}" y="{y + 4}" class="legend-txt">{text}</text>')
    o.append("\n  <!-- Footer Note -->")
    o.append(f'  <text x="1464" y="1114" text-anchor="end" class="mod-sub">{xml_escape(b.footer)}</text>')
    o.append(f'  <text x="56" y="1130" class="mod-sub">{xml_escape(b.footnote)}</text>')
    return o


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="fail if a generated SVG is out of date")
    args = parser.parse_args()
    stale = []
    for make in BOARDS:
        board = make()
        path = DOCS / board.out
        svg = render(board)
        if args.check:
            if not path.is_file() or path.read_text(encoding="utf-8") != svg:
                stale.append(board.out)
            continue
        path.write_text(svg, encoding="utf-8")
        print(f"wrote {path.relative_to(REPO_ROOT)}")

    # Also generate / check the per-board dual-30-row breadboard diagrams.
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import generate_breadboard  # noqa: E402
    stale += generate_breadboard.run(check=args.check)

    if stale:
        print("Out of date (run tools/docs/generate_wiring.py): " + ", ".join(stale), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
