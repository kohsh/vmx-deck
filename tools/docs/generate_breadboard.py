#!/usr/bin/env python3
"""Deterministic generator for per-board dual-30-row breadboard wiring layouts
in docs/breadboard_<board>.svg.

Uses the exact same two-30-row (400 tie-point) breadboard canvas, colors, and
hole-by-hole bench wiring table style as docs/breadboard_wiring_diagram.svg
(Black Pill), matched to each board's verified physical header pitch and rows:
  - WeAct STM32G474CE Long:  0.6" pitch, 24 rows (A:b1-b24 & A:f1-f24)
  - Raspberry Pi Pico 2:     0.7" pitch, 20 rows (A:b1-b20 & A:g1-g20)
  - Waveshare ESP32-P4-Pico: 0.7" pitch, 20 rows (A:b1-b20 & A:g1-g20)
  - Adafruit ESP32-S3 Feather: 0.8" pitch, 16L+12R (A:b1-b16 & A:h5-h16)

Invoked automatically by tools/docs/generate_wiring.py (and --check).
"""

from __future__ import annotations

import sys
from dataclasses import dataclass
from pathlib import Path
from xml.sax.saxutils import escape as xml_escape

REPO_ROOT = Path(__file__).resolve().parents[2]
DOCS = REPO_ROOT / "docs"

sys.path.insert(0, str(Path(__file__).resolve().parent))
import generate_wiring as gw  # noqa: E402

W, H = 1600, 1244
BG = "#0d1117"
SANS = '-apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, Helvetica, Arial, sans-serif'
MONO = "ui-monospace, SFMono-Regular, Menlo, Consolas, monospace"

# Breadboard geometry (identical to docs/breadboard_wiring_diagram.svg)
ROW_Y0, ROW_DY = 172, 29  # row 1 = 172 .. row 30 = 1013

BOARD_X0 = {"A": 246, "B": 720}
COL_X = {
    "A": {
        "L+": 272, "L-": 294,
        "a": 340, "b": 366, "c": 392, "d": 418, "e": 444,
        "f": 500, "g": 526, "h": 552, "i": 578, "j": 604,
        "R+": 650, "R-": 672,
    },
    "B": {
        "L+": 746, "L-": 768,
        "a": 814, "b": 840, "c": 866, "d": 892, "e": 918,
        "f": 974, "g": 1000, "h": 1026, "i": 1052, "j": 1078,
        "R+": 1124, "R-": 1146,
    },
}

LCD_ROWS = {"gnd": 4, "3v3": 5, "sck": 6, "mosi": 7, "rst": 8, "dc": 9, "cs": 10, "bl": 11}


def ry(row: int) -> int:
    return ROW_Y0 + ROW_DY * (row - 1)


def hx(board: str, col: str) -> int:
    return COL_X[board][col]


@dataclass
class BreadboardSpec:
    out: str
    board: gw.Board
    mcu_left_col: str     # e.g. "b"
    mcu_right_col: str    # "f" (0.6"), "g" (0.7"), "h" (0.8")
    mcu_right_tap: str    # column just right of mcu_right_col for LCD jumpers ("g", "h", "i")
    enc1_row0: int        # top row of Enc 1 (5 rows: GND, +, SW, DT, CLK) on Board A h
    enc2_row0: int        # top row of Enc 2 (5 rows: GND, +, SW, DT, CLK) on Board B c
    uart_row0: int | None  # top row of USB-TTL (3 rows: TXD, RXD, GND) on Board A d, or None
    bridge_gnd_row: int   # open row for A:R- -> B:L- -> B:R-
    bridge_3v3_row: int   # open row for A:R+ -> B:L+ -> B:R+
    gutter_note: str
    short_name: str
    placement_desc: str
    tip_note: str


def _specs() -> list[BreadboardSpec]:
    return [
        BreadboardSpec(
            out="breadboard_stm32g474ce_weact.svg",
            board=gw.weact_g474(),
            mcu_left_col="b",
            mcu_right_col="f",
            mcu_right_tap="g",
            enc1_row0=25,
            enc2_row0=25,
            uart_row0=27,
            bridge_gnd_row=21,
            bridge_3v3_row=22,
            gutter_note="(UART + PB3–PB7, PB9)",
            short_name="WeAct G474 (USB-C top)",
            placement_desc="A:b1–b24 & f1–f24",
            tip_note="PB9 replaces PB8 (BOOT0) on G474 Long.",
        ),
        BreadboardSpec(
            out="breadboard_rp2350_pico2.svg",
            board=gw.pico2(),
            mcu_left_col="b",
            mcu_right_col="g",
            mcu_right_tap="h",
            enc1_row0=23,
            enc2_row0=23,
            uart_row0=28,
            bridge_gnd_row=18,
            bridge_3v3_row=19,
            gutter_note="(UART0 + GP10–GP15)",
            short_name="Pico 2 (micro-USB top)",
            placement_desc="A:b1–b20 & g1–g20 (0.7\")",
            tip_note="Same wiring for Pico 2 ARM & RISC-V.",
        ),
        BreadboardSpec(
            out="breadboard_esp32p4_pico.svg",
            board=gw.esp32p4_pico(),
            mcu_left_col="b",
            mcu_right_col="g",
            mcu_right_tap="h",
            enc1_row0=23,
            enc2_row0=23,
            uart_row0=None,
            bridge_gnd_row=18,
            bridge_3v3_row=19,
            gutter_note="(Encoders GPIO6, 14–18)",
            short_name="ESP32-P4-Pico (USB-C)",
            placement_desc="A:b1–b20 & g1–g20 (0.7\")",
            tip_note="UART0 is onboard top USB-C; deck link is bottom USB-HS.",
        ),
        BreadboardSpec(
            out="breadboard_esp32s3_feather.svg",
            board=gw.esp32s3_feather(),
            mcu_left_col="b",
            mcu_right_col="h",
            mcu_right_tap="i",
            enc1_row0=23,
            enc2_row0=23,
            uart_row0=28,
            bridge_gnd_row=18,
            bridge_3v3_row=19,
            gutter_note="(UART0 + A0–A5)",
            short_name="S3 Feather (USB-C top)",
            placement_desc="A:b1–b16 & h5–h16 (0.8\")",
            tip_note="3V & GND tap from left header rows 2 & 4.",
        ),
    ]


def _draw_breadboard(bid: str, title: str) -> list[str]:
    x0 = BOARD_X0[bid]
    c = COL_X[bid]
    o: list[str] = []
    o.append(f'  <g id="breadboard-{bid}">')
    o.append(f'    <rect x="{x0}" y="120" width="452" height="939" rx="10" fill="#18202b" stroke="#364152" stroke-width="2"/>')
    o.append(f'    <text x="{x0 + 226}" y="110" text-anchor="middle" class="bb-title">{title}</text>')
    # Power rail strips
    for rx in (x0 + 8, x0 + 386):
        o.append(f'    <rect x="{rx}" y="128" width="58" height="923" rx="5" fill="#141b24" stroke="#283241" stroke-width="1"/>')
    for sym_x, line_x, col, sym in (
        (c["L+"], x0 + 16, "#ef4444", "+"),
        (c["L-"], x0 + 58, "#60a5fa", "−"),
        (c["R+"], x0 + 394, "#ef4444", "+"),
        (c["R-"], x0 + 436, "#60a5fa", "−"),
    ):
        o.append(f'    <line x1="{line_x}" y1="160" x2="{line_x}" y2="1025" stroke="{col}" stroke-width="2" stroke-opacity="0.7"/>')
        o.append(f'    <text x="{sym_x}" y="144" text-anchor="middle" class="rail-sym" fill="{col}">{sym}</text>')
        o.append(f'    <text x="{sym_x}" y="1047" text-anchor="middle" class="rail-sym" fill="{col}">{sym}</text>')
    o.append(f'    <text x="{(c["L+"] + c["L-"]) // 2}" y="157" text-anchor="middle" class="rail-mini">3V3 GND</text>')
    o.append(f'    <text x="{(c["R+"] + c["R-"]) // 2}" y="157" text-anchor="middle" class="rail-mini">3V3 GND</text>')
    # Center trough
    o.append(f'    <rect x="{x0 + 214}" y="128" width="24" height="923" rx="3" fill="#0d1219" stroke="#26303e" stroke-width="1"/>')
    for col_name in ("a", "b", "c", "d", "e", "f", "g", "h", "i", "j"):
        cx = c[col_name]
        o.append(f'    <text x="{cx}" y="150" text-anchor="middle" class="col-lbl">{col_name}</text>')
        o.append(f'    <text x="{cx}" y="1043" text-anchor="middle" class="col-lbl">{col_name}</text>')
    for r in range(1, 31):
        y = ry(r)
        o.append(f'    <line x1="{c["a"]}" y1="{y}" x2="{c["e"]}" y2="{y}" stroke="#263244" stroke-width="1.2" stroke-opacity="0.55"/>')
        o.append(f'    <line x1="{c["f"]}" y1="{y}" x2="{c["j"]}" y2="{y}" stroke="#263244" stroke-width="1.2" stroke-opacity="0.55"/>')
        lbl_cls = "row-lbl-hi" if r in (1, 5, 10, 15, 20, 25, 30) else "row-lbl"
        for lx in (x0 + 74, x0 + 226, x0 + 378):
            o.append(f'    <text x="{lx}" y="{y + 3.5}" text-anchor="middle" class="{lbl_cls}">{r}</text>')
        for col_name in ("a", "b", "c", "d", "e", "f", "g", "h", "i", "j"):
            cx = c[col_name]
            o.append(f'    <rect x="{cx - 4}" y="{y - 4}" width="8" height="8" rx="1.5" fill="#0b0f14" stroke="#364354" stroke-width="1"/>')
        for rail_name in ("L+", "L-", "R+", "R-"):
            rx = c[rail_name]
            o.append(f'    <rect x="{rx - 3.5}" y="{y - 3.5}" width="7" height="7" rx="1.5" fill="#0b0f14" stroke="#3a4658" stroke-width="1"/>')
    o.append("  </g>")
    return o


def _short_pin_label(p: gw.Pin) -> str:
    """Compact pin label that fits inside a breadboard MCU silhouette."""
    toks = p.label.split()
    if p.net in ("mosi", "sck", "rst", "dc", "cs", "bl"):
        return p.label[:11]
    if p.net in ("e1a", "e1b", "e1sw", "e2a", "e2b", "e2sw", "tx", "rx"):
        return toks[0][:7]
    if p.led:
        return f"LED {toks[0][:6]}"
    return toks[0][:6]


def _pin_color(p: gw.Pin) -> str:
    if p.net:
        return gw.NETS[p.net][0]
    return gw.LED_BLUE if p.led else "#475569"


def _seg_crossings(h: tuple[str, float, float, float, float], verts: list[tuple[str, float, float, float, float]]) -> list[float]:
    net, x1, y, x2, _ = h
    lo, hi = sorted((x1, x2))
    return sorted(
        vx for vnet, vx, vy1, _, vy2 in verts
        if vnet != net and lo < vx < hi and min(vy1, vy2) < y < max(vy1, vy2)
    )


def _draw_wires(segs: list[tuple[str, float, float, float, float]], jump_bg: str = "#181f29") -> list[str]:
    verts = [s for s in segs if s[1] == s[3]]
    horiz = [s for s in segs if s[2] == s[4]]
    o: list[str] = []
    for net, x1, y1, x2, y2 in verts:
        col, width, dashed = gw.NETS[net]
        dash = ' stroke-dasharray="6 3"' if dashed else ""
        o.append(f'  <path d="M {x1:g} {y1:g} L {x2:g} {y2:g}" class="wire" stroke="{col}" stroke-width="{width:.1f}"{dash}/>')
    for s in horiz:
        net, x1, y, x2, _ = s
        col, width, dashed = gw.NETS[net]
        dash = ' stroke-dasharray="6 3"' if dashed else ""
        xs = _seg_crossings(s, verts)
        a, b = sorted((x1, x2)) if xs else (x1, x2)
        d = f"M {a:g} {y:g}"
        for x in xs:
            o.append(f'  <path d="M {x - 7.5:g} {y:g} L {x - 5.5:g} {y:g} A 5.5 5.5 0 0 1 {x + 5.5:g} {y:g} L {x + 7.5:g} {y:g}" fill="none" stroke="{jump_bg}" stroke-width="{width + 4.2:.1f}" stroke-linecap="round"/>')
            d += f" L {x - 5.5:g} {y:g} A 5.5 5.5 0 0 1 {x + 5.5:g} {y:g}"
        o.append(f'  <path d="{d} L {b:g} {y:g}" class="wire" stroke="{col}" stroke-width="{width:.1f}"{dash}/>')
    return o


def render_breadboard(spec: BreadboardSpec) -> str:
    b = spec.board
    left_rows = {p.net: i + 1 for i, p in enumerate(b.left) if p and p.net}
    right_rows = {p.net: i + 1 for i, p in enumerate(b.right) if p and p.net}
    n_rows = max(len(b.left), len(b.right))

    # Build under-LCD jumpers (drawn before the LCD card sits over them)
    under_segs: list[tuple[str, float, float, float, float]] = []
    under_dots: list[tuple[str, float, float]] = []
    tap_x = hx("A", spec.mcu_right_tap)
    bf_x = hx("B", "f")
    bi_x = hx("B", "i")

    # Right-side power (if on right header)
    if "gnd" in right_rows:
        r = right_rows["gnd"]
        under_segs.append(("gnd", tap_x, ry(r), hx("A", "R-"), ry(r)))
        under_dots += [("gnd", tap_x, ry(r)), ("gnd", hx("A", "R-"), ry(r))]
    if "3v3" in right_rows:
        r = right_rows["3v3"]
        under_segs.append(("3v3", tap_x, ry(r), hx("A", "R+"), ry(r)))
        under_dots += [("3v3", tap_x, ry(r)), ("3v3", hx("A", "R+"), ry(r))]

    # LCD power under LCD card (B:i4 -> B:R-4, B:i5 -> B:R+5)
    under_segs.append(("gnd", bi_x, ry(4), hx("B", "R-"), ry(4)))
    under_segs.append(("3v3", bi_x, ry(5), hx("B", "R+"), ry(5)))
    under_dots += [("gnd", bi_x, ry(4)), ("gnd", hx("B", "R-"), ry(4)), ("3v3", bi_x, ry(5)), ("3v3", hx("B", "R+"), ry(5))]

    # 6 LCD signal jumpers from A:<tap><mcu_row> -> B:f<lcd_row> routed cleanly through the gap (x=698..720 + B:a..e)
    lcd_ordered = sorted(gw.LCD_NETS, key=lambda net: right_rows[net])
    lane_x0 = 782  # neatly between Board B left rail (768) and col a (814) -> actually use B:b..e under LCD (x=828..908)
    for rank, net in enumerate(lcd_ordered):
        y1 = ry(right_rows[net])
        y2 = ry(LCD_ROWS[net])
        lx = 830 + 16 * rank
        under_segs += [
            (net, tap_x, y1, lx, y1),
            (net, lx, min(y1, y2), lx, max(y1, y2)),
            (net, lx, y2, bf_x, y2),
        ]
        under_dots += [(net, tap_x, y1), (net, bf_x, y2)]

    # Exposed jumpers (drawn above components)
    exp_segs: list[tuple[str, float, float, float, float]] = []
    exp_dots: list[tuple[str, float, float]] = []

    # Left-side power if on left header (e.g. Feather: 3V at row 2, GND at row 4)
    if "gnd" in left_rows:
        r = left_rows["gnd"]
        exp_segs.append(("gnd", hx("A", "L-"), ry(r), hx("A", "a"), ry(r)))
        exp_dots += [("gnd", hx("A", "L-"), ry(r)), ("gnd", hx("A", "a"), ry(r))]
        # Bridge A:L- -> A:R- on bridge_gnd_row
        bg = spec.bridge_gnd_row
        exp_segs.append(("gnd", hx("A", "L-"), ry(bg), hx("A", "R-"), ry(bg)))
        exp_dots += [("gnd", hx("A", "L-"), ry(bg)), ("gnd", hx("A", "R-"), ry(bg))]
    if "3v3" in left_rows:
        r = left_rows["3v3"]
        exp_segs.append(("3v3", hx("A", "L+"), ry(r), hx("A", "a"), ry(r)))
        exp_dots += [("3v3", hx("A", "L+"), ry(r)), ("3v3", hx("A", "a"), ry(r))]
        bv = spec.bridge_3v3_row
        exp_segs.append(("3v3", hx("A", "L+"), ry(bv), hx("A", "R+"), ry(bv)))
        exp_dots += [("3v3", hx("A", "L+"), ry(bv)), ("3v3", hx("A", "R+"), ry(bv))]

    # Also bridge A:L- <-> A:R- on open row if GND is on right header and UART needs A:L-
    bg, bv = spec.bridge_gnd_row, spec.bridge_3v3_row
    if "gnd" in right_rows and spec.uart_row0 is not None:
        exp_segs.append(("gnd", hx("A", "L-"), ry(bg), hx("A", "R-"), ry(bg)))
        exp_dots += [("gnd", hx("A", "L-"), ry(bg)), ("gnd", hx("A", "R-"), ry(bg))]
    # Power rail bridges across A:R -> B:L -> B:R
    exp_segs += [
        ("gnd", hx("A", "R-"), ry(bg), hx("B", "L-"), ry(bg)),
        ("gnd", hx("B", "L-"), ry(bg), hx("B", "R-"), ry(bg)),
        ("3v3", hx("A", "R+"), ry(bv), hx("B", "L+"), ry(bv)),
        ("3v3", hx("B", "L+"), ry(bv), hx("B", "R+"), ry(bv)),
    ]
    exp_dots += [
        ("gnd", hx("A", "R-"), ry(bg)), ("gnd", hx("B", "L-"), ry(bg)), ("gnd", hx("B", "R-"), ry(bg)),
        ("3v3", hx("A", "R+"), ry(bv)), ("3v3", hx("B", "L+"), ry(bv)), ("3v3", hx("B", "R+"), ry(bv)),
    ]

    # Enc 1 power routed clear of Enc 1's body: up to open rows above Enc 1 (when space allows),
    # or up-and-over along g/f to row 30 on 24-row boards.
    e1r, e2r = spec.enc1_row0, spec.enc2_row0
    if e1r >= 25:
        e1_g_rail, e1_v_rail = 30, 30
        exp_segs += [
            ("gnd", hx("A", "g"), ry(e1r), hx("A", "g"), ry(30)),
            ("gnd", hx("A", "g"), ry(30), hx("A", "R-"), ry(30)),
            ("3v3", hx("A", "f"), ry(e1r + 1), hx("A", "f"), ry(30)),
            ("3v3", hx("A", "f"), ry(30), hx("A", "R+"), ry(30)),
        ]
        exp_dots += [
            ("gnd", hx("A", "g"), ry(e1r)), ("gnd", hx("A", "R-"), ry(30)),
            ("3v3", hx("A", "f"), ry(e1r + 1)), ("3v3", hx("A", "R+"), ry(30)),
        ]
    else:
        e1_g_rail, e1_v_rail = e1r - 2, e1r - 1
        exp_segs += [
            ("gnd", hx("A", "g"), ry(e1_g_rail), hx("A", "g"), ry(e1r)),
            ("gnd", hx("A", "g"), ry(e1_g_rail), hx("A", "R-"), ry(e1_g_rail)),
            ("3v3", hx("A", "f"), ry(e1_v_rail), hx("A", "f"), ry(e1r + 1)),
            ("3v3", hx("A", "f"), ry(e1_v_rail), hx("A", "R+"), ry(e1_v_rail)),
        ]
        exp_dots += [
            ("gnd", hx("A", "g"), ry(e1r)), ("gnd", hx("A", "R-"), ry(e1_g_rail)),
            ("3v3", hx("A", "f"), ry(e1r + 1)), ("3v3", hx("A", "R+"), ry(e1_v_rail)),
        ]

    # Enc 2 power: B:b<e2r> -> B:L-<e2r-2>, B:a<e2r+1> -> B:L+<e2r-1>
    e2_g_rail, e2_v_rail = e2r - 2, e2r - 1
    exp_segs += [
        ("gnd", hx("B", "b"), ry(e2_g_rail), hx("B", "b"), ry(e2r)),
        ("gnd", hx("B", "L-"), ry(e2_g_rail), hx("B", "b"), ry(e2_g_rail)),
        ("3v3", hx("B", "a"), ry(e2_v_rail), hx("B", "a"), ry(e2r + 1)),
        ("3v3", hx("B", "L+"), ry(e2_v_rail), hx("B", "a"), ry(e2_v_rail)),
    ]
    exp_dots += [
        ("gnd", hx("B", "L-"), ry(e2_g_rail)), ("gnd", hx("B", "b"), ry(e2r)),
        ("3v3", hx("B", "L+"), ry(e2_v_rail)), ("3v3", hx("B", "a"), ry(e2r + 1)),
    ]

    # Enc 1 signal jumpers through left gutter: E1_SW (row+2), E1_DT (row+3), E1_CLK (row+4)
    enc1_targets = [("e1sw", e1r + 2, 206), ("e1b", e1r + 3, 186), ("e1a", e1r + 4, 166)]
    for net, dst_row, gx in enc1_targets:
        y1, y2 = ry(left_rows[net]), ry(dst_row)
        exp_segs += [
            (net, gx, y1, hx("A", "a"), y1),
            (net, gx, min(y1, y2), gx, max(y1, y2)),
            (net, gx, y2, hx("A", "g"), y2),
        ]
        exp_dots += [(net, hx("A", "a"), y1), (net, hx("A", "g"), y2)]

    # Enc 2 signal jumpers through left gutter and under Board A bottom: E2_B (row+3), E2_A (row+4), E2_SW (row+2)
    enc2_targets = [
        ("e2b", e2r + 3, "a", 146, 1072, 798),
        ("e2a", e2r + 4, "a", 126, 1092, 814),
        ("e2sw", e2r + 2, "b", 106, 1112, 840),
    ]
    for net, dst_row, dst_col, gx, bus_y, drop_x in enc2_targets:
        y1, y2 = ry(left_rows[net]), ry(dst_row)
        exp_segs += [
            (net, gx, y1, hx("A", "a"), y1),
            (net, gx, y1, gx, bus_y),
            (net, gx, bus_y, drop_x, bus_y),
            (net, drop_x, y2, drop_x, bus_y),
        ]
        if drop_x != hx("B", dst_col):
            exp_segs.append((net, drop_x, y2, hx("B", dst_col), y2))
        exp_dots += [(net, hx("A", "a"), y1), (net, hx("B", dst_col), y2)]

    # USB-TTL jumpers (when external)
    if spec.uart_row0 is not None:
        ur = spec.uart_row0
        for net, dst_row, gx in (("rx", ur, 84), ("tx", ur + 1, 62)):
            y1, y2 = ry(left_rows[net]), ry(dst_row)
            exp_segs += [
                (net, gx, y1, hx("A", "a"), y1),
                (net, gx, min(y1, y2), gx, max(y1, y2)),
                (net, gx, y2, hx("A", "c"), y2),
            ]
            exp_dots += [(net, hx("A", "a"), y1), (net, hx("A", "c"), y2)]
        exp_segs.append(("gnd", hx("A", "L-"), ry(ur + 2), hx("A", "a"), ry(ur + 2)))
        exp_dots += [("gnd", hx("A", "L-"), ry(ur + 2)), ("gnd", hx("A", "a"), ry(ur + 2))]

    o: list[str] = []
    add = o.append
    add(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}" role="img" aria-label="{b.name} Dual 30-Row Breadboard Wiring Layout">')
    add("  <defs>\n    <style>")
    add(f"      .bg {{ fill: {BG}; }}")
    add(f"      .title {{ font-family: {SANS}; font-size: 22px; font-weight: 700; fill: #f0f6fc; }}")
    add(f"      .subtitle {{ font-family: {SANS}; font-size: 13px; fill: #8b949e; }}")
    add(f"      .bb-title {{ font-family: {SANS}; font-size: 12px; font-weight: 700; fill: #cbd5e1; }}")
    add(f"      .mod-title {{ font-family: {SANS}; font-size: 13.5px; font-weight: 700; fill: #f0f6fc; }}")
    add(f"      .mod-sub {{ font-family: {MONO}; font-size: 10px; fill: #8b949e; }}")
    add(f"      .col-lbl {{ font-family: {MONO}; font-size: 11px; font-weight: 700; fill: #94a3b8; }}")
    add(f"      .row-lbl {{ font-family: {MONO}; font-size: 9px; fill: #64748b; }}")
    add(f"      .row-lbl-hi {{ font-family: {MONO}; font-size: 9.5px; font-weight: 700; fill: #cbd5e1; }}")
    add(f"      .rail-sym {{ font-family: {MONO}; font-size: 14px; font-weight: 700; }}")
    add(f"      .rail-mini {{ font-family: {MONO}; font-size: 7.5px; font-weight: 700; fill: #64748b; }}")
    add(f"      .ic-pin {{ font-family: {MONO}; font-size: 8.4px; font-weight: 700; fill: #f0f6fc; }}")
    add(f"      .ic-dim {{ font-family: {MONO}; font-size: 8px; fill: #64748b; }}")
    add(f"      .tbl-sec {{ font-family: {SANS}; font-size: 10.5px; font-weight: 700; fill: #58a6ff; letter-spacing: 0.4px; }}")
    add(f"      .tbl-name {{ font-family: {SANS}; font-size: 10.8px; fill: #e6edf3; }}")
    add(f"      .tbl-hole {{ font-family: {MONO}; font-size: 10px; font-weight: 600; fill: #93c5fd; }}")
    add("      .wire { fill: none; stroke-linecap: round; stroke-linejoin: round; }")
    add("    </style>")
    add('    <pattern id="smallGrid" width="20" height="20" patternUnits="userSpaceOnUse">')
    add('      <path d="M 20 0 L 0 0 0 20" fill="none" stroke="#141921" stroke-width="1"/>')
    add("    </pattern>\n  </defs>\n")
    add(f'  <rect width="{W}" height="{H}" class="bg" rx="12"/>')
    add(f'  <rect width="{W}" height="{H}" fill="url(#smallGrid)" rx="12"/>\n')

    add(f'  <text x="36" y="42" class="title">VMX Deck — {b.name} Dual 30-Row Breadboard Layout</text>')
    add(f'  <text x="36" y="64" class="subtitle">Two side-by-side 400-tie-point breadboards (Rows 1–30, a–e &amp; f–j, dual 3.3 V / GND rails) · Matched to physical {b.name}, GMT020-02, and dual HW-040 placement</text>')
    add('  <line x1="36" y1="80" x2="1564" y2="80" stroke="#30363d" stroke-width="1"/>\n')

    # Left gutter box (label tucked above row 1 so top UART jumpers never cross it)
    add('  <rect x="44" y="120" width="178" height="1008" rx="8" fill="#388bfd" fill-opacity="0.03" stroke="#30363d" stroke-dasharray="4 4"/>')
    add('  <text x="133" y="138" text-anchor="middle" class="mod-sub">Left Jumper Gutter</text>')
    add(f'  <text x="133" y="152" text-anchor="middle" class="mod-sub">{xml_escape(spec.gutter_note)}</text>\n')

    o += _draw_breadboard("A", "Breadboard A (Left) — 30 Rows · a–e | f–j · Dual 3.3V/GND Rails")
    o += _draw_breadboard("B", "Breadboard B (Right) — 30 Rows · a–e | f–j · Dual 3.3V/GND Rails")

    # Under-LCD jumpers
    add("\n  <!-- Flat under-LCD jumpers (seat before pressing GMT020-02 down) -->")
    o += _draw_wires(under_segs)
    for net, dx, dy in under_dots:
        add(f'  <circle cx="{dx:g}" cy="{dy:g}" r="4.4" fill="{gw.NETS[net][0]}" stroke="#0b0f14" stroke-width="1.4"/>')

    # Component 1: GMT020-02 LCD on Board B (j4..j11, extending left over Board B)
    add('\n  <!-- Component 1: GMT020-02 2.0" IPS LCD (B:j4..j11) -->')
    add('  <g id="comp-lcd">')
    add('    <rect x="786" y="218" width="308" height="310" rx="10" fill="#131d2a" fill-opacity="0.90" stroke="#38bdf8" stroke-width="2"/>')
    add('    <rect x="802" y="236" width="222" height="274" rx="6" fill="#090d13" stroke="#30363d" stroke-width="1.5"/>')
    add('    <rect x="812" y="246" width="202" height="22" rx="3" fill="#16213e"/>')
    add('    <text x="820" y="261" font-family="ui-monospace, monospace" font-size="10.5" font-weight="700" fill="#38bdf8">VMX DECK</text>')
    add('    <rect x="962" y="249" width="46" height="16" rx="3" fill="#065f46"/>')
    add('    <text x="985" y="260" text-anchor="middle" font-family="ui-monospace, monospace" font-size="8.5" font-weight="700" fill="#6ee7b7">SYNC</text>')
    add('    <text x="913" y="378" text-anchor="middle" font-family="-apple-system, sans-serif" font-size="12" font-weight="700" fill="#cbd5e1">GMT020-02</text>')
    add('    <text x="913" y="396" text-anchor="middle" class="mod-sub">2.0" ST7789VW IPS</text>')
    add('    <text x="913" y="412" text-anchor="middle" class="mod-sub">320×240 Landscape</text>')
    lcd_short = {"gnd": "GND", "3v3": "VCC", "sck": "SCL", "mosi": "SDA", "rst": "RST", "dc": "DC", "cs": "CS", "bl": "BL"}
    for net, r in LCD_ROWS.items():
        y = ry(r)
        add(f'    <circle cx="{hx("B", "j")}" cy="{y}" r="4.2" fill="{gw.NETS[net][0]}" stroke="#0b0f14" stroke-width="1.3"/>')
        add(f'    <text x="{hx("B", "j") - 8}" y="{y + 3.2}" text-anchor="end" class="ic-pin">{lcd_short[net]}</text>')
    add("  </g>")

    # Component 2: MCU Board straddling Board A center trough
    xl = hx("A", spec.mcu_left_col)
    xr = hx("A", spec.mcu_right_col)
    bx0, bw = xl - 10, (xr - xl) + 20
    by0, bh = ry(1) - 14, ry(n_rows) - ry(1) + 28
    cx = (xl + xr) // 2
    add(f'\n  <!-- Component 2: {b.name} ({spec.placement_desc}) -->')
    add('  <g id="comp-mcu">')
    add(f'    <rect x="{bx0}" y="{by0}" width="{bw}" height="{bh}" rx="8" fill="#111924" fill-opacity="0.94" stroke="#388bfd" stroke-width="2"/>')
    add(f'    <rect x="{cx - 26}" y="{by0 - 12}" width="52" height="18" rx="4" fill="#30363d" stroke="#8b949e" stroke-width="1.4"/>')
    usb_short = b.usb.split()[0]
    add(f'    <text x="{cx}" y="{by0}" text-anchor="middle" font-family="ui-monospace, monospace" font-size="8" font-weight="700" fill="#e6edf3">{xml_escape(usb_short)}</text>')
    add(f'    <text x="{cx}" y="{by0 + bh - 12}" text-anchor="middle" font-family="-apple-system, sans-serif" font-size="9.5" font-weight="700" fill="#58a6ff">{xml_escape(b.chip[0])}</text>')
    for i, p in enumerate(b.left):
        if p is None:
            continue
        y = ry(i + 1)
        cls = "ic-pin" if (p.net or p.led) else "ic-dim"
        add(f'    <circle cx="{xl}" cy="{y}" r="4.2" fill="{_pin_color(p)}" stroke="#0b0f14" stroke-width="1.3"/>')
        add(f'    <text x="{xl + 7}" y="{y + 3.2}" class="{cls}">{_short_pin_label(p)}</text>')
    for i, p in enumerate(b.right):
        if p is None:
            continue
        y = ry(i + 1)
        cls = "ic-pin" if (p.net or p.led) else "ic-dim"
        add(f'    <circle cx="{xr}" cy="{y}" r="4.2" fill="{_pin_color(p)}" stroke="#0b0f14" stroke-width="1.3"/>')
        add(f'    <text x="{xr - 7}" y="{y + 3.2}" text-anchor="end" class="{cls}">{_short_pin_label(p)}</text>')
    add("  </g>")

    # Component 3: Encoder 1 HW-040 (Board A h<e1r..e1r+4>)
    e1y0 = ry(e1r) - 21
    add(f'\n  <!-- Component 3: Encoder 1 HW-040 (Board A h{e1r}..h{e1r + 4}) -->')
    add('  <g id="comp-enc1">')
    add(f'    <rect x="543" y="{e1y0}" width="210" height="151" rx="8" fill="#131d2a" fill-opacity="0.93" stroke="#22c55e" stroke-width="2"/>')
    add(f'    <text x="658" y="{e1y0 + 15}" text-anchor="middle" font-family="-apple-system, sans-serif" font-size="10.5" font-weight="700" fill="#f0f6fc">Enc 1 (Sel/Mode)</text>')
    add(f'    <circle cx="654" cy="{e1y0 + 83}" r="34" fill="#1f2937" stroke="#22c55e" stroke-width="2.2"/>')
    add(f'    <circle cx="654" cy="{e1y0 + 83}" r="22" fill="#0f172a" stroke="#475569" stroke-width="1.5"/>')
    add(f'    <line x1="654" y1="{e1y0 + 83}" x2="654" y2="{e1y0 + 64}" stroke="#22c55e" stroke-width="2.8" stroke-linecap="round"/>')
    for idx, (net, lbl) in enumerate((("gnd", "GND"), ("3v3", "+"), ("e1sw", "SW"), ("e1b", "DT"), ("e1a", "CLK"))):
        y = ry(e1r + idx)
        add(f'    <circle cx="{hx("A", "h")}" cy="{y}" r="4.2" fill="{gw.NETS[net][0]}" stroke="#0b0f14" stroke-width="1.3"/>')
        add(f'    <text x="{hx("A", "h") + 7}" y="{y + 3.2}" class="ic-pin">{lbl}</text>')
    add("  </g>")

    # Component 4: Encoder 2 HW-040 (Board B c<e2r..e2r+4>)
    e2y0 = ry(e2r) - 21
    add(f'\n  <!-- Component 4: Encoder 2 HW-040 (Board B c{e2r}..c{e2r + 4}) -->')
    add('  <g id="comp-enc2">')
    add(f'    <rect x="857" y="{e2y0}" width="211" height="151" rx="8" fill="#131d2a" fill-opacity="0.93" stroke="#3b82f6" stroke-width="2"/>')
    add(f'    <text x="974" y="{e2y0 + 15}" text-anchor="middle" font-family="-apple-system, sans-serif" font-size="10.5" font-weight="700" fill="#f0f6fc">Enc 2 (Vol/Mute)</text>')
    add(f'    <circle cx="1008" cy="{e2y0 + 83}" r="34" fill="#1f2937" stroke="#3b82f6" stroke-width="2.2"/>')
    add(f'    <circle cx="1008" cy="{e2y0 + 83}" r="22" fill="#0f172a" stroke="#475569" stroke-width="1.5"/>')
    add(f'    <line x1="1008" y1="{e2y0 + 83}" x2="1023" y2="{e2y0 + 71}" stroke="#3b82f6" stroke-width="2.8" stroke-linecap="round"/>')
    for idx, (net, lbl) in enumerate((("gnd", "GND"), ("3v3", "+"), ("e2sw", "SW"), ("e2b", "DT"), ("e2a", "CLK"))):
        y = ry(e2r + idx)
        add(f'    <circle cx="{hx("B", "c")}" cy="{y}" r="4.2" fill="{gw.NETS[net][0]}" stroke="#0b0f14" stroke-width="1.3"/>')
        add(f'    <text x="{hx("B", "c") + 7}" y="{y + 3.2}" class="ic-pin">{lbl}</text>')
    add("  </g>")

    # Component 5: USB-TTL Serial Adapter (or onboard UART note)
    if spec.uart_row0 is not None:
        ur = spec.uart_row0
        uy0 = ry(ur) - 10
        add(f'\n  <!-- Component 5: USB-TTL Serial Adapter (Board A d{ur}..d{ur + 2}) -->')
        add('  <g id="comp-uart">')
        add(f'    <rect x="408" y="{uy0}" width="50" height="80" rx="6" fill="#161d29" fill-opacity="0.96" stroke="#fbbf24" stroke-width="1.6"/>')
        for idx, (net, lbl) in enumerate((("rx", "TXD"), ("tx", "RXD"), ("gnd", "GND"))):
            y = ry(ur + idx)
            add(f'    <circle cx="{hx("A", "d")}" cy="{y}" r="4.2" fill="{gw.NETS[net][0]}" stroke="#0b0f14" stroke-width="1.3"/>')
            add(f'    <text x="{hx("A", "d") + 7}" y="{y + 3.2}" class="ic-pin">{lbl}</text>')
        add(f'    <text x="433" y="{uy0 - 5}" text-anchor="middle" font-family="-apple-system, sans-serif" font-size="9.5" font-weight="700" fill="#fbbf24">USB-TTL</text>')
        add("  </g>")

    # Exposed jumpers
    add("\n  <!-- Exposed Jumpers -->")
    o += _draw_wires(exp_segs)
    for net, dx, dy in exp_dots:
        add(f'  <circle cx="{dx:g}" cy="{dy:g}" r="4.6" fill="{gw.NETS[net][0]}" stroke="#0b0f14" stroke-width="1.5"/>')

    # Right-hand Hole-by-Hole Bench Wiring Reference Table
    p = b.pins
    tap = spec.mcu_right_tap
    add('\n  <!-- ======================== RIGHT-HAND WIRING TABLE ==================== -->')
    add('  <rect x="1204" y="120" width="360" height="939" rx="10" fill="#161b22" stroke="#30363d" stroke-width="1.5"/>')
    add(f'  <text x="1220" y="146" class="mod-title">Bench Wiring Table ({b.name})</text>')
    add('  <text x="1220" y="163" class="mod-sub">Board A = Left 30-row · Board B = Right 30-row</text>')
    add('  <line x1="1218" y1="174" x2="1550" y2="174" stroke="#262c36" stroke-width="1"/>')

    y = 193
    add(f'  <text x="1220" y="{y}" class="tbl-sec">1. COMPONENT PLACEMENT</text>')
    y += 17
    placements = [
        (spec.short_name, spec.placement_desc),
        ("GMT020-02 LCD (8-pin)", "B:j4–j11 (header right)"),
        ("Encoder 1 (HW-040)", f"A:h{e1r}–h{e1r + 4} (f–g open)"),
        ("Encoder 2 (HW-040)", f"B:c{e2r}–c{e2r + 4} (a–b open)"),
    ]
    if spec.uart_row0 is not None:
        placements.append(("USB-TTL Adapter", f"A:d{spec.uart_row0}–d{spec.uart_row0 + 2} (a–c open)"))
    else:
        placements.append(("Debug UART0 (CH343P)", "Onboard top USB-C"))
    for name, hole in placements:
        add(f'  <text x="1220" y="{y}" class="tbl-name">{xml_escape(name)}</text>')
        add(f'  <text x="1550" y="{y}" text-anchor="end" class="tbl-hole">{xml_escape(hole)}</text>')
        y += 18

    y += 7
    add(f'  <text x="1220" y="{y}" class="tbl-sec">2. POWER RAILS &amp; BRIDGES</text>')
    y += 17
    power_rows: list[tuple[str, str, str]] = []
    if "gnd" in right_rows:
        power_rows.append(("gnd", "MCU GND", f"A:{tap}{right_rows['gnd']} → A:R-{right_rows['gnd']}"))
    else:
        power_rows.append(("gnd", "MCU GND (Left)", f"A:a{left_rows['gnd']} → A:L-{left_rows['gnd']}"))
    if "3v3" in right_rows:
        power_rows.append(("3v3", "MCU 3V3", f"A:{tap}{right_rows['3v3']} → A:R+{right_rows['3v3']}"))
    else:
        power_rows.append(("3v3", "MCU 3V (Left)", f"A:a{left_rows['3v3']} → A:L+{left_rows['3v3']}"))
    g_bridge = f"A:L-{bg} → A:R-{bg} → B:L-{bg} → B:R-{bg}" if ("gnd" in left_rows or spec.uart_row0 is not None) else f"A:R-{bg} → B:L-{bg} → B:R-{bg}"
    v_bridge = f"A:L+{bv} → A:R+{bv} → B:L+{bv} → B:R+{bv}" if "3v3" in left_rows else f"A:R+{bv} → B:L+{bv} → B:R+{bv}"
    power_rows += [
        ("gnd", "Bridge GND", g_bridge),
        ("3v3", "Bridge 3V3", v_bridge),
        ("gnd", "LCD GND / VCC", "B:i4→R-4 · B:i5→R+5"),
        ("3v3", "Enc 1 GND / +3V3*", f"A:g{e1r}→R-{e1_g_rail} · A:f{e1r + 1}→R+{e1_v_rail}"),
        ("3v3", "Enc 2 GND / +3V3*", f"B:b{e2r}→L-{e2_g_rail} · B:a{e2r + 1}→L+{e2_v_rail}"),
    ]
    if spec.uart_row0 is not None:
        power_rows.append(("gnd", "USB-TTL GND", f"A:a{spec.uart_row0 + 2} → A:L-{spec.uart_row0 + 2}"))
    for net, name, hole in power_rows:
        add(f'  <line x1="1220" y1="{y - 4}" x2="1238" y2="{y - 4}" class="wire" stroke="{gw.NETS[net][0]}" stroke-width="3"/>')
        add(f'  <text x="1246" y="{y}" class="tbl-name">{xml_escape(name)}</text>')
        add(f'  <text x="1550" y="{y}" text-anchor="end" class="tbl-hole">{xml_escape(hole)}</text>')
        y += 19

    y += 8
    add(f'  <text x="1220" y="{y}" class="tbl-sec">3. LCD SPI + CONTROL (UNDER LCD)</text>')
    y += 17
    lcd_table = [
        ("sck", f"SCL / SCK ({p['sck']})", f"A:{tap}{right_rows['sck']} → B:f6"),
        ("mosi", f"SDA / MOSI ({p['mosi']})", f"A:{tap}{right_rows['mosi']} → B:f7"),
        ("rst", f"RST ({p['rst']})", f"A:{tap}{right_rows['rst']} → B:f8"),
        ("dc", f"DC ({p['dc']})", f"A:{tap}{right_rows['dc']} → B:f9"),
        ("cs", f"CS ({p['cs']})", f"A:{tap}{right_rows['cs']} → B:f10"),
        ("bl", f"BL ({p['bl']})", f"A:{tap}{right_rows['bl']} → B:f11"),
    ]
    for net, name, hole in lcd_table:
        dash = ' stroke-dasharray="5 2.5"' if gw.NETS[net][2] else ""
        add(f'  <line x1="1220" y1="{y - 4}" x2="1238" y2="{y - 4}" class="wire" stroke="{gw.NETS[net][0]}" stroke-width="3"{dash}/>')
        add(f'  <text x="1246" y="{y}" class="tbl-name">{name}</text>')
        add(f'  <text x="1550" y="{y}" text-anchor="end" class="tbl-hole">{hole}</text>')
        y += 19

    y += 8
    add(f'  <text x="1220" y="{y}" class="tbl-sec">4. ENCODERS 1 &amp; 2 (LEFT HEADER)</text>')
    y += 17
    enc_table = [
        ("e1sw", f"Enc1 SW ({p['e1sw']})", f"A:a{left_rows['e1sw']} → A:g{e1r + 2}"),
        ("e1b", f"Enc1 DT ({p['e1b']})", f"A:a{left_rows['e1b']} → A:g{e1r + 3}"),
        ("e1a", f"Enc1 CLK ({p['e1a']})", f"A:a{left_rows['e1a']} → A:g{e1r + 4}"),
        ("e2b", f"Enc2 DT ({p['e2b']})", f"A:a{left_rows['e2b']} → B:a{e2r + 3}"),
        ("e2a", f"Enc2 CLK ({p['e2a']})", f"A:a{left_rows['e2a']} → B:a{e2r + 4}"),
        ("e2sw", f"Enc2 SW ({p['e2sw']})", f"A:a{left_rows['e2sw']} → B:b{e2r + 2}"),
    ]
    for net, name, hole in enc_table:
        add(f'  <line x1="1220" y1="{y - 4}" x2="1238" y2="{y - 4}" class="wire" stroke="{gw.NETS[net][0]}" stroke-width="3"/>')
        add(f'  <text x="1246" y="{y}" class="tbl-name">{name}</text>')
        add(f'  <text x="1550" y="{y}" text-anchor="end" class="tbl-hole">{hole}</text>')
        y += 19

    y += 8
    add(f'  <text x="1220" y="{y}" class="tbl-sec">5. {b.uart} DEBUG CONSOLE</text>')
    y += 17
    if spec.uart_row0 is not None:
        ur = spec.uart_row0
        for net, name, hole in (
            ("rx", f"RX ({p['rx']} ← TXD)", f"A:a{left_rows['rx']} → A:c{ur}"),
            ("tx", f"TX ({p['tx']} → RXD)", f"A:a{left_rows['tx']} → A:c{ur + 1}"),
        ):
            add(f'  <line x1="1220" y1="{y - 4}" x2="1238" y2="{y - 4}" class="wire" stroke="{gw.NETS[net][0]}" stroke-width="3"/>')
            add(f'  <text x="1246" y="{y}" class="tbl-name">{name}</text>')
            add(f'  <text x="1550" y="{y}" text-anchor="end" class="tbl-hole">{hole}</text>')
            y += 19
    else:
        add(f'  <text x="1220" y="{y}" class="tbl-name">Onboard CH343P USB-C (GPIO37/38)</text>')
        add(f'  <text x="1550" y="{y}" text-anchor="end" class="tbl-hole">Top USB-C</text>')
        y += 19

    y += 10
    add(f'  <line x1="1218" y1="{y}" x2="1550" y2="{y}" stroke="#262c36" stroke-width="1"/>')
    add(f'  <text x="1220" y="{y + 17}" class="mod-sub">{xml_escape(spec.tip_note)}</text>')
    add(f'  <text x="1220" y="{y + 32}" class="mod-sub">Verify LCD pin 1=GND..8=BL on back PCB.</text>')

    # Bottom footer bar
    add('\n  <!-- ======================== BOTTOM FOOTER BAR ========================== -->')
    add('  <rect x="36" y="1136" width="1528" height="84" rx="10" fill="#161b22" stroke="#30363d" stroke-width="1.5"/>')
    add('  <text x="56" y="1160" font-family="-apple-system, BlinkMacSystemFont, \'Segoe UI\', sans-serif" font-size="12" font-weight="700" fill="#f0f6fc">BENCH ASSEMBLY ORDER</text>')
    add(f'  <text x="56" y="1180" class="mod-sub">{xml_escape(f"1. Seat flat jumpers under the LCD first (B:i4/i5 power + 6 SPI/control wires A:{tap} → B:f6–f11), then press GMT020-02 into B:j4–j11.")}</text>')
    add(f'  <text x="56" y="1198" class="mod-sub">{xml_escape(f"2. Seat A:a left-header jumpers before pressing {b.name} into {spec.placement_desc}, then add Row {bg}/{bv} power rail bridges and encoders.")}</text>')
    add('  <line x1="1200" y1="1149" x2="1200" y2="1169" stroke="#84cc16" stroke-width="2.4"/>')
    add('  <path d="M 1185 1159 L 1194.5 1159 A 5.5 5.5 0 0 1 1205.5 1159 L 1215 1159" fill="none" stroke="#161b22" stroke-width="6"/>')
    add('  <path d="M 1185 1159 L 1194.5 1159 A 5.5 5.5 0 0 1 1205.5 1159 L 1215 1159" fill="none" stroke="#f97316" stroke-width="2.4" stroke-linecap="round"/>')
    add('  <text x="1224" y="1163" class="tbl-name">Wire Jump (No Contact)</text>')
    add('  <circle cx="1410" cy="1159" r="4.6" fill="#38bdf8" stroke="#0b0f14" stroke-width="1.5"/>')
    add('  <text x="1424" y="1163" class="tbl-name">Plugged Breadboard Hole</text>')
    add("</svg>")
    return "\n".join(o) + "\n"


def run(check: bool = False) -> list[str]:
    stale: list[str] = []
    for spec in _specs():
        path = DOCS / spec.out
        svg = render_breadboard(spec)
        if check:
            if not path.is_file() or path.read_text(encoding="utf-8") != svg:
                stale.append(spec.out)
            continue
        path.write_text(svg, encoding="utf-8")
        print(f"wrote {path.relative_to(REPO_ROOT)}")
    return stale


if __name__ == "__main__":
    is_check = "--check" in sys.argv[1:]
    bad = run(check=is_check)
    if bad:
        print("Out of date: " + ", ".join(bad), file=sys.stderr)
        sys.exit(1)
