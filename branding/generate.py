"""Generate the RoNTrackIR icon and mod-page banner.

The head/scan mark is derived from Lucide's "scan-face" icon (ISC license).
See lucide-LICENSE.txt and README.md in this directory.
"""

from pathlib import Path

import cairosvg
from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent

BG_DARK = "#080B0F"
BG_MID = "#16202B"
PANEL = "#0E151E"
GRID = "#1B2430"
BORDER = "#2A3542"
STEEL = "#E8EAED"
MUTED = "#8C9AA8"
AMBER = "#F2A33A"
AMBER_LIGHT = "#FFD9A0"

SCAN_PATHS = [
    "M3 7V5a2 2 0 0 1 2-2h2",
    "M17 3h2a2 2 0 0 1 2 2v2",
    "M21 17v2a2 2 0 0 1-2 2h-2",
    "M7 21H5a2 2 0 0 1-2-2v-2",
    "M8 14h8",
    "M9 9h.01",
    "M15 9h.01",
]


def grid_path(width: int, height: int, step: int) -> str:
    parts = []
    for x in range(step, width, step):
        parts.append(f"M{x} 0V{height}")
    for y in range(step, height, step):
        parts.append(f"M0 {y}H{width}")
    return " ".join(parts)


def scan_face(cx: float, cy: float, scale: float, stroke: str = STEEL) -> str:
    tx = cx - 12 * scale
    ty = cy - 12 * scale
    paths = "".join(f'<path d="{d}" />' for d in SCAN_PATHS)
    return (
        f'<g transform="translate({tx:.3f} {ty:.3f}) scale({scale:.5f})" '
        f'fill="none" stroke="{stroke}" stroke-width="2" '
        f'stroke-linecap="round" stroke-linejoin="round">{paths}</g>'
    )


def marker(cx: float, cy: float, radius: float, glow: float) -> str:
    return (
        f'<circle cx="{cx}" cy="{cy}" r="{glow}" fill="{AMBER}" opacity="0.08" />'
        f'<circle cx="{cx}" cy="{cy}" r="{glow * 0.55:.1f}" fill="{AMBER}" opacity="0.14" />'
        f'<circle cx="{cx}" cy="{cy}" r="{radius}" fill="{AMBER}" />'
        f'<circle cx="{cx - radius * 0.3:.1f}" cy="{cy - radius * 0.3:.1f}" '
        f'r="{radius * 0.35:.1f}" fill="{AMBER_LIGHT}" />'
    )


def icon_svg() -> str:
    width = height = 1024
    cx = cy = 512
    scale = 23.3333
    grid = grid_path(width, height, 64)
    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}">
  <defs>
    <radialGradient id="bg" cx="50%" cy="44%" r="76%">
      <stop offset="0%" stop-color="{BG_MID}" />
      <stop offset="100%" stop-color="{BG_DARK}" />
    </radialGradient>
  </defs>
  <rect width="{width}" height="{height}" fill="url(#bg)" />
  <path d="{grid}" stroke="{GRID}" stroke-width="1" opacity="0.28" />
  <circle cx="{cx}" cy="{cy}" r="386" fill="none" stroke="{AMBER}" stroke-width="2" opacity="0.16" />
  <circle cx="{cx}" cy="{cy}" r="330" fill="none" stroke="{STEEL}" stroke-width="1" opacity="0.06" />
  <rect x="32" y="32" width="960" height="960" rx="168" fill="none" stroke="{BORDER}" stroke-width="3" opacity="0.9" />
  {scan_face(cx, cy, scale)}
  {marker(cx, cy - 312, 17, 48)}
  {marker(cx - 262, cy + 248, 17, 48)}
  {marker(cx + 262, cy + 248, 17, 48)}
</svg>
"""


def banner_base_svg() -> str:
    width, height = 1920, 1080
    cx, cy = 400, 540
    scale = 15.2
    grid = grid_path(width, height, 80)
    dots = [
        marker(cx, cy - 220, 12, 34),
        marker(cx - 210, cy + 160, 12, 34),
        marker(cx + 210, cy + 160, 12, 34),
    ]
    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}">
  <defs>
    <radialGradient id="bg" cx="28%" cy="46%" r="86%">
      <stop offset="0%" stop-color="{BG_MID}" />
      <stop offset="55%" stop-color="#0C1219" />
      <stop offset="100%" stop-color="{BG_DARK}" />
    </radialGradient>
  </defs>
  <rect width="{width}" height="{height}" fill="url(#bg)" />
  <path d="{grid}" stroke="{GRID}" stroke-width="1" opacity="0.22" />
  <circle cx="{cx}" cy="{cy}" r="430" fill="{AMBER}" opacity="0.045" />
  <rect x="110" y="250" width="580" height="580" rx="118" fill="{PANEL}" stroke="{BORDER}" stroke-width="3" />
  <path d="M168 250H632" stroke="{AMBER}" stroke-width="6" stroke-linecap="round" opacity="0.9" />
  <circle cx="{cx}" cy="{cy}" r="250" fill="none" stroke="{AMBER}" stroke-width="2" opacity="0.14" />
  {scan_face(cx, cy, scale)}
  {''.join(dots)}
  <path d="M740 300V780" stroke="{AMBER}" stroke-width="2" opacity="0.35" />
</svg>
"""


def load_font(name: str, size: int):
    candidates = [name, "segoeuib.ttf", "seguisb.ttf", "arialbd.ttf"]
    for candidate in candidates:
        path = Path("C:/Windows/Fonts") / candidate
        if path.exists():
            return ImageFont.truetype(str(path), size)
    return ImageFont.load_default()


def draw_spaced(draw, xy, text, font, fill, spacing):
    x, y = xy
    for char in text:
        draw.text((x, y), char, font=font, fill=fill)
        x += draw.textlength(char, font=font) + spacing


def render_banner(base_png: Path, out_png: Path) -> None:
    image = Image.open(base_png).convert("RGB")
    draw = ImageDraw.Draw(image)

    overline_font = load_font("bahnschrift.ttf", 32)
    word_font = load_font("bahnschrift.ttf", 196)
    tagline_font = load_font("bahnschrift.ttf", 52)
    footer_font = load_font("bahnschrift.ttf", 28)

    draw_spaced(draw, (786, 320), "READY OR NOT", overline_font, MUTED, 13)

    word_x, word_y = 780, 380
    draw.text((word_x, word_y), "RoN", font=word_font, fill=STEEL)
    word_x += draw.textlength("RoN", font=word_font)
    draw.text((word_x, word_y), "TrackIR", font=word_font, fill=AMBER)

    draw_spaced(draw, (790, 648), "6DOF HEAD TRACKING", tagline_font, STEEL, 9)

    draw.line((790, 742, 1700, 742), fill=AMBER, width=4)
    draw_spaced(draw, (790, 778), "SINGLE-PLAYER  /  UE4SS 3.0.1", footer_font, MUTED, 6)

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





