"""Locate where each world-map widget actually lands on the original Stage.

FFDec's sprite PNG export crops to the sprite's content box, so the sprite's
registration point is not necessarily the PNG's top-left corner.  Instead of
guessing, template-match each packed sheet (frame 0) against the reference
capture of the live game and print the top-left that reproduces it.
"""
import numpy as np
from PIL import Image

CAP = r"C:\Soft\kr_live\run_map1\m0.png"
SPR = r"C:\Codes\xx12\examples\kingdomrush_db\assets\sprites"

# name -> (cellW, cellH, expected stage x, y from Map.as)
ITEMS = {
    "MapBtnMenu": (60, 60, 52, 518),
    "MapBtnUpgrade": (108, 90, 351, 500),
    "MapBtnHero": (114, 92, 260, 492),
    "MapBtnEncyclopedia": (126, 90, 436, 499),
    "MapBtnAchievements": (126, 90, 536, 499),
    "MapBtnPremium": (126, 90, 163, 499),
    "MapBtnMusic": (32, 32, 60, 18),
    "MapBtnSound": (32, 32, 96, 18),
    "SignStart": (144, 54, 106, 436),
    "MapFlag": (84, 115, 104, 482),
}


def match(cap, cell, cx, cy, radius=60):
    h, w = cell.shape[:2]
    rgb = cell[..., :3].astype(np.int16)
    alpha = cell[..., 3]
    mask = alpha > 235
    if mask.sum() < 80:
        return None
    best = None
    for oy in range(max(0, cy - radius + h // 2 - h // 2), min(600 - h, cy + radius)):
        for ox in range(max(0, cx - radius), min(700 - w, cx + radius)):
            d = np.abs(cap[oy:oy + h, ox:ox + w] - rgb)[mask]
            score = float(d.mean())
            if best is None or score < best[0]:
                best = (score, ox, oy)
    return best


def main():
    cap = np.array(Image.open(CAP).convert("RGB")).astype(np.int16)
    for name, (cw, ch, cx, cy) in ITEMS.items():
        sheet = Image.open(f"{SPR}\\{name}.png").convert("RGBA")
        cell = np.array(sheet.crop((0, 0, cw, ch))).astype(np.int16)
        r = match(cap, cell, cx, cy)
        if not r:
            print(f"{name}: empty cell")
            continue
        score, ox, oy = r
        print(f"{name:20s} score={score:6.2f}  top-left=({ox},{oy})  offset=({ox - cx:+d},{oy - cy:+d})")


if __name__ == "__main__":
    main()
