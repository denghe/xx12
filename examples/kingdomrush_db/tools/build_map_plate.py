"""Erase the baked "64/64" text from MapStarProgress and repack the 11-frame atlas.

The plaque's count is a dynamic TextField in the SWF, so the design-time string is
burned into every exported frame.  We rebuild the board under the digits by linear
interpolation between two clean scanlines, which keeps the wood gradient intact.
"""
import glob
import os

import numpy as np
from PIL import Image

SRC = r"C:\Soft\kr_clips\star\DefineSprite_4630_MapStarProgress"
DST = r"C:\Codes\xx12\examples\kingdomrush_db\assets\sprites\MapStarProgress.png"

X0, X1 = 24, 108          # columns covering the digits
Y0, Y1 = 108, 136         # rows to rebuild


def erase(im):
    """Fill the digit box by solving Laplace's equation from the clean rim.

    A per-column blend left visible streaks; diffusion follows the board's own
    soft gradient and stays smooth at 1:1 scale.
    """
    a = np.array(im).astype(np.float64)
    mask = np.zeros(a.shape[:2], bool)
    mask[Y0:Y1 + 1, X0:X1 + 1] = True
    for _ in range(600):
        shift = (np.roll(a, 1, 0) + np.roll(a, -1, 0) + np.roll(a, 1, 1) + np.roll(a, -1, 1)) * 0.25
        a[mask] = shift[mask]
    rgb = np.clip(a, 0, 255).astype(np.uint8)
    return Image.fromarray(rgb, "RGBA")


def main():
    files = sorted(glob.glob(os.path.join(SRC, "*.png")), key=lambda s: int(os.path.splitext(os.path.basename(s))[0]))
    frames = [erase(Image.open(f).convert("RGBA")) for f in files]
    w, h = frames[0].size
    sheet = Image.new("RGBA", (w * len(frames), h), (0, 0, 0, 0))
    for i, f in enumerate(frames):
        sheet.alpha_composite(f, (i * w, 0))
    sheet.save(DST)
    print("frames", len(frames), "cell", w, h, "->", DST)


if __name__ == "__main__":
    main()
