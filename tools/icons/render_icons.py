#!/usr/bin/env python3
"""Renders the VMX Deck app icon from its SVG sources into every format the
apps, the README and the web mixer use, and writes them into the tree.

Sources (assets/icon/):
  app_icon.svg        the full icon, for 48 px and up
  app_icon_small.svg  a simplified icon for 16 to 32 px

Outputs:
  apps/macos/Resources/AppIcon.icns           the macOS app's icon (macOS only: iconutil)
  apps/windows/VmxDeckMixer/Assets/AppIcon.ico  the Windows app's and installer's icon
  docs/app_icon.png                           256 px, for the README
  src/web_client/page/index.html              the favicon (the small SVG, inline)

Needs rsvg-convert (librsvg: brew install librsvg). Run after editing either
SVG and commit the results:  python3 tools/icons/render_icons.py
"""

import re
import shutil
import struct
import subprocess
import sys
import tempfile
import urllib.parse
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
FULL = REPO / "assets/icon/app_icon.svg"
SMALL = REPO / "assets/icon/app_icon_small.svg"
SMALL_MAX = 32  # sizes up to this use the simplified icon


def render(size: int, out: Path) -> bytes:
    """Renders the right source at size x size into out and returns the PNG."""
    source = SMALL if size <= SMALL_MAX else FULL
    subprocess.run(["rsvg-convert", "-w", str(size), "-h", str(size), str(source), "-o", str(out)], check=True)
    return out.read_bytes()


def write_icns(work: Path) -> None:
    if not shutil.which("iconutil"):
        print("iconutil not found (it is part of macOS): skipping AppIcon.icns")
        return
    iconset = work / "AppIcon.iconset"
    iconset.mkdir()
    for size in (16, 32, 128, 256, 512):
        render(size, iconset / f"icon_{size}x{size}.png")
        render(size * 2, iconset / f"icon_{size}x{size}@2x.png")
    out = REPO / "apps/macos/Resources/AppIcon.icns"
    subprocess.run(["iconutil", "--convert", "icns", "--output", str(out), str(iconset)], check=True)
    print(f"wrote {out.relative_to(REPO)}")


def write_ico(work: Path) -> None:
    """An ICO of PNG images (supported since Windows Vista)."""
    sizes = (16, 20, 24, 32, 40, 48, 64, 128, 256)
    images = [render(size, work / f"ico_{size}.png") for size in sizes]
    header = struct.pack("<HHH", 0, 1, len(images))
    offset = len(header) + 16 * len(images)
    entries = b""
    for size, data in zip(sizes, images):
        dim = 0 if size >= 256 else size  # 0 means 256
        entries += struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    out = REPO / "apps/windows/VmxDeckMixer/Assets/AppIcon.ico"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(header + entries + b"".join(images))
    print(f"wrote {out.relative_to(REPO)}")


def write_readme_png() -> None:
    out = REPO / "docs/app_icon.png"
    render(256, out)
    print(f"wrote {out.relative_to(REPO)}")


def write_favicon() -> None:
    svg = SMALL.read_text(encoding="utf-8")
    svg = re.sub(r"<!--.*?-->", "", svg, flags=re.S)
    svg = re.sub(r">\s+<", "><", svg).strip()
    # Inside href="...": double quotes must be escaped, or they end the attribute.
    uri = "data:image/svg+xml," + urllib.parse.quote(svg.replace('"', "'"), safe=" =:/',.-")
    page = REPO / "src/web_client/page/index.html"
    html = page.read_text(encoding="utf-8")
    html, count = re.subn(r'<link rel="icon" href="[^"]*">', f'<link rel="icon" href="{uri}">', html)
    if count != 1:
        sys.exit(f"{page}: expected one <link rel=\"icon\">")
    page.write_text(html, encoding="utf-8")
    print(f"wrote the favicon in {page.relative_to(REPO)}")


def main() -> int:
    if not shutil.which("rsvg-convert"):
        sys.exit("rsvg-convert not found: brew install librsvg (or apt install librsvg2-bin)")
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        write_icns(work)
        write_ico(work)
    write_readme_png()
    write_favicon()
    return 0


if __name__ == "__main__":
    sys.exit(main())
