"""Create the independent blue-white particle layer for rocket-thrust23.

The motion is based on the supplied reference recording: particles leave the
cyan throat in short clumps, accelerate backward along the thrust axis, fan
out, and fade into a small number of detached sparks.
"""
from math import cos, exp, pi, sin, tau
from pathlib import Path
import json

import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parent
OUT = ROOT / 'renders' / 'exhaust'
COUNT = 24
FRAME_MS = 40
W, H = 448, 224
PIVOT = (426, 112)


def rng_for(frame, stream):
    return np.random.default_rng(90210 + frame * 271 + stream * 917)


def glow_dot(image, x, y, radius, color, alpha):
    """Draw one soft particle and its small white/cyan pixel-like core."""
    h, w = image.shape[:2]
    yy, xx = np.mgrid[:h, :w]
    distance = ((xx - x) ** 2 + (yy - y) ** 2) ** .5
    outer = np.exp(-((distance / max(radius * 2.5, 1.0)) ** 2)) * alpha * .28
    inner = np.exp(-((distance / max(radius, .7)) ** 2)) * alpha
    image[..., 0] += outer * color[0] + inner * min(color[0] + 80, 255)
    image[..., 1] += outer * color[1] + inner * min(color[1] + 80, 255)
    image[..., 2] += outer * color[2] + inner * min(color[2] + 80, 255)
    image[..., 3] += np.maximum(outer, inner)


def pixel_spark(image, x, y, size, color, alpha, rng):
    """Add an asymmetric four-point spark, like the low-resolution reference."""
    h, w = image.shape[:2]
    x, y = int(round(x)), int(round(y))
    if not (-size <= x < w + size and -size <= y < h + size):
        return
    yy, xx = np.mgrid[:h, :w]
    sx = max(size * (.7 + rng.random() * .65), .7)
    sy = max(size * (.55 + rng.random() * .55), .7)
    diamond = np.maximum(np.abs(xx - x) / sx, np.abs(yy - y) / sy)
    mask = np.clip(1.0 - diamond, 0, 1) ** 1.7 * alpha
    image[..., 0] += mask * color[0]
    image[..., 1] += mask * color[1]
    image[..., 2] += mask * color[2]
    image[..., 3] += mask


def frame_particles(frame):
    """Return one RGBA particle frame in the same local coordinates as fire."""
    particles = np.zeros((H, W, 4), dtype=np.float32)
    rng = rng_for(frame, 0)
    phase = tau * frame / COUNT

    # The reference has a dense cyan-white breakup zone at the flame's outer
    # edge. Emit several short-lived clumps from that zone instead of making a
    # uniform star field.
    for clump in range(6):
        birth = (clump / 7.0 + frame / COUNT * 1.22 + .13 * sin(clump)) % 1.0
        age = birth
        distance = 98 + age * 126 + 8 * sin(phase * 2 + clump)
        center_y = PIVOT[1] + 9 + 42 * sin(phase * 1.7 + clump * 1.91) * age
        center_x = PIVOT[0] - distance
        count = 5 + (clump % 4)
        for i in range(count):
            local = i / max(count - 1, 1) - .5
            x = center_x - local * (16 + 18 * age) + rng.normal(0, 2.4)
            y = center_y + local * (30 + 42 * age) + rng.normal(0, 4.8)
            size = (2.0 - 1.0 * age) * (0.7 + rng.random() * .62)
            color = (25 + int(45 * rng.random()),
                     185 + int(62 * rng.random()),
                     245 + int(10 * rng.random()))
            glow_dot(particles, x, y, size * 1.0, color, 72 + 58 * (1 - age))
            if rng.random() < .48:
                pixel_spark(particles, x, y, size * 1.1, (105, 235, 255),
                            75 + 85 * (1 - age), rng)

    # Detached sparks: they start close to the blue core and drift backward,
    # with stronger vertical scatter as they age. A few are deliberately large
    # and bright, matching the separate square-like particles in the recording.
    rng = rng_for(frame, 1)
    for i in range(27):
        birth = (i * .137 + frame / COUNT * 1.55 + rng.random() * .07) % 1.0
        age = birth
        x = PIVOT[0] - 48 - age * (115 + 54 * rng.random())
        x += 7 * sin(phase * 2 + i * 1.73)
        y = PIVOT[1] + 10 + (rng.random() - .5) * (24 + age * 94)
        y += sin(age * pi) * 12 * sin(i * 2.1 + phase)
        size = (.62 + (1 - age) * (.95 + 2.1 * (i % 7 == 0))) * (.8 + rng.random() * .5)
        brightness = (1 - age) ** .72
        color = (35 + int(65 * brightness), 190 + int(55 * brightness), 255)
        if i % 6 == 0:
            pixel_spark(particles, x, y, size * 1.15, (75, 225, 255),
                        105 * brightness, rng)
        else:
            glow_dot(particles, x, y, size, color, 105 * brightness)

    # A small blue-white breakup stream immediately outside the nozzle. It
    # flickers without becoming a second flame body.
    rng = rng_for(frame, 2)
    for i in range(17):
        x = PIVOT[0] - 10 - rng.random() * 82
        y = PIVOT[1] + 8 + rng.normal(0, 11 + (PIVOT[0] - x) * .08)
        radius = .65 + rng.random() * 1.5
        glow_dot(particles, x, y, radius, (35, 205, 255), 58 + rng.random() * 70)

    # Preserve the cyan hue when several particles overlap. A direct
    # per-channel exponential quickly clips all three channels to white; use
    # total intensity for the glow and reserve white for only the hottest
    # centers, matching the reference's blue field with sparse white sparks.
    raw = particles[..., :3]
    peak = raw.max(axis=2)
    intensity = 1.0 - np.exp(-peak / 560.0)
    white = np.clip((peak - 520.0) / 1050.0, 0, .5)
    cyan = np.array([.02, .52, .96], dtype=np.float32)
    color = cyan[None, None, :] * (1 - white[..., None]) + white[..., None]
    rgb = intensity[..., None] * color
    alpha = np.clip(1.0 - np.exp(-particles[..., 3:] / 520.0), 0, .54)
    rgba = np.concatenate((rgb, alpha), axis=2)
    image = Image.fromarray(np.clip(rgba * 255, 0, 255).astype('uint8'), 'RGBA')
    return image.filter(ImageFilter.GaussianBlur(.18))


def tile_sheet(frames):
    sheet = Image.new('RGBA', (4 * W, 6 * H))
    for i, frame in enumerate(frames):
        sheet.paste(frame, (i % 4 * W, i // 4 * H))
    sheet.save(OUT / 'rocket-thrust23-particles.png')
    palette = frames[0].convert('RGB').quantize(colors=256)
    indexed = [f.convert('RGB').quantize(palette=palette, dither=Image.Dither.NONE)
               for f in frames]
    indexed[0].save(OUT / 'rocket-thrust23-particles.gif', save_all=True,
                    append_images=indexed[1:], duration=FRAME_MS, loop=0,
                    disposal=1, optimize=False)


def preview(fire_frames, particle_frames):
    ships = {
        '07': Image.open(ROOT / 'renders' / 'miner07-blender.png').convert('RGBA'),
        '14': Image.open(ROOT / 'renders' / 'miner14-blender.png').convert('RGBA'),
    }
    mounts = {
        '07': [(88, 184, .624, 0)],
        '14': [(24, 147, .62, 0), (24, 221, .62, 5)],
    }
    preview_w, ship_left = 1200, 470
    boards = []
    for frame_no in range(COUNT):
        board = Image.new('RGBA', (preview_w, 736), (5, 9, 20, 255))
        for row, ship_no in enumerate(('07', '14')):
            for x, y, scale, phase in mounts[ship_no]:
                fire = fire_frames[(frame_no + phase) % COUNT]
                particles = particle_frames[(frame_no + phase) % COUNT]
                if scale != 1:
                    size = (round(W * scale), round(H * scale))
                    fire = fire.resize(size, Image.Resampling.LANCZOS)
                    particles = particles.resize(size, Image.Resampling.LANCZOS)
                pos = (round(ship_left + x - PIVOT[0] * scale),
                       round(row * 368 + y - PIVOT[1] * scale))
                board.alpha_composite(fire, pos)
                board.alpha_composite(particles, pos)
            ship = ships[ship_no].crop((0, 0, 704, 368))
            board.alpha_composite(ship, (ship_left, row * 368))
        boards.append(board.convert('RGB'))

    boards[0].save(OUT / 'rocket-thrust23-particles-preview.png')
    palette = boards[0].quantize(colors=256)
    indexed = [b.quantize(palette=palette, dither=Image.Dither.NONE) for b in boards]
    indexed[0].save(OUT / 'rocket-thrust23-particles-preview.gif', save_all=True,
                    append_images=indexed[1:], duration=FRAME_MS, loop=0,
                    disposal=1, optimize=False)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    fire_sheet = Image.open(OUT / 'rocket-thrust23.png').convert('RGBA')
    fire_frames = [fire_sheet.crop((i % 4 * W, i // 4 * H,
                                    i % 4 * W + W, i // 4 * H + H))
                   for i in range(COUNT)]
    particle_frames = [frame_particles(i) for i in range(COUNT)]
    tile_sheet(particle_frames)
    preview(fire_frames, particle_frames)
    metadata = {
        'layer': 'particles', 'base': 'rocket-thrust23',
        'frameSize': [W, H], 'pivot': list(PIVOT), 'columns': 4, 'rows': 6,
        'frameMs': FRAME_MS, 'file': 'rocket-thrust23-particles.png',
        'reference': 'bandicam 2026-12-26 02-24-32-983.mp4',
        'mounts': {'07': [[88, 184, .624, 0]],
                   '14': [[24, 147, .62, 0], [24, 221, .62, 5]]},
    }
    (OUT / 'rocket-thrust23-particles.json').write_text(
        json.dumps(metadata, indent=2) + '\n', encoding='utf-8')


if __name__ == '__main__':
    main()
