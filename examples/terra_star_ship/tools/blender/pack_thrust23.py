"""Pack Blender rocket-thrust renders into a transparent game atlas and GIF."""
from pathlib import Path

from PIL import Image

here = Path(__file__).resolve().parent
frames_dir = here.parent / 'renders' / 'exhaust' / 'blender-thrust23-frames'
out = here.parent / 'renders' / 'exhaust'
W, H = 448, 224
frames = []
for i in range(1, 25):
    path = frames_dir / f'blender-thrust23_{i:04d}.png'
    image = Image.open(path).convert('RGBA')
    if image.size != (W, H):
        raise ValueError(f'{path}: expected {(W, H)}, got {image.size}')
    frames.append(image)

sheet = Image.new('RGBA', (W * 4, H * 6))
for i, image in enumerate(frames):
    sheet.paste(image, (i % 4 * W, i // 4 * H))
sheet.save(out / 'blender-thrust23.png')

preview = []
for image in frames:
    p = Image.new('RGB', (W, H), '#050a18')
    p.paste(image, mask=image)
    preview.append(p)
palette = preview[0].quantize(colors=256)
indexed = [p.quantize(palette=palette, dither=Image.Dither.NONE) for p in preview]
indexed[0].save(out / 'blender-thrust23.gif', save_all=True,
                append_images=indexed[1:], duration=40, disposal=1,
                loop=0, optimize=False)
print('packed', out / 'blender-thrust23.png', out / 'blender-thrust23.gif')
