"""Verify placement of the 3 muzzle-flash clips inside house 1223 by compositing."""
import os, sys
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import _house_clean as hc

W, H = hc.W, hc.H
pax, pay = hc.pax, hc.pay
out = Image.open(os.path.join(hc.PROJ, 'build', 'Release', 'house_clean_4x.png')).convert('RGBA')
fax, fay, fvals = hc.anchor4('DefineSprite', 1222)
print('flash 1222 anchor4', fax, fay, 'png', Image.open(hc.frame_files(1222)[2]).size)
fl = Image.open(hc.frame_files(1222)[2]).convert('RGBA')
FL = [(0.8, -64.65, -43.65), (0.9, -35.85, -13.05), (1.0, -4.3, 24.15)]
comp = out.copy()
for s, tx, ty in FL:
    nw, nh = int(round(fl.width * s)), int(round(fl.height * s))
    simg = fl.resize((nw, nh), Image.LANCZOS)
    px = int(round(pax + 4.0 * tx - s * fax))
    py = int(round(pay + 4.0 * ty - s * fay))
    print('paste', (px, py, nw, nh))
    layer = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    layer.paste(simg, (px, py))
    comp = Image.alpha_composite(comp, layer)

ref = Image.open(hc.frame_files(1223)[0]).convert('RGBA')
import numpy as np
a = np.asarray(comp).astype(np.int32); b = np.asarray(ref).astype(np.int32)
d = np.abs(a[:, :, :3] - b[:, :, :3]).max(axis=2)
vis = (a[:, :, 3] > 100) | (b[:, :, 3] > 100)
diff = (d > 24) & vis
print('flash-composite diff pixels', int(diff.sum()))
ys, xs = np.where(diff)
if len(xs):
    print('bbox', xs.min(), xs.max(), ys.min(), ys.max())
comp2 = Image.new('RGBA', comp.size, (108, 98, 88, 255)); comp2.alpha_composite(comp)
comp2.convert('RGB').resize((717, 423), Image.LANCZOS).save(os.path.join(hc.PROJ, 'build', 'Release', 'house_with_flash_view.png'))