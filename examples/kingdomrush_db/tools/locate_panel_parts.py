"""Locate the real LevelSelect pieces on the live panel screenshot (m2.png).

Pyramid masked-SSD: 4x global search, then 1x refine.  Transparent padding is ignored
(mask = alpha > 128), so trimmed exports still line up.
"""
import numpy as np
from PIL import Image
from numpy.lib.stride_tricks import sliding_window_view

SHOT = r"C:\Soft\kr_live\run_map1\m2.png"
SPR = r"C:\Codes\xx12\examples\kingdomrush_db\assets\sprites"

# name: (cell w, h, frame index, scale x, y, search box x0,y0,x1,y1)
PARTS = {
    "LevelBanner": (335, 89, 0, 0.9653, 0.9203, (150, 70, 560, 200)),
    "LevelTitle": (222, 29, 0, 1.0, 1.0, (180, 92, 500, 165)),
    "LevelThumb": (165, 142, 0, 1.0, 1.0, (90, 170, 300, 370)),
    "LevelStars": (135, 22, 0, 1.0, 1.0, (85, 130, 280, 185)),
    "LevelClose": (25, 25, 0, 1.0, 1.0, (555, 110, 620, 170)),
    "LevelBattle": (147, 24, 0, 1.0, 1.0, (450, 380, 625, 455)),
}


def pyramid_match(shot, piece, mask):
    sh, sw = shot.shape
    ph, pw = piece.shape
    # start on a 4x-downsampled full search, then refine on small ROIs at 2x and 1x
    levels = [(4, None), (2, 6), (1, 6)]
    best = (1e18, 0, 0)
    for f, rad in levels:
        xs = max(1, pw // f)
        ys = max(1, ph // f)
        p_small = np.array(Image.fromarray(piece.astype(np.uint8)).resize((xs, ys), Image.BILINEAR), dtype=np.float32)
        m_small = np.array(Image.fromarray((mask * 255).astype(np.uint8)).resize((xs, ys), Image.BILINEAR), dtype=np.float32) > 100
        if m_small.sum() < 10:
            m_small = np.ones_like(m_small, dtype=bool)
        if rad is None:
            s_small = np.array(Image.fromarray(shot).resize((sw // f, sh // f), Image.BILINEAR), dtype=np.float32)
            ox, oy = 0, 0
        else:
            cx, cy = best[1] // f, best[2] // f
            ox = max(0, cx - rad)
            oy = max(0, cy - rad)
            roi = shot[oy * f:(oy + rad + ys) * f, ox * f:(ox + rad + xs) * f]
            s_small = np.array(Image.fromarray(roi).resize((roi.shape[1] // f, roi.shape[0] // f), Image.BILINEAR), dtype=np.float32)
        win = sliding_window_view(s_small, (ys, xs))
        p = p_small.reshape(1, 1, ys, xs)
        m = m_small.reshape(1, 1, ys, xs).astype(np.float32)
        score = (np.abs(win - p) * m).sum(axis=(2, 3)) / float(m.sum())
        iy, ix = np.unravel_index(np.argmin(score), score.shape)
        best = (float(score[iy, ix]), (ox + ix) * f, (oy + iy) * f)
    return best


def main():
    shot = np.array(Image.open(SHOT).convert("RGB"), dtype=np.float32).mean(axis=2)
    for name, (w, h, idx, sx, sy, box) in PARTS.items():
        sheet = Image.open(f"{SPR}/{name}.png").convert("RGBA")
        cell = sheet.crop((idx * w, 0, (idx + 1) * w, h))
        if (sx, sy) != (1.0, 1.0):
            cell = cell.resize((max(1, int(round(w * sx))), max(1, int(round(h * sy)))), Image.LANCZOS)
        arr = np.array(cell, dtype=np.float32)
        mask = arr[..., 3] > 128
        g = arr[..., :3].mean(axis=2)
        x0, y0, x1, y1 = box
        roi = shot[y0:y1, x0:x1]
        s, x, y = pyramid_match(roi, g, mask)
        print(f"{name}: {w}x{h} scale=({sx},{sy}) score={s:.2f} topleft=({x0 + x},{y0 + y})")


if __name__ == "__main__":
    main()
