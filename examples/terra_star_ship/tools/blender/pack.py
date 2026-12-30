"""Pack 24 transparent Cycles renders into a game sheet and a looping GIF."""
import argparse
from pathlib import Path

from PIL import Image

here = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('frames', nargs='?', type=Path, default=here / 'frames')
parser.add_argument('--ship', default='14', help='Body or body-drill number, e.g. 07 or 07-14')
args = parser.parse_args()
parts = args.ship.split('-')
if len(parts) > 2 or not all(len(n) == 2 and n.isdecimal() for n in parts):
    parser.error('Use a two-digit ship number or a pair such as 07-14')
name = 'miner' + args.ship
frames = args.frames
out = here.parent / 'renders'
out.mkdir(exist_ok=True)
w, h = 704, 368
padding = 8
sheet = Image.new('RGBA', (4 * w, 6 * h))
preview = []
for i in range(24):
    path = frames / f'{name}_{i+1:04d}.png'
    with Image.open(path) as image:
        if image.mode != 'RGBA' or image.size != (w, h):
            raise ValueError(f'{path}: expected {w}x{h} RGBA')
        # Reserve fully transparent texels for DrawOutline, including antialiased edges.
        bbox = image.getchannel('A').getbbox()
        if not bbox or min(bbox[0], bbox[1], w - bbox[2], h - bbox[3]) < padding:
            raise ValueError(f'{path}: alpha must stay inside {padding}px padding, got {bbox}')
        sheet.paste(image, (i % 4 * w, i // 4 * h))
        frame = Image.new('RGB', (w, h), '#050a18')
        frame.paste(image, mask=image)
        preview.append(frame)

sheet.save(out / f'{name}-blender.png')
palette = preview[0].quantize(colors=256)
gif = [im.quantize(palette=palette, dither=Image.Dither.NONE) for im in preview]
gif[0].save(out / f'{name}-blender.gif', save_all=True, append_images=gif[1:],
            duration=20, disposal=1, loop=0, optimize=False)
