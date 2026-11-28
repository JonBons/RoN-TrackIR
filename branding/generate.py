"""Generate the RoNTrackIR icon and mod-page banner.

The icon is derived from the Lucide "scan-face" SVG in this directory. The
banner uses the project's in-game screenshot (source.jpg) with a soft gradient
and title overlay, rendered with Pillow. No image model is used.
"""

from __future__ import annotations

import xml.etree.ElementTree as ET
from pathlib import Path

import cairosvg
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont, ImageOps

HERE = Path(__file__).resolve().parent
SOURCE_SVG = HERE / "lucide-scan-face.svg"
SOURCE_IMAGE = HERE / "source.jpg"

BG = "#0A0E12"
GRID = "#141B23"
BORDER = "#2A3542"
TICK = "#3B4755"
TEXT = "#E6E9EC"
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


def render_banner(out_png: Path, width: int = 1920, height: int = 1080) -> None:
    sx = width / 1920.0
    sy = height / 1080.0
    scale = min(sx, sy)

    if SOURCE_IMAGE.exists():
        image = Image.open(SOURCE_IMAGE).convert("RGB")
        image = ImageOps.fit(image, (width, height), method=Image.Resampling.LANCZOS)
    else:
        image = Image.new("RGB", (width, height), BG)

    # Soft photographic gradient: dark top-left, lighter bottom-right.
    arr = np.asarray(image).astype(np.float32)
    yy, xx = np.mgrid[0:height, 0:width]
    dx = (xx - 220 * sx) / (1100.0 * sx)
    dy = (yy - 120 * sy) / (800.0 * sy)
    alpha = np.clip(0.86 - np.sqrt(dx * dx + dy * dy) * 0.86, 0.0, 0.86)
    alpha = np.maximum(
        alpha,
        np.clip(0.45 - (xx / (1400.0 * sx)) * 0.45, 0.0, 0.45),
    )
    tint = np.array([5, 8, 12], dtype=np.float32)
    arr = arr * (1.0 - alpha[..., None]) + tint * alpha[..., None]
    image = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8))

    title = "RoNTrackIR"
    title_font = font("bahnschrift.ttf", max(1, round(150 * scale)))
    subtitle = "TrackIR 6DOF head tracking for Ready or Not"
    subtitle_font = font("segoeui.ttf", max(1, round(30 * scale)))
    x = round(110 * sx)
    title_y = round(70 * sy)
    subtitle_y = round(270 * sy)

    shadow = Image.new("RGBA", image.size, (0, 0, 0, 0))
    shadow_draw = ImageDraw.Draw(shadow)
    shadow_draw.text(
        (x + round(3 * sx), title_y + round(5 * sy)),
        title,
        font=title_font,
        fill=(0, 0, 0, 190),
    )
    shadow_draw.text(
        (x + round(2 * sx), subtitle_y + round(3 * sy)),
        subtitle,
        font=subtitle_font,
        fill=(0, 0, 0, 160),
    )
    shadow = shadow.filter(ImageFilter.GaussianBlur(max(1, round(9 * scale))))
    image = Image.alpha_composite(image.convert("RGBA"), shadow).convert("RGB")

    draw = ImageDraw.Draw(image)
    line_y = round(40 * sy)
    draw.line(
        (x, line_y, x + round(72 * sx), line_y),
        fill=AMBER,
        width=max(1, round(4 * scale)),
    )
    draw.text((x, title_y), title, font=title_font, fill=TEXT)
    draw.text((x + round(2 * sx), subtitle_y), subtitle, font=subtitle_font, fill="#D6DDE4")

    image.save(out_png)


def main() -> None:
    icon_svg_path = HERE / "RoNTrackIR-icon.svg"
    icon_png_path = HERE / "RoNTrackIR-icon.png"
    icon_512_path = HERE / "RoNTrackIR-icon-512.png"
    banner_png_path = HERE / "RoNTrackIR-banner.png"
    banner_720_path = HERE / "RoNTrackIR-banner-1280x720.png"

    icon_svg_path.write_text(icon_svg(), encoding="utf-8")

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

    render_banner(banner_png_path)
    render_banner(banner_720_path, 1280, 720)

    print(icon_png_path)
    print(icon_512_path)
    print(banner_png_path)
    print(banner_720_path)


if __name__ == "__main__":
    main()



