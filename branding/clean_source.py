"""Remove Ready or Not HUD/nameplate elements from the banner screenshot.

The source is `source-raw.jpg` (the original capture). The cleaned result is
written to `source.jpg`, which `generate.py` uses for the banner.
"""

from pathlib import Path

import cv2
import numpy as np
from PIL import Image, ImageOps

HERE = Path(__file__).resolve().parent


def main() -> None:
    raw = cv2.imread(str(HERE / "source-raw.jpg"))
    if raw is None:
        raise FileNotFoundError("source-raw.jpg not found")

    height, width = raw.shape[:2]
    mask = np.zeros((height, width), dtype=np.uint8)

    # Player nameplate, interaction prompt, and small icon.
    for x1, y1, x2, y2 in (
        (750, 715, 915, 780),
        (920, 700, 1010, 770),
        (935, 770, 975, 800),
    ):
        cv2.rectangle(mask, (x1, y1), (x2, y2), 255, -1)

    clean = cv2.inpaint(raw, mask, 7, cv2.INPAINT_TELEA)

    # Drop the bottom HUD strip (squad icon, ammo, teammate list).
    clean = clean[:800, :, :]

    image = Image.fromarray(cv2.cvtColor(clean, cv2.COLOR_BGR2RGB))
    image = ImageOps.fit(
        image,
        (1920, 1080),
        method=Image.Resampling.LANCZOS,
        centering=(0.5, 0.5),
    )
    image.save(HERE / "source.jpg", quality=95, subsampling=0)


if __name__ == "__main__":
    main()
