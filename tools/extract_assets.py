import os
import subprocess
import numpy as np
from PIL import Image

FRAME_DIR = r'C:\Users\xx\AppData\Local\Temp\opencode\plane1_frames'
AUDIO_WAV = r'C:\Users\xx\AppData\Local\Temp\opencode\plane1_audio.wav'
OUT_DIR = r'C:\Codes\gemini1\assets'

for sub in ['hud', 'sprites', 'env', 'boss', 'audio']:
    os.makedirs(os.path.join(OUT_DIR, sub), exist_ok=True)

_frame_cache = {}
def load_frame(num):
    if num not in _frame_cache:
        path = os.path.join(FRAME_DIR, f'frame_{num:05d}.png')
        _frame_cache[num] = np.array(Image.open(path).convert('RGB'))
    return _frame_cache[num]

def cutout_black_bg(rgb, thresh=22, preserve_dark_interior=True, max_dark_blue=None):
    """Remove near-black (and optional dark-blue cave bg) exterior pixels using flood fill from border."""
    h, w, _ = rgb.shape
    r = rgb[:,:,0].astype(np.int32)
    g = rgb[:,:,1].astype(np.int32)
    b = rgb[:,:,2].astype(np.int32)
    mx = np.maximum(np.maximum(r, g), b)
    is_bg = mx < thresh
    if max_dark_blue is not None:
        # Dark blue cave dots: low R, low G, modest B
        is_cave_dot = (r < 28) & (g < 28) & (b < max_dark_blue)
        is_bg = is_bg | is_cave_dot

    if preserve_dark_interior:
        # Flood fill from image borders so dark interiors inside sprites stay opaque
        vis = np.zeros((h, w), dtype=bool)
        stack = []
        for x in range(w):
            if is_bg[0, x]: stack.append((0, x)); vis[0, x] = True
            if is_bg[h-1, x]: stack.append((h-1, x)); vis[h-1, x] = True
        for y in range(h):
            if is_bg[y, 0]: stack.append((y, 0)); vis[y, 0] = True
            if is_bg[y, w-1]: stack.append((y, w-1)); vis[y, w-1] = True
        while stack:
            cy, cx = stack.pop()
            for ny, nx in ((cy-1, cx), (cy+1, cx), (cy, cx-1), (cy, cx+1)):
                if 0 <= ny < h and 0 <= nx < w and not vis[ny, nx] and is_bg[ny, nx]:
                    vis[ny, nx] = True
                    stack.append((ny, nx))
        alpha = np.where(vis, 0, 255).astype(np.uint8)
    else:
        alpha = np.where(is_bg, 0, 255).astype(np.uint8)

    rgba = np.dstack([rgb, alpha])
    return rgba

def trim_rgba(rgba, pad=2):
    ys, xs = np.where(rgba[:,:,3] > 0)
    if len(xs) == 0:
        return rgba
    y0 = max(0, ys.min() - pad)
    y1 = min(rgba.shape[0], ys.max() + 1 + pad)
    x0 = max(0, xs.min() - pad)
    x1 = min(rgba.shape[1], xs.max() + 1 + pad)
    return rgba[y0:y1, x0:x1]

def save_rgba(arr, rel_path):
    full = os.path.join(OUT_DIR, rel_path)
    Image.fromarray(arr, 'RGBA').save(full)
    return arr

def save_rgb(arr, rel_path):
    full = os.path.join(OUT_DIR, rel_path)
    Image.fromarray(arr, 'RGB').save(full)
    return arr

print("1. Extracting HUD assets...")
# HUD base from frame 150 (cleanest, no IP selected, no slot level numbers, 2 blue HP segments -> we also clear HP lit segments)
f150 = load_frame(150)
hud_base = f150[854:1080, 0:1920].copy()
# Clear the score digits (y=870..900 -> local 16..46, x=940..1160) to pure black
hud_base[16:46, 940:1160] = 0
# Clear the lives digit after 'x' (x=222..255, y=882..916 -> local 28..62)
hud_base[28:62, 222:255] = 0
# Clear the 2 lit blue HP segments in hud_base by copying the unlit segments from right side (x=344..394 -> x=290..340)
# Actually let's check exact HP bar segment positions
save_rgb(hud_base, 'hud/hud_base.png')

# Extract HP bar lit segment (one slanted blue bar from frame 150)
hp_lit = cutout_black_bg(f150[888:924, 290:324], thresh=25, preserve_dark_interior=False)
save_rgba(hp_lit, 'hud/hp_seg_on.png')

# Extract HP bar unlit segment (to clear/draw unlit segments cleanly)
hp_unlit = cutout_black_bg(f150[888:924, 344:378], thresh=25, preserve_dark_interior=False)
save_rgba(hp_unlit, 'hud/hp_seg_off.png')

# Extract IP selected orange gem + highlight border from frame 510 slot 1 (x=136..214, y=948..1032)
f510 = load_frame(510)
ip_sel = cutout_black_bg(f510[946:1034, 134:216], thresh=25, preserve_dark_interior=True)
save_rgba(ip_sel, 'hud/ip_gem_selected.png')

# Extract all 7 preview hexagon icons & Chinese descriptions!
slot_info = [
    (1, 510),   # 提升速度
    (2, 855),   # 获取激光枪
    (3, 1200),  # 获取散弹枪
    (4, 1920),  # 获取箭枪
    (5, 3195),  # 猎人无人机
    (6, 6675),  # HP ++
    (7, 6810),  # 爆裂剑
]
for slot_id, fnum in slot_info:
    fr = load_frame(fnum)
    # Preview hexagon interior (x=714..858, y=920..1064)
    icon = cutout_black_bg(fr[920:1064, 714:858], thresh=18, preserve_dark_interior=True)
    save_rgba(icon, f'hud/slot_icon_{slot_id}.png')
    # Text box interior (x=900..1500, y=968..1020)
    txt = cutout_black_bg(fr[968:1020, 900:1500], thresh=35, preserve_dark_interior=False)
    save_rgba(txt, f'hud/slot_text_{slot_id}.png')

# Also slot 2 upgraded text ("激光枪升级") from frame 2760
f2760 = load_frame(2760)
txt2u = cutout_black_bg(f2760[968:1020, 900:1500], thresh=35, preserve_dark_interior=False)
save_rgba(txt2u, 'hud/slot_text_2_upg.png')

# Extract exact 0-9 pixel digits from score bar (24x25 each, padded cleanly)
# Positions: 944 + idx*27, y=872..897
digit_sources = {
    0: (9000, 0),
    1: (12600, 4),
    2: (360, 5),
    3: (9000, 5),
    4: (8040, 5),
    5: (8040, 3),
    6: (9000, 3),
    7: (9000, 4),
    8: (2400, 4),
    9: (12600, 3),
}
digits_sheet = np.zeros((26, 24 * 10, 4), dtype=np.uint8)
for d, (fnum, pos) in digit_sources.items():
    fr = load_frame(fnum)
    x0 = 943 + pos * 27
    crop = fr[872:898, x0:x0+24]
    rgba = cutout_black_bg(crop, thresh=80, preserve_dark_interior=False)
    digits_sheet[:, d*24:(d+1)*24] = rgba
save_rgba(digits_sheet, 'hud/digits_0_9.png')

print("2. Extracting Player & Weapon sprites...")
f2550 = load_frame(2550)
# Player ship (clean pure black background!)
ship = trim_rgba(cutout_black_bg(f2550[396:458, 1036:1180], thresh=20))
save_rgba(ship, 'sprites/player_ship.png')

# Option drone (top one from frame 2550)
drone = trim_rgba(cutout_black_bg(f2550[296:350, 1074:1168], thresh=20))
save_rgba(drone, 'sprites/option_drone.png')

# Big orange ring core (from frame 2550, pure black!)
ring_core = trim_rgba(cutout_black_bg(f2550[424:514, 1506:1604], thresh=20))
save_rgba(ring_core, 'sprites/enemy_ring_core.png')

# Player shield aura (from frame 10560)
f10560 = load_frame(10560)
shield = trim_rgba(cutout_black_bg(f10560[326:402, 570:722], thresh=20))
save_rgba(shield, 'sprites/player_shield.png')

# Hunter drone (purple circular drone from frame 10560, x=664..718, y=402..452)
hunter = trim_rgba(cutout_black_bg(f10560[400:454, 660:722], thresh=25))
save_rgba(hunter, 'sprites/hunter_drone.png')

# Laser bullet from frame 2400 (x=1265..1310, y=510..540)
f2400 = load_frame(2400)
laser = trim_rgba(cutout_black_bg(f2400[506:542, 1260:1316], thresh=30))
save_rgba(laser, 'sprites/bullet_laser.png')

# Arrow / crescent bullet from frame 11160 (x=1296..1342, y=424..470)
f11160 = load_frame(11160)
arrow = trim_rgba(cutout_black_bg(f11160[424:472, 1296:1346], thresh=28))
save_rgba(arrow, 'sprites/bullet_arrow.png')

# Spread bullet from frame 1500 (small bright blue orb x=1150..1186, y=490..522)
f1500 = load_frame(1500)
spread = trim_rgba(cutout_black_bg(f1500[490:524, 1152:1186], thresh=35))
save_rgba(spread, 'sprites/bullet_spread.png')

print("3. Extracting Enemy sprites...")
# Crescent fighter from frame 360 (x=1438..1516, y=292..352)
f360 = load_frame(360)
crescent = trim_rgba(cutout_black_bg(f360[292:352, 1438:1516], thresh=25, max_dark_blue=90))
save_rgba(crescent, 'sprites/enemy_crescent.png')

# Glowing orange orb from frame 360 (x=746..790, y=682..726)
orb_orange = trim_rgba(cutout_black_bg(f360[682:726, 746:790], thresh=25))
save_rgba(orb_orange, 'sprites/enemy_orb_orange.png')

# Bio-carrier from frame 1500 (x=1560..1708, y=586..738)
carrier = trim_rgba(cutout_black_bg(f1500[586:738, 1560:1708], thresh=25, max_dark_blue=70))
save_rgba(carrier, 'sprites/enemy_carrier.png')

# Green orb from frame 1500 (x=1326..1390, y=362..424)
green_orb = trim_rgba(cutout_black_bg(f1500[362:424, 1326:1390], thresh=25, max_dark_blue=70))
save_rgba(green_orb, 'sprites/enemy_green_orb.png')

# Green twin fighter from frame 3960 (x=1095..1165, y=484..554)
f3960 = load_frame(3960)
green_twin = trim_rgba(cutout_black_bg(f3960[484:554, 1095:1165], thresh=28, max_dark_blue=80))
save_rgba(green_twin, 'sprites/enemy_green_twin.png')

# Blue ground turret from frame 3960 (x=1514..1562, y=724..776)
turret = trim_rgba(cutout_black_bg(f3960[724:776, 1514:1562], thresh=28, max_dark_blue=80))
save_rgba(turret, 'sprites/enemy_turret_blue.png')

# Spawner mouth from frame 9000 (bottom center, x=772..940, y=718..792)
f9000 = load_frame(9000)
spawner = trim_rgba(cutout_black_bg(f9000[718:792, 772:940], thresh=28, max_dark_blue=80))
save_rgba(spawner, 'sprites/enemy_spawner_mouth.png')

# X-spinner from frame 7200 (x=1444..1536, y=60..154)
f7200 = load_frame(7200)
x_spin = trim_rgba(cutout_black_bg(f7200[58:156, 1442:1538], thresh=28, max_dark_blue=80))
save_rgba(x_spin, 'sprites/enemy_x_spinner.png')

# Orange crawler/scorpion from frame 7200 (x=1544..1652, y=236..298)
crawler = trim_rgba(cutout_black_bg(f7200[236:298, 1544:1652], thresh=28, max_dark_blue=80))
save_rgba(crawler, 'sprites/enemy_crawler.png')

# Armored gunship from frame 7200 (x=1632..1822, y=540..688)
gunship = trim_rgba(cutout_black_bg(f7200[540:688, 1632:1822], thresh=28, max_dark_blue=80))
save_rgba(gunship, 'sprites/enemy_gunship.png')

# Alien egg from frame 9840 (x=1756..1896, y=654..800)
f9840 = load_frame(9840)
egg = trim_rgba(cutout_black_bg(f9840[654:800, 1756:1896], thresh=28, max_dark_blue=80))
save_rgba(egg, 'sprites/enemy_egg.png')

# Spore orb (single glowing green-ring orange spore from frame 12600, x=440..494, y=220..274)
f12600 = load_frame(12600)
spore = trim_rgba(cutout_black_bg(f12600[218:276, 326:384], thresh=20))
save_rgba(spore, 'sprites/enemy_bullet_spore.png')

# Orange floating ring from frame 8400 (x=1498..1570, y=132..204)
f8400 = load_frame(8400)
orange_ring = trim_rgba(cutout_black_bg(f8400[132:204, 1498:1570], thresh=28, max_dark_blue=80))
save_rgba(orange_ring, 'sprites/enemy_orange_ring.png')

# Eye plant from frame 8400 (x=1474..1560, y=674..796)
eye_plant = trim_rgba(cutout_black_bg(f8400[674:796, 1474:1560], thresh=28, max_dark_blue=80))
save_rgba(eye_plant, 'sprites/enemy_eye_plant.png')

# Worm mid-boss segments from frame 6000!
f6000 = load_frame(6000)
worm_head = trim_rgba(cutout_black_bg(f6000[88:246, 1116:1248], thresh=28, max_dark_blue=80))
save_rgba(worm_head, 'sprites/worm_head.png')
worm_body = trim_rgba(cutout_black_bg(f6000[332:438, 1144:1252], thresh=28, max_dark_blue=80))
save_rgba(worm_body, 'sprites/worm_body.png')

# Explosion ring from frame 12900 (top one, pure black!)
f12900 = load_frame(12900)
expl = trim_rgba(cutout_black_bg(f12900[4:146, 1262:1410], thresh=24))
save_rgba(expl, 'sprites/explosion_ring.png')

# IP crystal pickup (use the crisp orange crystal from slot 1 center!)
ip_pick = trim_rgba(cutout_black_bg(f510[962:1018, 154:196], thresh=40))
save_rgba(ip_pick, 'sprites/ip_pickup.png')

print("4. Extracting Environment & Terrain textures...")
# Section 1 space floor strip from frame 1200 (y=754..854, x=0..1920)
f1200 = load_frame(1200)
# Take clean 512px wide section without explosions
space_floor = f1200[754:854, 100:612].copy()
save_rgb(space_floor, 'env/space_floor_tile.png')

# Space blue debris from frame 150
debris1 = trim_rgba(cutout_black_bg(f150[224:282, 1450:1530], thresh=20))
save_rgba(debris1, 'env/space_debris_1.png')

# Cave ceiling & floor vine strips from frame 2760 (cleanest cave entry!)
cave_ceil = f2760[0:76, 400:1424].copy()
save_rgb(cave_ceil, 'env/cave_ceiling_strip.png')
cave_floor = f2760[744:854, 400:1424].copy()
save_rgb(cave_floor, 'env/cave_floor_strip.png')

# Cave dark-blue dotted parallax background from frame 2760 (y=100..700, x=50..850 - clean no ship/enemies)
cave_bg = f2760[100:700, 50:850].copy()
# Remove the one small orange enemy dot around x=200..300 if any (mask out anything with R > 40 or G > 40)
non_bg = (cave_bg[:,:,0] > 35) | (cave_bg[:,:,1] > 35)
cave_bg[non_bg] = 0
save_rgb(cave_bg, 'env/cave_bg_tile.png')

# Cave rock fill texture from frame 8040 stalactite interior (x=880..1240, y=50..350)
f8040 = load_frame(8040)
cave_rock = f8040[60:316, 920:1176].copy() # 256x256 pure rock pattern!
save_rgb(cave_rock, 'env/cave_rock_tile.png')

# Floating cave platform tile from frame 7200 (x=320..1280, y=284..394)
cave_plat = cutout_black_bg(f7200[284:394, 300:1320], thresh=22, max_dark_blue=75)
save_rgba(cave_plat, 'env/cave_platform.png')

print("5. Extracting Boss (ZHI WU) assets...")
# Boss warning wireframe ("ZHI WU") from frame 10560 (pure black bg!)
boss_warn = trim_rgba(cutout_black_bg(f10560[408:762, 1550:1810], thresh=20))
save_rgba(boss_warn, 'boss/boss_warning.png')

# Giant green bio-plant boss body from frame 11160 (x=1140..1920, y=0..854)
# Note: in frame 11160, player ship & bullets are to the left of x=1450, wait: let's check x=1140..1920
# Actually in frame 11160 there is one blue bullet near x=1470, y=566 — let's use frame 12900? No, 12900 has explosions.
# Let's check frame 11160 vs 11220: or mask out bright blue player bullets (B > 180 and R < 100 and G < 100) from frame 11160!
boss_crop = f11160[0:854, 1140:1920].copy()
# Remove any stray player blue bullets (bright blue with low green)
is_pbullet = (boss_crop[:,:,2] > 160) & (boss_crop[:,:,1] < 120)
boss_crop[is_pbullet] = 0
# Also clear left side where player ship/drones might protrude (x < 130 in crop, y=300..650)
boss_crop[300:650, 0:150] = 0
boss_body = cutout_black_bg(boss_crop, thresh=18, preserve_dark_interior=True)
save_rgba(boss_body, 'boss/boss_body.png')

# Boss open red eye/mouth core from frame 12600 (x=1326..1448, y=322..496)
boss_core_crop = f12600[322:496, 1326:1448].copy()
# Remove bright orange/white explosion ring on left edge of core if any? Actually let's check a clean open-eye frame!
boss_core = cutout_black_bg(boss_core_crop, thresh=20, preserve_dark_interior=True)
save_rgba(boss_core, 'boss/boss_core_open.png')

# Boss 4-blade blue spinning shield from frame 11760 (x=1184..1628, y=144..580)
f11760 = load_frame(11760)
blade_crop = f11760[144:580, 1184:1628].copy()
# Keep only the blue/cyan/white blades (high B > 110, or bright cyan/white connected to blades)
b_mask = (blade_crop[:,:,2].astype(int) > 105) & ((blade_crop[:,:,2].astype(int) - blade_crop[:,:,1].astype(int)) > -20)
# Actually keep high B and exclude green boss body behind it
b_only = np.zeros((blade_crop.shape[0], blade_crop.shape[1], 4), dtype=np.uint8)
b_only[:,:,:3] = blade_crop
b_only[:,:,3] = np.where((blade_crop[:,:,2] > 105) & (blade_crop[:,:,0] < 210), 255, 0)
save_rgba(b_only, 'boss/boss_blade_shield.png')

print("6. Extracting BGM audio loops via ffmpeg...")
# Stage BGM: 10s to 170s (clean stereo WAV 44100/48000 Hz)
subprocess.run([
    'ffmpeg', '-y', '-v', 'warning', '-i', AUDIO_WAV,
    '-ss', '10', '-t', '160', '-acodec', 'pcm_s16le', '-ar', '44100', '-ac', '2',
    os.path.join(OUT_DIR, 'audio', 'bgm_stage.wav')
], check=True)
# Boss BGM: 182s to 213s
subprocess.run([
    'ffmpeg', '-y', '-v', 'warning', '-i', AUDIO_WAV,
    '-ss', '182', '-t', '31', '-acodec', 'pcm_s16le', '-ar', '44100', '-ac', '2',
    os.path.join(OUT_DIR, 'audio', 'bgm_boss.wav')
], check=True)

print("7. Generating sprite contact sheet preview...")
# Create a visual contact sheet of all extracted sprites to inspect
sheet = Image.new('RGBA', (1600, 1000), (20, 24, 36, 255))
items = [
    'sprites/player_ship.png', 'sprites/player_shield.png', 'sprites/option_drone.png',
    'sprites/hunter_drone.png', 'sprites/bullet_laser.png', 'sprites/bullet_arrow.png',
    'sprites/bullet_spread.png', 'sprites/ip_pickup.png',
    'sprites/enemy_crescent.png', 'sprites/enemy_orb_orange.png', 'sprites/enemy_ring_core.png',
    'sprites/enemy_carrier.png', 'sprites/enemy_green_orb.png', 'sprites/enemy_green_twin.png',
    'sprites/enemy_turret_blue.png', 'sprites/enemy_spawner_mouth.png', 'sprites/enemy_x_spinner.png',
    'sprites/enemy_crawler.png', 'sprites/enemy_gunship.png', 'sprites/enemy_egg.png',
    'sprites/enemy_bullet_spore.png', 'sprites/enemy_orange_ring.png', 'sprites/enemy_eye_plant.png',
    'sprites/worm_head.png', 'sprites/worm_body.png', 'sprites/explosion_ring.png',
    'boss/boss_warning.png', 'boss/boss_core_open.png', 'boss/boss_blade_shield.png',
    'hud/digits_0_9.png', 'hud/ip_gem_selected.png', 'hud/slot_icon_1.png', 'hud/slot_icon_6.png'
]
cx, cy, row_h = 16, 16, 0
for rel in items:
    im = Image.open(os.path.join(OUT_DIR, rel)).convert('RGBA')
    if im.width > 280 or im.height > 280:
        im.thumbnail((260, 260))
    if cx + im.width + 16 > 1600:
        cx = 16
        cy += row_h + 16
        row_h = 0
    if cy + im.height < 1000:
        sheet.alpha_composite(im, (cx, cy))
    cx += im.width + 16
    row_h = max(row_h, im.height)
sheet.save(r'C:\Users\xx\AppData\Local\Temp\opencode\assets_preview.png')
print("DONE! All assets extracted to", OUT_DIR)
