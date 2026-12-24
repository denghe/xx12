"""Compose bkg 1051 without its sun child (1047) for the main menu (SWF sets bkg.sun._alpha = 0)."""
import os, sys, glob, re
from PIL import Image
import numpy as np

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXP = os.path.join(PROJ, 'tools', 'export')
PNG4 = os.path.join(EXP, 'sprites4x')
SVG4 = os.path.join(EXP, 'svg4_key')


def shape_anchor4(sid):
    png = os.path.join(PNG4, f'{sid}.png')
    im = Image.open(png)
    txt = open(os.path.join(SVG4, f'{sid}.svg'), encoding='utf-8').read(600)
    m = re.search(r'height="([0-9.]+)px" width="([0-9.]+)px"', txt)
    g = re.search(r'<g transform="matrix\(([^)]+)\)"', txt)
    sw, sh = float(m.group(2)), float(m.group(1))
    vals = [float(v) for v in g.group(1).split(',')]
    return vals[4] + (im.width - sw) / 2.0, vals[5] + (im.height - sh) / 2.0, im.size


# 1051 anchor (4x canvas px) and size
pax, pay = 1387.2, 2176.1
W, H = Image.open(os.path.join(PNG4, 'DefineSprite_1051', '1.png')).size
out = Image.new('RGBA', (W, H), (0, 0, 0, 0))
for sid, tx, ty in [(1042, 0.0, -300.0), (1049, -1.6, -125.9)]:
    ax, ay, sz = shape_anchor4(sid)
    im = Image.open(os.path.join(PNG4, f'{sid}.png')).convert('RGBA')
    px = int(round(pax + 4.0 * tx - ax))
    py = int(round(pay + 4.0 * ty - ay))
    print('paste', sid, (px, py), im.size)
    layer = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    layer.paste(im, (px, py))
    out = Image.alpha_composite(out, layer)

out.save(os.path.join(PROJ, 'build', 'Release', 'bkg_nosun_4x.png'))
ref = Image.open(os.path.join(PNG4, 'DefineSprite_1051', '1.png')).convert('RGBA')
a = np.asarray(out).astype(np.int32); b = np.asarray(ref).astype(np.int32)
d = np.abs(a[:, :, :3] - b[:, :, :3]).max(axis=2)
vis = (a[:, :, 3] > 40) | (b[:, :, 3] > 40)
diff = (d > 12) & vis
print('diff pixels', int(diff.sum()), 'of', int(vis.sum()))
ys, xs = np.where(diff)
if len(xs):
    print('bbox 4x', xs.min(), xs.max(), ys.min(), ys.max())