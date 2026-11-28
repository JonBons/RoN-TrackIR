"""Generate the RoNTrackIR icon and mod-page banner.

Everything is derived from the Lucide "scan-face" SVG in this directory. The
script only adds layout, colour, markers, and type; no image model is used.
"""

from __future__ import annotations

import xml.etree.ElementTree as ET
from pathlib import Path

import cairosvg
from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
SOURCE_SVG = HERE / "lucide-scan-face.svg"

BG = "#0A0E12"
GRID = "#141B23"
PANEL = "#0E151E"
BORDER = "#2A3542"
TICK = "#3B4755"
TEXT = "#E6E9EC"
MUTED = "#8C9AA8"
AMBER = "#F2A33A"


def load_source():
    root = ET.parse(SOURCE_SVG).getroot()
    paths = [node.attrib["d"] for node in root.iter() if node.tag.endswith("path")]
    # Lucide's mouth is a smile. Use a neutral line for a tactical mark.
    paths = ["M8 14h8" if p.startswith("M8 14s1.5 2") else p for p in paths]
    view_box = [float(v) for v in root.attrib.get("viewBox", "0 0 24 24").split()]
    stroke = float(root.attrib.get("stroke-width", "2"))
    return paths, view_box[2], view_box[3], stroke


PATHS, VB_W, VB_H, STROKE = load_source()


def grid(width: int, height: int, step: int) -> str:
    parts = []
    for x in range(step, width, step):
        parts.append(f"M{x} 0V{height}")
    for y in range(step, height, step):
        parts.append(f"M0 {y}H{width}")
    return " ".join(parts)


def crosses(x0: int, y0: int, x1: int, y1: int, size: int = 10) -> str:
    return " ".join(
        f"M{x - size} {y}H{x + size}M{x} {y - size}V{y + size}"
        for x, y in ((x0, y0), (x1, y0), (x0, y1), (x1, y1))
    )


def scan_face(cx: float, cy: float, scale: float) -> str:
    tx = cx - (VB_W / 2) * scale
    ty = cy - (VB_H / 2) * scale
    paths = "".join(f'<path d="{d}" />' for d in PATHS)
    return (
        f'<g transform="translate({tx:.3f} {ty:.3f}) scale({scale:.5f})" '
        f'fill="none" stroke="{TEXT}" stroke-width="{STROKE:g}" '
        f'stroke-linecap="round" stroke-linejoin="round">{paths}</g>'
    )


def marker(cx: float, cy: float) -> str:
    return (
        f'<circle cx="{cx}" cy="{cy}" r="13" fill="{AMBER}" />'
        f'<circle cx="{cx}" cy="{cy}" r="25" fill="none" '
        f'stroke="{AMBER}" stroke-width="1.5" opacity="0.55" />'
    )


def icon_svg() -> str:
    size = 1024
    cx = cy = size / 2
    scale = 21.5
    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="{size}" height="{size}" viewBox="0 0 {size} {size}">
  <rect width="{size}" height="{size}" fill="{BG}" />
  <path d="{grid(size, size, 64)}" stroke="{GRID}" stroke-width="1" />
  <rect x="40" y="40" width="944" height="944" rx="24" fill="none" stroke="{BORDER}" stroke-width="2" />
  <path d="{crosses(40, 40, 984, 984, 12)}" stroke="{TICK}" stroke-width="1.5" />
  {scan_face(cx, cy, scale)}
  {marker(cx, 214)}
  {marker(300, 810)}
  {marker(724, 810)}
</svg>
"""


def banner_base_svg() -> str:
    w, h = 1920, 1080
    panel_x, panel_y, panel_size = 120, 250, 580
    cx, cy = panel_x + panel_size / 2, panel_y + panel_size / 2
    scale = 14.8
    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}">
  <rect width="{w}" height="{h}" fill="{BG}" />
  <path d="{grid(w, h, 80)}" stroke="{GRID}" stroke-width="1" />
  <rect x="48" y="48" width="{w - 96}" height="{h - 96}" rx="24" fill="none" stroke="{BORDER}" stroke-width="2" />
  <path d="{crosses(48, 48, w - 48, h - 48, 14)}" stroke="{TICK}" stroke-width="1.5" />
  <rect x="{panel_x}" y="{panel_y}" width="{panel_size}" height="{panel_size}" rx="16" fill="{PANEL}" stroke="{BORDER}" stroke-width="2" />
  <path d="M{panel_x + 40} {panel_y}H{panel_x + panel_size - 40}" stroke="{AMBER}" stroke-width="2" />
  {scan_face(cx, cy, scale)}
  {marker(cx, panel_y + 70)}
  {marker(panel_x + 90, panel_y + panel_size - 70)}
  {marker(panel_x + panel_size - 90, panel_y + panel_size - 70)}
  <path d="M744 286V794" stroke="{AMBER}" stroke-width="2" opacity="0.65" />
  <path d="M120 900H1800" stroke="{BORDER}" stroke-width="1" />
</svg>
"""


def font(name: str, size: int):
    for candidate in (name, "segoeuib.ttf", "seguisb.ttf", "arialbd.ttf"):
        path = Path("C:/Windows/Fonts") / candidate
        if path.exists():
            loaded = ImageFont.truetype(str(path), size)
            if candidate == "bahnschrift.ttf":
                try:
                    loaded.set_variation_by_name("SemiBold")
                except Exception:
                    pass
            return loaded
    return ImageFont.load_default()


def spaced(draw, xy, text, used_font, fill, spacing):
    x, y = xy
    for char in text:
        draw.text((x, y), char, font=used_font, fill=fill)
        x += draw.textlength(char, font=used_font) + spacing


def render_banner(base_png: Path, out_png: Path) -> None:
    image = Image.open(base_png).convert("RGB")
    draw = ImageDraw.Draw(image)

    label = font("consola.ttf", 25)
    wordmark = font("bahnschrift.ttf", 185)
    spec = font("consola.ttf", 27)
    footer = font("consola.ttf", 22)

    spaced(draw, (782, 302), "READY OR NOT // HEAD TRACKING", label, MUTED, 4)

    x, y = 776, 348
    draw.text((x, y), "RoN", font=wordmark, fill=TEXT)
    x += draw.textlength("RoN", font=wordmark)
    draw.text((x, y), "TrackIR", font=wordmark, fill=AMBER)

    draw.line((782, 604, 1740, 604), fill=AMBER, width=2)
    spaced(draw, (782, 638), "6DOF TRACKING / VIEW-ONLY", spec, TEXT, 2)
    spaced(draw, (782, 690), "UE4SS 3.0.1 / SINGLE-PLAYER / v1.0.0", spec, MUTED, 2)

    spaced(draw, (120, 930), "TRACKIR 6DOF HEAD TRACKING", footer, MUTED, 3)
    right = "RoNTrackIR 1.0.0"
    draw.text((1800 - draw.textlength(right, font=footer), 930), right, font=footer, fill=MUTED)

    image.save(out_png)


def main() -> None:
    icon_svg_path = HERE / "RoNTrackIR-icon.svg"
    icon_png_path = HERE / "RoNTrackIR-icon.png"
    icon_512_path = HERE / "RoNTrackIR-icon-512.png"
    banner_svg_path = HERE / "RoNTrackIR-banner-base.svg"
    banner_base_path = HERE / "RoNTrackIR-banner-base.png"
    banner_png_path = HERE / "RoNTrackIR-banner.png"

    icon_svg_path.write_text(icon_svg(), encoding="utf-8")
    banner_svg_path.write_text(banner_base_svg(), encoding="utf-8")

    cairosvg.svg2png(
        bytestring=icon_svg_path.read_text(encoding="utf-8").encode("utf-8"),
        write_to=str(icon_png_path),
        output_width=1024,
        output_height=1024,
    )
    cairosvg.svg2png(
        bytestring=icon_svg_path.read_text(encoding="utf-8").encode("utf-8"),
        write_to=str(icon_512_path),
        output_width=512,
        output_height=512,
    )
    cairosvg.svg2png(
        bytestring=banner_svg_path.read_text(encoding="utf-8").encode("utf-8"),
        write_to=str(banner_base_path),
        output_width=1920,
        output_height=1080,
    )
    render_banner(banner_base_path, banner_png_path)
    banner_base_path.unlink()

    print(icon_png_path)
    print(icon_512_path)
    print(banner_png_path)


if __name__ == "__main__":
    main()

