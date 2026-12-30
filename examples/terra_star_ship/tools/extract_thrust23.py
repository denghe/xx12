"""Extract rocket-thrust-board row 2 / column 3 into a reusable FX sprite."""
from math import sin, tau
from pathlib import Path
import json

import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parent
SOURCE = ROOT / 'renders' / 'exhaust' / 'rocket-thrust-board.png'
OUT = ROOT / 'renders' / 'exhaust'
NAME = 'rocket-thrust23'
COUNT = 24
FRAME_MS = 40
W, H = 448, 224
PIVOT = (426, 112)


def crop_concept():
    """Crop the second row / third column, removing the concept nozzle."""
    board = Image.open(SOURCE).convert('RGB')
    bw, bh = board.size
    # The generated board has four evenly spaced rows and columns. Keep a
    # little more room around the plume than the visible cell, then discard
    # the metallic nozzle on the right from the source artwork.
    x0, x1 = round(2 * bw / 4), round(3 * bw / 4)
    y0, y1 = round(1 * bh / 4), round(2 * bh / 4)
    cell = np.asarray(board.crop((x0, y0, x1, y1)), dtype=np.float32)
    ch, cw, _ = cell.shape

    # Estimate the navy background from the cell corners. A chromatic signal
    # threshold keeps the orange flame, blue throat and purple smoke while
    # excluding the grey reference nozzle.
    samples = np.concatenate((cell[:12, :35], cell[-12:, :35]), axis=0)
    bg = np.median(samples.reshape(-1, 3), axis=0)
    signal = np.max(cell - bg, axis=2)
    chroma = np.max(cell, axis=2) - np.min(cell, axis=2)
    alpha = np.clip((signal - 3.0) / 48.0, 0, 1)
    alpha *= np.clip((chroma + 8) / 34, 0, 1)

    # The nozzle occupies the last few pixels of the concept cell. Fade at the
    # flame throat so the ship's own nozzle remains visible when composited.
    # The concept generator includes a small reference nozzle. End the alpha
    # before that metal collar, leaving only the blue-white exhaust throat.
    nozzle_start = int(cw * .84)
    alpha[:, nozzle_start:] *= np.clip((cw * .885 - np.arange(nozzle_start, cw)) / 18, 0, 1)[None, :]
    alpha[:, int(cw * .91):] = 0

    # Remove the grey reference nozzle that sits at the far tail of this
    # concept cell. The fire itself remains saturated and outside this narrow
    # throat band, so this does not remove the orange plume.
    center_band = np.abs(np.arange(ch)[:, None] - ch * .5) < ch * .27
    tail_band = np.arange(cw)[None, :] < cw * .27
    metal = (chroma < 58) & (cell.mean(axis=2) > 42) & (signal > 8)
    alpha[center_band & tail_band & metal] = 0
    alpha[center_band & (np.arange(cw)[None, :] < cw * .18)] = 0

    # Remove tiny isolated background speckles, while preserving the wispy
    # semi-transparent smoke around the main flame body.
    alpha_img = Image.fromarray((alpha * 255).astype('uint8'), 'L')
    alpha_img = alpha_img.filter(ImageFilter.GaussianBlur(0.65))
    alpha = np.asarray(alpha_img, dtype=np.float32) / 255

    # Fit the source cell to the sprite while keeping the concept's horizontal
    # thrust axis. The empty right margin is intentional: it is the pivot area.
    rgba = np.dstack((np.clip(cell, 0, 255), alpha * 255)).astype('uint8')
    source = Image.fromarray(rgba, 'RGBA')
    # Enlarge the painted plume slightly before placing it on the transparent
    # sprite. Scaling around the throat makes the fire both wider and a little
    # longer without moving its attachment point.
    target_h = round(H * 1.12)
    target_w = round(source.width * target_h / source.height)
    source = source.resize((target_w, target_h), Image.Resampling.LANCZOS)
    canvas = Image.new('RGBA', (W, H))
    # Align the source throat with the pivot. The source fade removes the
    # nozzle, so a small transparent lead-in remains at the right edge.
    throat = round(nozzle_start * target_w / cw)
    left = PIVOT[0] - throat
    # The original concept flame sits slightly high relative to its nozzle.
    # Move the enlarged plume down by eight pixels while keeping the pivot
    # fixed for the game-side mount contract.
    top = round((H - target_h) / 2 + 8)
    canvas.alpha_composite(source, (left, top))

    # Cool the hottest inner stream near the throat. Keep the outer fire
    # orange-red and only shift the bright central channel toward blue-white.
    rgba = np.asarray(canvas, dtype=np.float32)
    yy, xx = np.mgrid[:H, :W]
    alpha_f = rgba[..., 3] / 255.0
    center_y = PIVOT[1] + 8
    axial = np.clip((xx - 255) / 175, 0, 1)
    core = np.exp(-((yy - center_y) / 18.0) ** 2) * axial * alpha_f
    bright = np.clip((rgba[..., :3].mean(axis=2) - 85) / 155, 0, 1)
    tint = np.clip(core * (.24 + .46 * bright), 0, .62)[..., None]
    blue_white = np.array([118.0, 205.0, 255.0], dtype=np.float32)
    rgba[..., :3] = rgba[..., :3] * (1 - tint) + blue_white * tint
    canvas = Image.fromarray(np.clip(rgba, 0, 255).astype('uint8'), 'RGBA')
    return canvas


def animate(base, frame):
    """Make restrained turbulent motion while retaining the chosen artwork."""
    rgba = np.asarray(base, dtype=np.float32)
    h, w, _ = rgba.shape
    yy, xx = np.mgrid[:h, :w]
    t = tau * frame / COUNT
    # A small row-dependent shear suggests turbulent flow without turning the
    # painted flame into a synthetic geometric effect.
    shift = (2.2 * np.sin(yy * .075 - t * 1.7)
             + 1.1 * np.sin(yy * .19 + t * 2.3))
    source_x = np.clip(np.rint(xx - shift).astype(int), 0, w - 1)
    out = rgba[np.arange(h)[:, None], source_x].copy()
    pulse = .94 + .06 * np.sin(t * 2.0) + .025 * np.sin(t * 5.0)
    out[..., :3] = np.clip(out[..., :3] * pulse, 0, 255)
    out[..., 3] *= np.clip(.96 + .04 * np.sin(t * 3.0), 0, 1)
    return Image.fromarray(out.astype('uint8'), 'RGBA')


def save_sheet(frames):
    sheet = Image.new('RGBA', (4 * W, 6 * H))
    for i, frame in enumerate(frames):
        sheet.paste(frame, (i % 4 * W, i // 4 * H))
    sheet.save(OUT / f'{NAME}.png')
    palette = frames[0].quantize(colors=256)
    indexed = [f.convert('RGB').quantize(palette=palette, dither=Image.Dither.NONE)
               for f in frames]
    indexed[0].save(OUT / f'{NAME}.gif', save_all=True,
                    append_images=indexed[1:], duration=FRAME_MS, loop=0,
                    disposal=1, optimize=False)


def tile(sheet, i):
    return sheet.crop((i % 4 * W, i // 4 * H,
                       i % 4 * W + W, i // 4 * H + H))


def preview(frames):
    ships = {
        '07': Image.open(ROOT / 'renders' / 'miner07-blender.png').convert('RGBA'),
        '14': Image.open(ROOT / 'renders' / 'miner14-blender.png').convert('RGBA'),
    }
    mounts = {
        '07': [(88, 184, .624, 0)],
        '14': [(24, 147, .62, 0), (24, 221, .62, 5)],
    }
    preview_w = 1200
    ship_left = 470
    boards = []
    for frame_no in range(COUNT):
        board = Image.new('RGBA', (preview_w, 368 * 2), (5, 9, 20, 255))
        for row, ship_no in enumerate(('07', '14')):
            ship = ships[ship_no].crop((0, 0, 704, 368))
            ship_origin = (ship_left, row * 368)
            for x, y, scale, phase in mounts[ship_no]:
                flame = frames[(frame_no + phase) % COUNT]
                if scale != 1:
                    flame = flame.resize((round(W * scale), round(H * scale)),
                                         Image.Resampling.LANCZOS)
                px = round(ship_left + x - PIVOT[0] * scale)
                py = round(row * 368 + y - PIVOT[1] * scale)
                board.alpha_composite(flame, (px, py))
            # The ship's nozzle covers the hot root of the independent FX.
            board.alpha_composite(ship, ship_origin)
        boards.append(board.convert('RGB'))
    boards[0].save(OUT / f'{NAME}-preview.png')
    palette = boards[0].quantize(colors=256)
    indexed = [b.quantize(palette=palette, dither=Image.Dither.NONE) for b in boards]
    indexed[0].save(OUT / f'{NAME}-preview.gif', save_all=True,
                    append_images=indexed[1:], duration=FRAME_MS, loop=0,
                    disposal=1, optimize=False)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    base = crop_concept()
    frames = [animate(base, i) for i in range(COUNT)]
    save_sheet(frames)
    preview(frames)
    metadata = {
        'source': SOURCE.name,
        'sourceCell': {'row': 2, 'column': 3},
        'frameSize': [W, H], 'pivot': list(PIVOT), 'columns': 4, 'rows': 6,
        'frameMs': FRAME_MS, 'file': f'{NAME}.png',
        'mounts': {'07': [[88, 184, .624, 0]],
                   '14': [[24, 147, .62, 0], [24, 221, .62, 5]]},
    }
    (OUT / f'{NAME}.json').write_text(json.dumps(metadata, indent=2) + '\n',
                                      encoding='utf-8')


if __name__ == '__main__':
    main()
