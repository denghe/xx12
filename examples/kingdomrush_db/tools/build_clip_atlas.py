"""Tile FFDec sprite-frame exports into a fixed-cell atlas + emit clip metadata.

The frame PNGs must all share one canvas size (FFDec guarantees this per sprite).

usage:
  python build_clip_atlas.py <class> <framesDir> <outPng> <cols> <labelsJson>
prints a C++ atlas entry and a clip table entry.
"""
import json, math, os, sys
from PIL import Image

cls, frames_dir, out_png, cols, labels_json = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5]

files = sorted((int(f.split('.')[0]), os.path.join(frames_dir, f))
               for f in os.listdir(frames_dir) if f.endswith('.png'))
files.sort()
count = len(files)
im0 = Image.open(files[0][1]).convert('RGBA')
cw, ch = im0.size
rows = math.ceil(count / cols)
atlas = Image.new('RGBA', (cw * cols, ch * rows), (0, 0, 0, 0))
for i, (_, path) in enumerate(files):
    im = Image.open(path).convert('RGBA')
    assert im.size == (cw, ch), (path, im.size, (cw, ch))
    atlas.paste(im, ((i % cols) * cw, (i // cols) * ch))
os.makedirs(os.path.dirname(out_png), exist_ok=True)
atlas.save(out_png)

# alpha bbox of the first frame -> where the feet sit inside the cell
px = im0.load()
minx, miny, maxx, maxy = cw, ch, -1, -1
for y in range(ch):
    for x in range(cw):
        if px[x, y][3] > 8:
            minx, maxx = min(minx, x), max(maxx, x)
            miny, maxy = min(miny, y), max(maxy, y)

print(f'// {cls}: {count} frames, cell {cw}x{ch}, cols {cols}, rows {rows}, bbox y[{miny}..{maxy}] bottom margin {ch - 1 - maxy}')
anchor = (maxy + 1 + 7) / ch  # keep the same 7px feet margin the old 49x44 atlas used
print(f'{{"{cls}", {cw}, {ch}, {cols}, {rows}, {count}, {anchor:.3f}f}},')

lab = json.load(open(labels_json))['sprites'].get(cls, {}).get('labels', {})
order = []
for k in sorted(lab, key=lambda s: int(s)):
    if not k.isdigit():
        continue
    name = lab[k]
    if name.endswith('End'):
        continue
    order.append((int(k), name))
starts = sorted(order)
clips = {}
for i, (start, name) in enumerate(starts):
    end = starts[i + 1][0] if i + 1 < len(starts) else count
    key = name.replace('thorn', 'x').replace('thor', 'x')
    if key.startswith('x') or key.endswith('Free'):
        continue
    if key in clips:
        continue
    clips[key] = (start, end - start)
want = ['walking', 'walkingUp', 'walkingDown', 'fighting', 'dead', 'idle']
parts = ', '.join(f'{{"{k}", {clips[k][0]}, {clips[k][1]}}}' for k in want if k in clips)
print(f'{{"{cls}", {{{parts}}}}},')
print('clips:', clips)
