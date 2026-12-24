"""Extract the world-map top metal clamp as an RGBA sprite.

The clamp is a runtime-added symbol (`Map.as` -> `§_-5t§`, added to the `terrain`
container).  That class is dynamic and is *not* linked in `symbolClass`, so no
symbol id exists to export, and the shape is not among the exported 8022 images.

We therefore recover it from a live 1:1 frame (`m0.png`, 700x600, captured from the
real player through `tools/capshell`) by matting it against our own background-only
render (`bg.png`, same 700x600): alpha comes from the per-pixel colour distance to
the background, and the premultiplied colour is unmixed so the sprite keeps its
true metal gradient instead of the paper behind it.

usage:  python build_map_top_clamp.py <live-m0.png> <bg-700x600.png> <out.png>
"""
import sys

import numpy as np
from PIL import Image

X0, X1, Y0, Y1 = 244, 420, 0, 18   # generous box around the clamp (real bbox 254..407 x 0..12)


def main(src, bgp, out):
    a = np.asarray(Image.open(src).convert("RGB")).astype(np.float32)
    b = np.asarray(Image.open(bgp).convert("RGB")).astype(np.float32)

    sub = a[Y0:Y1, X0:X1]
    bg = b[Y0:Y1, X0:X1]
    d = np.abs(sub - bg).max(axis=2)

    strong = d > 26.0
    # grow the hard core by 2px so that the anti-aliased rim is included, then let the
    # alpha ramp with the colour distance inside that band
    grown = strong.copy()
    for _ in range(2):
        g = grown.copy()
        g[1:, :] |= grown[:-1, :]
        g[:-1, :] |= grown[1:, :]
        g[:, 1:] |= grown[:, :-1]
        g[:, :-1] |= grown[:, 1:]
        grown = g
    alpha = np.where(grown, np.clip((d - 5.0) / 24.0, 0.0, 1.0), 0.0)

    af = alpha[..., None]
    fg = np.where(af > 1e-3, (sub - (1.0 - af) * bg) / np.maximum(af, 1e-3), sub)
    fg = np.clip(fg, 0, 255)

    rgba = np.concatenate([fg, (alpha * 255.0)[..., None]], axis=2).round().astype(np.uint8)
    Image.fromarray(rgba, "RGBA").save(out)

    ys, xs = np.nonzero(alpha > 0.5)
    print(f"saved {out}  {rgba.shape[1]}x{rgba.shape[0]}  bbox "
          f"x {xs.min()+X0}..{xs.max()+X0}  y {ys.min()+Y0}..{ys.max()+Y0}")


if __name__ == "__main__":
    main(*sys.argv[1:4])
