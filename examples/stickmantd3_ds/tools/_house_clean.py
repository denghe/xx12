"""Compose the clean house PNG (no muzzle flashes) from 4x child exports of sprite 1223."""
import glob, os, re, sys
from PIL import Image

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXP = os.path.join(PROJ, 'tools', 'export')
PNG4 = os.path.join(EXP, 'sprites4x')
SVG4 = os.path.join(EXP, 'svg4_key')


def frame_files(sid, prefix='DefineSprite'):
    if prefix == 'DefineShape':
        return [os.path.join(PNG4, f'{sid}.png')]
    d = os.path.join(PNG4, f'{prefix}_{sid}')
    fs = glob.glob(os.path.join(d, '*.png'))
    return sorted(fs, key=lambda p: int(os.path.basename(p)[:-4]))


def anchor4(prefix, sid):
    if prefix == 'DefineShape':
        d = SVG4
        svgs = [os.path.join(SVG4, f'{sid}.svg')]
    else:
        d = os.path.join(SVG4, f'{prefix}_{sid}')
        svgs = sorted(glob.glob(os.path.join(d, '*.svg')), key=lambda p: int(os.path.basename(p)[:-4]))
    txt = open(svgs[0], encoding='utf-8').read(600)
    m = re.search(r'height="([0-9.]+)px" width="([0-9.]+)px"', txt)
    g = re.search(r'<g transform="matrix\(([^)]+)\)"', txt)
    sw, sh = float(m.group(2)), float(m.group(1))
    vals = [float(v) for v in g.group(1).split(',')]
    tx, ty = vals[4], vals[5]
    png = frame_files(sid, prefix)[0]
    pw, ph = Image.open(png).size
    return tx + (pw - sw) / 2.0, ty + (ph - sh) / 2.0, vals


# children in 1223 local space (from swf_spritedump 1223): skips flash0..2 (d6/d8/d10)
# (depth, cid, prefix, sx, sy, tx, ty)
CHILDREN = [
    (1, 1063, 'DefineShape', 1.0, 0.3414, 153.95, 103.3),
    (2, 1221, 'DefineShape', 1.0, 1.0, 0.0, 0.0),
    (3, 1066, 'DefineShape', 1.0, 1.0, 17.7, 19.75),
    (4, 1067, 'DefineShape', 0.7681, 0.7681, -46.15, -46.3),
    (5, 1068, 'DefineShape', 0.875, 0.875, -15.45, -15.95),
]

pax, pay, _ = anchor4('DefineSprite', 1223)
pimg = Image.open(frame_files(1223)[0])
W, H = pimg.size
out = Image.new('RGBA', (W, H), (0, 0, 0, 0))
for depth, cid, prefix, sx, sy, tx, ty in CHILDREN:
    ax, ay, vals = anchor4(prefix, cid)
    fs = frame_files(cid, prefix)
    im = Image.open(fs[0]).convert('RGBA')
    if cid == 1063:
        # ground shadow shape: the SWF parent applies alpha 45/255, FFDec exports it opaque
        from PIL import ImageEnhance
        r, g, b, a = im.split()
        a = a.point(lambda v: int(v * 45 / 255))
        im = Image.merge('RGBA', (r, g, b, a))
    print('child', cid, 'png', im.size, 'anchor', ax, ay, 'mat', vals)
    # parent pixel = anchor_p + sx*(u - ax) + 4*tx  -> scaled image top-left at
    # (pax + 4*tx - sx*ax, pay + 4*ty - sy*ay)
    nw, nh = max(1, int(round(im.width * sx))), max(1, int(round(im.height * sy)))
    s = im.resize((nw, nh), Image.LANCZOS)
    px = int(round(pax + 4.0 * tx - sx * ax))
    py = int(round(pay + 4.0 * ty - sy * ay))
    layer = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    layer.paste(s, (px, py))
    out = Image.alpha_composite(out, layer)

out.save(os.path.join(PROJ, 'build', 'Release', 'house_clean_4x.png'))
print('house_clean_4x', out.size, 'parent anchor', pax, pay)

# compare against the FFDec-exported 1223 frame outside the flash regions
ref = pimg.convert('RGBA')
import numpy as np
a = np.asarray(out).astype(np.int32)
b = np.asarray(ref.convert('RGBA')).astype(np.int32)
# alpha-weighted colour difference on opaque pixels
vis = (a[:, :, 3] > 200) & (b[:, :, 3] > 200)
d = np.abs(a[:, :, :3] - b[:, :, :3]).max(axis=2)
diff = (d > 24) & vis
ys, xs = np.where(diff)
print('diff pixels', int(diff.sum()), 'of', int(vis.sum()))
if len(xs):
    print('bbox', xs.min(), xs.max(), ys.min(), ys.max())