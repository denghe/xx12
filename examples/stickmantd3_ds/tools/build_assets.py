"""Build runtime assets for stickmantd3_ds from FFDec exports + live captures."""
import os, json, glob, math, shutil, re
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXP = os.path.join(PROJ, 'tools', 'export')
OUT = os.path.join(PROJ, 'assets')
SPR = os.path.join(OUT, 'sprites')
os.makedirs(os.path.join(OUT, 'menu'), exist_ok=True)
os.makedirs(SPR, exist_ok=True)

anchor_tbl = json.load(open(os.path.join(EXP, 'anchors.json'), encoding='utf-8'))
PNG4 = os.path.join(EXP, 'sprites4x')
SVG4 = os.path.join(EXP, 'svg4_key')
def pngroot():
    return os.path.join(EXP, 'sprites', 'sprites')
def find_dir(sid, root=None):
    root = root or pngroot()
    for d in os.listdir(root):
        if d.startswith(f'DefineSprite_{sid}_') or d == f'DefineSprite_{sid}':
            return d
    raise KeyError(sid)
def frames_of(sid):
    d = os.path.join(pngroot(), find_dir(sid))
    fs = glob.glob(os.path.join(d, '*.png'))
    return sorted(fs, key=lambda p: int(os.path.basename(p)[:-4]))
def frames_of4(sid):
    try:
        d = os.path.join(PNG4, find_dir(sid, PNG4))
    except KeyError:
        return None
    fs = glob.glob(os.path.join(d, '*.png'))
    return sorted(fs, key=lambda p: int(os.path.basename(p)[:-4]))
def anchor_of(sid):
    try:
        d = find_dir(sid)
        return anchor_tbl[d]['anchor']
    except KeyError:
        fs = frames_of(sid)
        im = Image.open(fs[0])
        return [im.width / 2.0, im.height / 2.0]
def anchor4_of(sid, png_path):
    """Exact registration point of a 4x FFDec PNG, parsed from its frame-1 SVG header."""
    try:
        d = find_dir(sid, SVG4)
    except KeyError:
        im = Image.open(png_path)
        return im.width / 2.0, im.height / 2.0
    svgs = sorted(glob.glob(os.path.join(SVG4, d, '*.svg')), key=lambda p: int(os.path.basename(p)[:-4]))
    txt = open(svgs[0], encoding='utf-8').read(800)
    m = re.search(r'height="([0-9.]+)px" width="([0-9.]+)px"', txt)
    g = re.search(r'<g transform="matrix\([^,]+,[^,]+,[^,]+,[^,]+, ([0-9.\-]+), ([0-9.\-]+)\)"', txt)
    if not (m and g):
        im = Image.open(png_path)
        return im.width / 2.0, im.height / 2.0
    sw, sh = float(m.group(2)), float(m.group(1))
    tx, ty = float(g.group(1)), float(g.group(2))
    pw, ph = Image.open(png_path).size
    return tx + (pw - sw) / 2.0, ty + (ph - sh) / 2.0

# ---------------- enemy atlases ----------------
# name, wrapper, man, scale matrix (a,b,c,d), translate, frame variant
# FFDec flattens child MovieClips to their *current* frame, so two-frame helmet/head
# clips (DefineSprite 50 sword head, DefineSprite 254 gunner helmet) alternate black /
# red-crest / green between consecutive exported frames of the man timeline.  In the
# actual SWF these clips stop() on frame 1 (black silhouette); only Sparta mode sends
# the sword head to frame 2 (red-crested Spartan helmet).  We rebuild the normal
# atlases from the even (frame-1) poses and bake a separate Sparta sword atlas from
# the odd (frame-2) poses.
ENEMIES = [
    ('sword', 214, 213, (0.1016, 0.0, 0.0, 0.1016), (11.25, -2.0), 'normal'),
    ('sword_sparta', 214, 213, (0.1016, 0.0, 0.0, 0.1016), (11.25, -2.0), 'sparta'),
    ('gunner', 455, 454, (0.1151, 0.0, 0.0, 0.1151), (1.35, 2.65), 'normal'),
    ('jeep', 508, 507, (0.1131, 0.0, 0.0, 0.1131), (0.0, -1.8), 'normal'),
    ('tank', 522, 521, (0.2815, 0.0, 0.0, 0.2815), (7.5, -12.0), 'normal'),
    ('term', 547, 546, (0.13, 0.0, 0.0, 0.13), (21.75, 3.25), 'normal'),
    ('jet', 657, 656, (-0.0993, -0.0207, 0.0207, -0.0993), (0.05, 0.35), 'normal'),
    ('apache', 33, 32, (0.0971, 0.0, 0.0, 0.0971), (-16.45, -3.25), 'normal'),
    ('plane', 556, 555, (-0.084, 0.0, 0.0, 0.084), (0.0, 0.0), 'normal'),
    ('truck', 811, 810, (0.2879, 0.0, 0.0, 0.2879), (0.0, 0.0), 'normal'),
    ('mech', 632, 631, (1.0, 0.0, 0.0, 1.0), (-1.8, -39.5), 'normal'),
]

def clean_head_remap(raw, kind):
    """FFDec advances stopped 2-frame child clips while exporting a sprite timeline, so raw
    sword/gunner frames alternate between a clean silhouette (black head + white sword) and
    corrupted frames (red Spartan/green helmet or missing child).  For every non-empty
    corrupted frame pick the nearest clean frame whose lower-body silhouette matches; blank
    timeline frames (remove/gotoAndPlay actions) stay blank."""
    n = len(raw)
    masks = []
    empty = []
    clean = []
    for p in raw:
        im = Image.open(p).convert('RGBA').resize((96, 96), Image.BILINEAR)
        a = np.asarray(im).astype(np.int32)
        alpha = a[:, :, 3]
        maxa = int(alpha.max())
        nonempty = maxa > 3
        # include the semi-transparent fade-out frames of the dead clip: at low alpha the
        # colored helmet is still visible and must be classified as a corrupted frame too.
        vis = alpha > max(4, maxa // 8)
        if kind == 'sword':
            colored = int(((a[:, :, 0] > a[:, :, 1] + 12) & (a[:, :, 0] > a[:, :, 2] + 12) & vis).sum())
        else:
            colored = int((((np.abs(a[:, :, 0] - a[:, :, 1]) > 10) | (np.abs(a[:, :, 1] - a[:, :, 2]) > 10)) & vis).sum())
        bad = colored > 4
        masks.append(alpha > max(6, maxa // 4) if nonempty else np.zeros_like(alpha, dtype=bool))
        empty.append(not nonempty)
        clean.append(nonempty and not bad)
    ys, xs = np.where(np.any(masks, axis=0))
    y0, y1 = int(ys.min()), int(ys.max())
    leg_row = y0 + int((y1 - y0) * 0.68)
    def legs(i): return masks[i][leg_row:y1 + 1, :]
    remap = list(range(n))
    for i in range(n):
        if empty[i] or clean[i]:
            continue
        prev = next((j for j in range(i - 1, max(-1, i - 16), -1) if clean[j]), None)
        nxt = next((j for j in range(i + 1, min(n, i + 16)) if clean[j]), None)
        if prev is None and nxt is None:
            continue
        if prev is None:
            remap[i] = nxt
        elif nxt is None:
            remap[i] = prev
        else:
            dp = int((legs(i) != legs(prev)).sum())
            dn = int((legs(i) != legs(nxt)).sum())
            remap[i] = prev if dp <= dn else nxt
    return remap

def bake_enemy(name, wrap, man, M, T, cols, variant='normal'):
    # 4x supersampled source (FFDec -zoom 4, ~4K-wide man frames) is transformed in 4x
    # wrapper space and downsampled with Lanczos into a 2x runtime atlas cell.
    aw, ah = anchor_of(wrap)
    W, H = anchor_tbl[find_dir(wrap)]['png']
    acx, acy = anchor_of(man)
    raw4 = frames_of4(man)
    if raw4 is None:
        raw4 = frames_of(man)
    raw = raw4
    src = []
    if variant == 'normal' and name in ('sword', 'gunner'):
        remap = clean_head_remap(raw, name)
        src = [raw[remap[i]] for i in range(len(raw))]
    else:
        for i in range(len(raw)):
            if variant == 'sparta' and name.startswith('sword'):
                j = i | 1
                if j >= len(raw): j = i & ~1
                src.append(raw[j])
            else:
                src.append(raw[i])
    n = len(src)
    rows = (n + cols - 1) // cols
    SS = 2  # runtime cell supersampling factor (from 4x samples)
    W2, H2 = W * SS, H * SS
    W4, H4 = W * 4, H * 4
    atlas = Image.new('RGBA', (W2 * cols, H2 * rows), (0, 0, 0, 0))
    a, b, c, d = M
    det = a * d - b * c
    ia, ib, ic, id_ = d / det, -b / det, -c / det, a / det
    aw4, ah4 = aw * 4.0, ah * 4.0
    acx4, acy4 = acx * 4.0, acy * 4.0
    tx4, ty4 = T[0] * 4.0, T[1] * 4.0
    ca = ia; cb = ib; cc = acx4 + ia * (-aw4 - tx4) + ib * (-ah4 - ty4)
    cd = ic; ce = id_; cf = acy4 + ic * (-aw4 - tx4) + id_ * (-ah4 - ty4)
    for i, p in enumerate(src):
        im = Image.open(p).convert('RGBA')
        out4 = im.transform((W4, H4), Image.AFFINE, (ca, cb, cc, cd, ce, cf), resample=Image.BICUBIC)
        out = out4.resize((W2, H2), Image.LANCZOS)
        atlas.alpha_composite(out, ((i % cols) * W2, (i // cols) * H2))
    atlas.save(os.path.join(SPR, f'enemy_{name}.png'))
    return n, cols, rows, SS

# weapon / tower icons cropped from symbol 1576 (0..11 guns, 14..20 towers)
icon_dir = os.path.join(SPR, 'icons')
os.makedirs(icon_dir, exist_ok=True)
icon_frames = frames_of(1576)
for i, p in enumerate(icon_frames):
    im = Image.open(p).convert('RGBA')
    bb = im.getbbox()
    if bb:
        ic = im.crop(bb)
    else:
        ic = Image.new('RGBA', (8, 8), (0, 0, 0, 0))
    ic.save(os.path.join(icon_dir, f'icon_{i}.png'))

enemy_meta = {}
for name, wrap, man, M, T, variant in ENEMIES:
    nw, nh = anchor_tbl[find_dir(wrap)]['png']
    cols = max(1, min(10, 2400 // max(1, nw)))
    n, cols, rows, ss = bake_enemy(name, wrap, man, M, T, cols, variant)
    ax, ay = anchor_of(wrap)
    enemy_meta[name] = dict(w=nw * ss, h=nh * ss, cols=cols, rows=rows, count=n, ax=ax * ss, ay=ay * ss, downscale=1.0 / ss)
    print('enemy', name, enemy_meta[name], flush=True)

# ---------------- composed 4x sprites (children re-assembled from shape exports) ----------------
def shape_anchor4(cid):
    """Registration point (4x px) of a single-shape FFDec export in sprites4x/<cid>.png."""
    im = Image.open(os.path.join(PNG4, f'{cid}.png'))
    txt = open(os.path.join(SVG4, f'{cid}.svg'), encoding='utf-8').read(600)
    m = re.search(r'height="([0-9.]+)px" width="([0-9.]+)px"', txt)
    g = re.search(r'<g transform="matrix\(([^)]+)\)"', txt)
    sw, sh = float(m.group(2)), float(m.group(1))
    vals = [float(v) for v in g.group(1).split(',')]
    return vals[4] + (im.width - sw) / 2.0, vals[5] + (im.height - sh) / 2.0

def compose_sprite_layers(sid, canvas_png, layers):
    """Re-assemble a sprite from its shape children: [(cid, sx, sy, tx, ty[, alpha]), ...] in parent local space."""
    pax, pay = anchor4_of(sid, canvas_png)
    W, H = Image.open(canvas_png).size
    out = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    for lay in layers:
        cid, sx, sy, tx, ty = lay[:5]
        la = lay[5] if len(lay) > 5 else 1.0
        ax, ay = shape_anchor4(cid)
        im = Image.open(os.path.join(PNG4, f'{cid}.png')).convert('RGBA')
        if la < 1.0:
            # The SWF applies the parent clip's alpha to the baked shadow shape; FFDec
            # exports that shape opaque, so restore its translucency here.
            arr = np.asarray(im).astype(np.float32)
            arr[:, :, 3] *= la
            im = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), 'RGBA')
        nw, nh = max(1, int(round(im.width * sx))), max(1, int(round(im.height * sy)))
        s = im.resize((nw, nh), Image.LANCZOS) if (nw, nh) != im.size else im
        layer = Image.new('RGBA', (W, H), (0, 0, 0, 0))
        layer.paste(s, (int(round(pax + 4.0 * tx - sx * ax)), int(round(pay + 4.0 * ty - sy * ay))))
        out = Image.alpha_composite(out, layer)
    return out

COMPOSED = {
    # 1223 house: same layers as the SWF, minus the flash0..2 sub-clips (sprite 1222) which FFDec bakes into its frame.
    # Shape 1063 is the ground shadow: raw sprite 1223 has it at alpha 45/255, while the FFDec shape PNG is opaque.
    1223: [(1063, 1.0, 0.3414, 153.95, 103.3, 45.0 / 255.0), (1221, 1.0, 1.0, 0.0, 0.0), (1066, 1.0, 1.0, 17.7, 19.75),
           (1067, 0.7681, 0.7681, -46.15, -46.3), (1068, 0.875, 0.875, -15.45, -15.95)],
    # 1051 background without the sun child (1047): the menu sets bkg.sun._alpha = 0, so rays/disc must not be baked in
    1051: [(1042, 1.0, 1.0, 0.0, -300.0), (1049, 1.0, 1.0, -1.6, -125.9)],
}

# ---------------- static sprites copied for runtime ----------------
STATIC = [
    (1051, 1), (1514, 3), (1223, 1), (1232, 6), (1299, 9), (1539, 2),
    (1519, 1), (1524, 1), (1534, 1), (1541, 1), (1586, 2), (1374, 1),
    (1777, 1), (1576, 21), (1577, 24), (1477, 6), (1511, 11),
    (40, 1), (478, 1), (241, 2), (245, 1), (248, 1), (692, 56), (232, 165),
    (674, 32), (789, 1), (782, 1), (589, 38), (658, 1), (525, 1), (560, 1),
    (548, 1), (549, 1), (562, 1), (564, 1), (458, 1), (461, 1), (463, 1), (465, 1),
    (1588, 1), (1734, 1), (1717, 1), (1600, 2), (1780, 1), (1782, 1), (1783, 1),
    (1785, 1), (1789, 1), (1555, 1), (1510, 11),
    # effects / gore bits / satellite ring / bullet hole (sampled at 4x)
    (662, 65), (467, 1), (469, 1), (471, 1), (473, 1), (475, 1), (477, 1), (675, 1), (587, 1),
    # frame 2 intro after clicking PLAY: ground, STORM logo fade, house wrapper, Kongregate ants logo (4x)
    (1061, 1), (1127, 27), (1094, 18), (1093, 138),
    # main-menu live bits: muzzle flash sprite (1222) and the mini ant animation (1410) shown in the red square
    (1222, 8), (1410, 69),
    # shop shelf icons (1733 has 12 gun frames + 2 empty + 7 tower frames)
    (1733, 21),
    # main-menu page 2 minigame buttons: frame 1 locked, frame 2 active label (1477 instance transforms)
    (1420, 2), (1423, 2), (1427, 2), (1430, 2), (1433, 2), (1437, 2),
]
static_meta = {}
for sid, n in STATIC:
    try:
        fs4 = frames_of4(sid)
        if fs4:
            fs = fs4[:n]
            ax, ay = anchor4_of(sid, fs[0])
            pw, ph = Image.open(fs[0]).size
            for i, p in enumerate(fs):
                dst = os.path.join(SPR, f's{sid}_{i}.png')
                if sid in COMPOSED:
                    compose_sprite_layers(sid, p, COMPOSED[sid]).save(dst)
                else:
                    shutil.copyfile(p, dst)
                if sid == 245:
                    # FFDec exports the blurred puffdust bitmap on an opaque black background;
                    # un-premultiply luminance into a soft alpha cloud (beige RGB on transparent).
                    import numpy as np
                    arr = np.asarray(Image.open(dst).convert('RGB')).astype(np.float32)
                    lum = np.maximum(arr.max(axis=2) - 1.0, 0.0)
                    alpha = np.clip(lum / 108.0, 0.0, 1.0)
                    rgb = np.zeros_like(arr)
                    nz = lum > 0.5
                    rgb[nz] = np.clip(arr[nz] * (108.0 / lum[nz, None]), 0, 255)
                    out = np.dstack([rgb, alpha * 255.0]).astype(np.uint8)
                    Image.fromarray(out, 'RGBA').save(dst)
        else:
            d = find_dir(sid)
            fs = frames_of(sid)[:n]
            ax, ay = anchor_tbl[d]['anchor']
            pw, ph = anchor_tbl[d]['png']
            for i, p in enumerate(fs):
                im = Image.open(p).convert('RGBA')
                if im.size != (pw, ph):
                    pw, ph = im.size
                im.save(os.path.join(SPR, f's{sid}_{i}.png'))
    except Exception as e:
        print('skip static', sid, e); continue
    static_meta[str(sid)] = dict(w=pw, h=ph, count=len(fs), ax=ax, ay=ay, downscale=(0.25 if fs4 else 1.0))
    print('static', sid, static_meta[str(sid)], '4x' if fs4 else '1x')

# ---------------- shop panel cleanup ----------------
# 1734 carries a baked pistol icon; erase only the inner fill so it becomes the reusable
# clean shelf tile (1730) while keeping the original rounded border and its alpha.
tile4 = Image.open(os.path.join(SPR, 's1734_0.png')).convert('RGBA')
tarr = np.asarray(tile4).copy()
tarr[70:180, 50:205] = (50, 53, 53, 199)
Image.fromarray(tarr, 'RGBA').save(os.path.join(SPR, 's1730_0.png'))
static_meta['1730'] = dict(w=307, h=222, count=1, ax=153.5, ay=111.0, downscale=0.25)

# 1777 bakes a placeholder pistol into every shelf cell and both loadout boxes; clear those
# regions to the panel fill so runtime draws the real tiles / icons / hover scales.
p1777 = Image.open(os.path.join(SPR, 's1777_0.png')).convert('RGBA')
a1777 = np.asarray(p1777).copy()
def _tp1777(x, y):
    return int(round(976.1 + (x - 221.85) * 4)), int(round(809.9 + (y - 216.45) * 4))
def _clean1777(x0, y0, x1, y1):
    px0, py0 = _tp1777(x0, y0)
    px1, py1 = _tp1777(x1, y1)
    a1777[max(0, py0):py1, max(0, px0):px1] = (106, 106, 106, 206)
for _r in range(3):
    for _c in range(4):
        _cx = [212.9, 272.9, 332.9, 392.9][_c]
        _cy = [99.85, 149.85, 199.85][_r]
        _clean1777(_cx - 27, _cy - 21, _cx + 27, _cy + 21)
_clean1777(21, 285, 99, 346)
_clean1777(98, 298, 161, 347)
Image.fromarray(a1777, 'RGBA').save(os.path.join(SPR, 's1777_0.png'))

# 1477 page 2 bakes the minigame buttons in their frame-1 "LOCKED" state. The SWF starts
# every minigame unlocked (minigames[i]=2 -> button gotoAndStop(2) black active label), so
# clear the baked LOCKED rows to the translucent white panel fill and let runtime overlay
# the exported frame-2 mini button sprites (1420/1423/1427/1430/1433/1437).
p1477 = Image.open(os.path.join(SPR, 's1477_1.png')).convert('RGBA')
a1477 = np.asarray(p1477).copy()
for _cy in (176.0, 201.6, 226.6, 252.4, 279.0, 306.9):
    _py = int(round(804.4 + (_cy - 200.05) * 4.0))
    a1477[max(0, _py - 48):_py + 48, 990:1254] = (255, 255, 255, 124)
Image.fromarray(a1477, 'RGBA').save(os.path.join(SPR, 's1477_1.png'))

# ---------------- menu pages from live captures ----------------
menu_src = os.path.join(EXP, 'live_menu')
menu_map = {'menu1': 'menu70.png', 'menu2': 'menu_p2.png', 'menu3': 'menu_p3.png',
            'menu4': 'menu_p4.png', 'menu5': 'menu_p5.png', 'menu6': 'menu_p6.png'}
for k, f in menu_map.items():
    im = Image.open(os.path.join(menu_src, f)).convert('RGBA')
    im.save(os.path.join(OUT, 'menu', k + '.png'))
# loading screen: high-res FFDec -zoom 4 main-timeline frame 1 when available
load4 = os.path.join(EXP, 'frames4x', '1.png')
if os.path.exists(load4):
    im = Image.open(load4).convert('RGBA')
    if im.size == (2600, 1600):
        arr = np.asarray(im).copy()
        # replace FFDec's black ad placeholder with the panel colour + 4x ad text overlay
        arr[512:1512, 704:1904, :3] = (193, 190, 187)
        arr[512:1512, 704:1904, 3] = 255
        # erase baked "0%" placeholder (dynamic percent is drawn by the game)
        arr[328*4:390*4, 10*4:95*4, :3] = (93, 85, 77)
        arr[328*4:390*4, 10*4:95*4, 3] = 255
        im = Image.fromarray(arr, 'RGBA')
        ad5 = os.path.join(PNG4, 'DefineSprite_1135', '1.png')
        if os.path.exists(ad5):
            ad = np.asarray(Image.open(ad5).convert('RGBA')).astype(np.float32)
            ad[:, :, 3] *= 59.0 / 256.0   # parent alphaMultTerm in the SWF
            im.alpha_composite(Image.fromarray(np.clip(ad, 0, 255).astype(np.uint8), 'RGBA'),
                               (int(round(236.5 * 4)), int(round(176.25 * 4))))
    im.save(os.path.join(OUT, 'menu', 'load.png'))
else:
    Image.open(os.path.join(EXP, 'images', 'frames', '1.png')).convert('RGBA').save(os.path.join(OUT, 'menu', 'load.png'))
Image.open(os.path.join(EXP, 'images', 'frames', '2.png')).convert('RGBA').save(os.path.join(OUT, 'menu', 'load2.png'))

# ---------------- cheap button background for buy/inventory ----------------
def rounded_btn(w=50, h=39):
    im = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((1, 1, w - 2, h - 2), radius=7, fill=(138, 138, 138, 255), outline=(72, 72, 72, 255), width=2)
    return im
rounded_btn(50, 39).save(os.path.join(SPR, 'btn_small.png'))
rounded_btn(82, 62).save(os.path.join(SPR, 'btn_gun.png'))
# dark info panel
im = Image.new('RGBA', (252, 134), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
d.rounded_rectangle((0, 0, 251, 133), radius=2, fill=(50, 50, 50, 255), outline=(28, 28, 28, 255), width=2)
im.save(os.path.join(SPR, 'info_panel.png'))

# ---------------- write data_assets.h ----------------
def fnum(x): return f'{x:.2f}f'
with open(os.path.join(PROJ, 'src', 'data_assets.h'), 'w', encoding='utf-8') as f:
    f.write('// Generated by tools/build_assets.py from FFDec exports (stickmantd3.swf).\n#pragma once\n\n')
    f.write('namespace st {\nstruct SpriteInfo { int w, h, count; float ax, ay, downscale; };\n')
    f.write('struct EnemyAtlasInfo { const char* name; int w, h, cols, rows, count; float ax, ay, downscale; };\n\n')
    f.write('inline constexpr EnemyAtlasInfo kEnemyAtlas[] = {\n')
    for name, _, _, _, _, _v in ENEMIES:
        m = enemy_meta[name]
        f.write(f'    {{ "{name}", {m["w"]}, {m["h"]}, {m["cols"]}, {m["rows"]}, {m["count"]}, {fnum(m["ax"])}, {fnum(m["ay"])}, {fnum(m["downscale"])} }},\n')
    f.write('};\n\n')
    f.write('inline constexpr int kEnemyAtlasCount = sizeof(kEnemyAtlas)/sizeof(kEnemyAtlas[0]);\n\n')
    order = sorted(static_meta.items(), key=lambda kv: int(kv[0]))
    f.write('inline constexpr int kSpriteIds[] = {\n    ')
    f.write(', '.join(sid for sid, _ in order))
    f.write('\n};\n\n')
    f.write('inline constexpr SpriteInfo kSprites[] = {\n')
    for sid, d in order:
        f.write(f'    {{ {d["w"]}, {d["h"]}, {d["count"]}, {fnum(d["ax"])}, {fnum(d["ay"])}, {fnum(d.get("downscale", 1.0))} }}, // {sid}\n')
    f.write('};\n}\n')
print('done')
