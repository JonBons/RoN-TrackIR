# Branding

Assets for the RoNTrackIR mod page and repository.

| File | Purpose |
|---|---|
| `RoNTrackIR-icon.svg` | 1024x1024 vector icon |
| `RoNTrackIR-icon.png` | 1024x1024 icon |
| `RoNTrackIR-icon-512.png` | 512x512 icon |
| `source-raw.jpg` | Original Ready or Not screenshot (HUD intact) |
| `source.jpg` | Cleaned banner background (HUD cropped, nameplate removed) |
| `RoNTrackIR-banner.png` | 1920x1080 screenshot banner with title overlay |
| `RoNTrackIR-banner-1280x720.png` | 1280x720 screenshot banner with title overlay |
| `clean_source.py` | Rebuilds `source.jpg` from `source-raw.jpg` |
| `generate.py` | Regenerates the icon and banner |

## Source icon

The scan/face mark is derived from Lucide's `scan-face` icon:

- Project: https://github.com/lucide-icons/lucide
- Icon: https://lucide.dev/icons/scan-face
- License: ISC (see `lucide-LICENSE.txt`)

The mouth path was changed from a smile to a neutral line for a more tactical
look. The background, tracking markers, colors, and typography are original to
this project. The banner background is an in-game screenshot provided by the
project author, not official promotional art. No official TrackIR/NaturalPoint
or Ready or Not artwork is used.

The design is generated deterministically: `generate.py` parses
`lucide-scan-face.svg` and renders the icon with CairoSVG. The banner uses
`source.jpg`, the project author's in-game Ready or Not screenshot, with a
Pillow gradient and title overlay.

`source.jpg` is produced by `clean_source.py`, which crops the bottom HUD and
inpaints the player nameplate and interaction prompt from `source-raw.jpg`.
Its rectangles are tuned for this capture; adjust them for a different
screenshot. No image-generation model is used.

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

Replace `source-raw.jpg` with another 1920x1080 screenshot, then rebuild the
clean background and the banner. Requires Python 3 with `cairosvg`, `numpy`,
`Pillow`, and `opencv-python`:

```powershell
python branding\clean_source.py
python branding\generate.py
```

If you already have a clean `source.jpg`, only `generate.py` is needed.

