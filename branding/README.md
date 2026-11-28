# Branding

Assets for the RoNTrackIR mod page and repository.

| File | Purpose |
|---|---|
| `RoNTrackIR-icon.svg` | 1024x1024 vector icon |
| `RoNTrackIR-icon.png` | 1024x1024 icon |
| `RoNTrackIR-icon-512.png` | 512x512 icon |
| `RoNTrackIR-banner-base.svg` | 1920x1080 banner background/layout source |
| `RoNTrackIR-banner.png` | 1920x1080 banner with wordmark |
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
`lucide-scan-face.svg` and renders the flat icon and banner with CairoSVG and
Pillow. No image-generation model is used.

If you redistribute these assets, keep `lucide-LICENSE.txt` with them.

## Palette

| Use | Color |
|---|---|
| Background | `#080B0F` |
| Panel | `#0E151E` |
| Grid | `#1B2430` |
| Border | `#2A3542` |
| Text | `#E8EAED` |
| Muted text | `#8C9AA8` |
| Accent | `#F2A33A` |

Type: Bahnschrift for the wordmark, Consolas for the technical labels.

## Regenerate

Requires Python 3 with `cairosvg` and `Pillow`:

```powershell
python branding\generate.py
```
