import re, sys
import numpy as np
from PIL import Image

PROJ = r'C:\Codes\xx12\examples\stickmantd3_ds'
src = open(PROJ + r'\src\data_assets.h', encoding='utf-8').read()
m = re.search(r'\{ (\d+), (\d+), (\d+), ([0-9.]+)f, ([0-9.]+)f, ([0-9.]+)f \}, // 1477', src)
print('1477', m.groups())
W, H, ax, ay, ds = int(m.group(1)), int(m.group(2)), float(m.group(4)), float(m.group(5)), float(m.group(6))
im = Image.open(PROJ + r'\assets\sprites\s1477_0.png').convert('RGBA')
bg = Image.new('RGBA', im.size, (90, 140, 90, 255))
bg.alpha_composite(im)
bg.convert('RGB').resize((931, 724), Image.LANCZOS).save(PROJ + r'\build\Release\s1477_0_over_green.png')
a = np.asarray(im)
tlx = 322.9 - ax * 0.25
tly = 200.05 - ay * 0.25
print('tex TL stage', tlx, tly, 'tex size', im.size)


def reg(x0, y0, x1, y1):
    return a[int((y0 - tly) * 4):int((y1 - tly) * 4), int((x0 - tlx) * 4):int((x1 - tlx) * 4)]


r = reg(0, 176, 145, 344)
h = np.bincount(r[:, :, 3].ravel(), minlength=256)
print('panel tex region', r.shape, 'alpha>0 frac', round(float((r[:, :, 3] > 0).mean()), 4))
print('alpha hist nonzero top:', [(int(i), int(h[i])) for i in np.argsort(h)[::-1][:8]])
sel = r[:, :, 3] > 0
if sel.any():
    print('mean rgb where a>0', r[sel][:, :3].mean(axis=0), 'alpha mean', r[sel][:, 3].mean())
r2 = reg(10, 270, 140, 340)
u, c = np.unique(r2[:, :, 3], return_counts=True)
print('inner panel alpha uniq(top):', [(int(u[i]), int(c[i])) for i in np.argsort(c)[::-1][:8]])
print('inner rgb top:', [(tuple(int(v) for v in r2.reshape(-1, 4)[np.argmax(r2[:, :, 3].ravel() == u[i])]), int(u[i])) for i in np.argsort(c)[::-1][:5]])