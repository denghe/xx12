import os, re, glob, json
from PIL import Image
root = r'C:\Codes\xx12\examples\stickmantd3_ds\tools\export\svg_key'
pngroot = r'C:\Codes\xx12\examples\stickmantd3_ds\tools\export\sprites\sprites'
res = {}
for d in os.listdir(root):
    svgs = sorted(glob.glob(os.path.join(root, d, '*.svg')), key=lambda p: int(os.path.basename(p)[:-4]))
    if not svgs:
        continue
    txt = open(svgs[0], encoding='utf-8').read(800)
    m = re.search(r'height="([0-9.]+)px" width="([0-9.]+)px"', txt)
    g = re.search(r'<g transform="matrix\(1\.0, 0\.0, 0\.0, 1\.0, ([0-9.\-]+), ([0-9.\-]+)\)"', txt)
    if not (m and g):
        print('noparse', d)
        continue
    sw, sh = float(m.group(2)), float(m.group(1))
    tx, ty = float(g.group(1)), float(g.group(2))
    pngs = sorted(glob.glob(os.path.join(pngroot, d, '*.png')), key=lambda p: int(os.path.basename(p)[:-4]))
    if not pngs:
        print('nopng', d); continue
    pw, ph = Image.open(pngs[0]).size
    ax = tx + (pw - sw) / 2
    ay = ty + (ph - sh) / 2
    res[d] = {'anchor': [round(ax, 2), round(ay, 2)], 'png': [pw, ph], 'svg': [sw, sh], 'frames': len(pngs)}
json.dump(res, open(r'C:\Codes\xx12\examples\stickmantd3_ds\tools\export\anchors.json', 'w'), indent=1)
for k in sorted(res, key=lambda s: int(re.search(r'\d+', s).group())):
    print(k, res[k])
