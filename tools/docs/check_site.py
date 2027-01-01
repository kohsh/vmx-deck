#!/usr/bin/env python3
"""Checks a built documentation site has the pages it should.

Doxygen builds cleanly even when a page silently goes missing (a group
renamed, a topic moved to Embr), so CI and `vmxdeck.py --run docs` both run
this after Doxygen. Run from anywhere:

  python3 tools/docs/check_site.py [HTML_DIR]   (default build/docs/html)
"""
from __future__ import annotations

import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]

#: Pages and assets the site must have, relative to its HTML directory.
EXPECTED = [
    "index.html",
    "logo.svg",
    "build_dependency_graph.svg",
    "project_topics.html",
    "project_targets.html",
    "topic_architecture.html",
    "topic_coverage.html",
    "target_src_server.html",
    "macos_menu_bar.png",
    "group__vmxdeck__wire__protocol.html",
    "group__vmxdeck__board__spec.html",
    "group__vmxdeck__client__core.html",
    "group__vmxdeck__client__state.html",
    "group__vmxdeck__client__proto.html",
    "group__vmxdeck__client__app.html",
    "group__vmxdeck__client__ui.html",
    "group__vmxdeck__client__firmware.html",
    "group__vmxdeck__client__front__panel__sim.html",
    "group__vmxdeck__bootloader__board.html",
    "group__vmxdeck__bl__firmware.html",
    "group__vmxdeck__bl__test__app.html",
    "group__vmxdeck__secure__identity.html",
    "group__vmxdeck__mixer__model.html",
    "group__vmxdeck__host__service.html",
    "group__vmxdeck__app__core.html",
    "group__vmxdeck__web__service.html",
    "group__vmxdeck__web__assets.html",
    "group__vmxdeck__web__client.html",
    "group__vmxdeck__server.html",
    "group__vmxdeck__server__test__client.html",
    "doxygen-awesome.css",
    "vmxdeck-theme.css",
    "doxygen-awesome-darkmode-toggle.js",
    "doxygen-awesome-tabs.js",
    "LICENSE",
    "topic_hardware.html",
    "wiring_diagram.svg",
    "wiring_stm32g474ce_weact.svg",
    "wiring_rp2350_pico2.svg",
    "wiring_esp32p4_pico.svg",
    "wiring_esp32s3_feather.svg",
    "breadboard_wiring_diagram.svg",
    "breadboard_stm32g474ce_weact.svg",
    "breadboard_rp2350_pico2.svg",
    "breadboard_esp32p4_pico.svg",
    "breadboard_esp32s3_feather.svg",
]


def main() -> int:
    html = Path(sys.argv[1]) if len(sys.argv) > 1 else REPO / "build/docs/html"
    missing = [name for name in EXPECTED if not (html / name).is_file()]
    if missing:
        print(f"The site in {html} is missing:", file=sys.stderr)
        for name in missing:
            print(f"  {name}", file=sys.stderr)
        return 1
    print(f"The site has all {len(EXPECTED)} expected pages.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
