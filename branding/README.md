# Branding

Assets for the RoNTrackIR mod page and repository.

| File | Purpose |
|---|---|
| `RoNTrackIR-icon.svg` | 1024x1024 vector icon |
| `RoNTrackIR-icon.png` | 1024x1024 icon |
| `RoNTrackIR-icon-512.png` | 512x512 icon |
| `RoNTrackIR-banner.png` | 1920x1080 flat wordmark banner |
| `generate.py` | Regenerates the PNGs |

## Source icon

The scan/face mark is derived from Lucide's `scan-face` icon:

- Project: https://github.com/lucide-icons/lucide
- Icon: https://lucide.dev/icons/scan-face
- License: ISC (see `lucide-LICENSE.txt`)

The mouth path was changed from a smile to a neutral line for a more tactical
look. The background, tracking markers, colors, and typography are original to
this project. No official TrackIR/NaturalPoint or Ready or Not artwork is used.

The design is generated deterministically: `generate.py` parses
`lucide-scan-face.svg` and renders the icon with CairoSVG, then draws the
banner with Pillow. The banner is deliberately only a wordmark and one-line
subtitle. No image-generation model is used.

If you redistribute these assets, keep `lucide-LICENSE.txt` with them.

## Palette

| Use | Color |
|---|---|
| Background | `#0A0E12` |
| Grid | `#141B23` |
| Border | `#2A3542` |
| Tick marks | `#3B4755` |
| Text | `#E6E9EC` |
| Muted text | `#8C9AA8` |
| Accent | `#F2A33A` |

Type: Bahnschrift for the wordmark, Segoe UI for the subtitle.

## Regenerate

Requires Python 3 with `cairosvg` and `Pillow`:

```powershell
python branding\generate.py
```
