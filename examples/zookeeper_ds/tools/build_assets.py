#!/usr/bin/env python3
"""Build runtime assets for the C++ Zookeeper port from a JPEXS FFDec export.

Usage: python build_assets.py [ffdec_export_dir] [out_assets_dir]
Requires: Pillow, numpy, ffmpeg (with libopus) on PATH.
Sounds are trimmed of MP3 encoder-delay silence and encoded as Ogg Opus (24 kbps mono).
"""
import os, sys, shutil, subprocess, glob

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.environ.get('TEMP', '.'), 'zk_tools', 'ff', 'export')
DST = sys.argv[2] if len(sys.argv) > 2 else os.path.join(HERE, '..', 'assets')
IMG = os.path.join(DST, 'img')
SND = os.path.join(DST, 'snd')

def shape(i): return os.path.join(SRC, 'shapes', f'{i}.png')
def sprite(i, frame): return os.path.join(SRC, 'sprites', f'DefineSprite_{i}', f'{frame}.png')
def frame(i): return os.path.join(SRC, 'frames', f'{i}.png')
def button(i, st): return os.path.join(SRC, 'buttons', f'DefineButton2_{i}', {'up':'1_up.png','over':'2_over.png','down':'3_down.png'}[st])

COPY = {}
# --- opening / title
COPY['robot_logo.png'] = shape(57)
COPY['title_bg.png'] = shape(59)
COPY['title_paper.png'] = shape(62)
COPY['title_logo.png'] = shape(111)
COPY['title_strip.png'] = sprite(80, 1)
for name, bid in [('btn_start', 98), ('btn_howto', 103), ('btn_story', 108), ('btn_hiscore', 116)]:
    for st in ('up', 'over', 'down'):
        COPY[f'{name}_{st}.png'] = button(bid, st)
COPY['btn_credit_up.png'] = button(121, 'up')
# --- static pages
COPY['page_howto1.png'] = frame(68)
COPY['page_howto2.png'] = frame(69)
COPY['page_credit.png'] = frame(80)
for i in range(1, 29):
    COPY[f'story_{i:02d}.png'] = sprite(272, i)
# --- game board / HUD
COPY['board_bg.png'] = shape(285)
COPY['game_frame.png'] = shape(364)
COPY['hud_scorebox.png'] = shape(366)
COPY['hud_logo.png'] = shape(371)
COPY['hud_time.png'] = shape(448)
COPY['bar_bg.png'] = shape(230)
COPY['bar_light.png'] = sprite(441, 1)
COPY['bar_red.png'] = shape(444)
COPY['bar_yellow.png'] = shape(443)
COPY['pause_active.png'] = shape(184)
for name, bid in [('hud_sound', 449), ('hud_pause', 450), ('hud_quit', 455)]:
    for st in ('up', 'over', 'down'):
        COPY[f'{name}_{st}.png'] = button(bid, st)
# checker icons: animal order in HUD: checker1=monkey(377), 2=panda(397), 3=giraffe(402), 4=hippo(382),
# 5=elephant(392), 6=croc(407), 7=lion(412), 8=zkeeper(387); frame1=dim, frame2=colored
checker_shapes = {1:(374,376), 2:(394,396), 3:(399,401), 4:(379,381), 5:(389,391), 6:(404,406), 7:(409,411), 8:(384,386)}
for a,(dim,col) in checker_shapes.items():
    COPY[f'checker_{a}_dim.png'] = shape(dim)
    COPY[f'checker_{a}_col.png'] = shape(col)
# tiny digits (cnum / lvupnum)
tiny = {0:434, 1:414, 2:418, 3:420, 4:422, 5:424, 6:426, 7:428, 8:430, 9:432}
for d,sid in tiny.items():
    COPY[f'tiny_{d}.png'] = shape(sid)
COPY['tiny_20.png'] = shape(435)
COPY['tiny_dash.png'] = shape(416)
COPY['tiny_inf.png'] = shape(437)
# faces: animal 1..8: nom, sup, blink, mad
faces = {
 1:(287,289,291,295), 2:(298,300,302,304), 3:(307,309,311,313), 4:(316,318,320,322),
 5:(325,327,329,331), 6:(334,336,338,340), 7:(343,345,347,349), 8:(352,189,191,354),
}
for a,(nom,sup,blink,mad) in faces.items():
    COPY[f'face_{a}_nom.png'] = shape(nom)
    COPY[f'face_{a}_sup.png'] = shape(sup)
    COPY[f'face_{a}_blink.png'] = shape(blink)
    COPY[f'face_{a}_mad.png'] = shape(mad)
COPY['rays.png'] = shape(293)
COPY['focus_corners.png'] = shape(360)
COPY['special_tile.png'] = shape(154)
COPY['special_vanish.png'] = shape(156)
for k, sid in enumerate([159,161,163,165,167,169,171], 1):
    COPY[f'koma_{k}.png'] = shape(sid)
# score popup digits: 1..9,0
popd = {1:33,2:35,3:37,4:39,5:41,6:43,7:45,8:47,9:49,0:51}
for d, sid in popd.items():
    COPY[f'pop_{d}.png'] = shape(sid)
# level up
COPY['lvlup_banner.png'] = shape(457)
COPY['lvlup_level.png'] = shape(460)
for i, sid in enumerate([462,464,466,468,470,472,474,476,478,480], 1):
    COPY[f'lvlup_num_{i}.png'] = shape(sid)
COPY['lvlup_row1.png'] = sprite(482, 1)
COPY['lvlup_row2.png'] = sprite(483, 1)
# pause / quit overlays
for i in range(1, 8):
    COPY[f'pause_{i}.png'] = sprite(490, i)
for i in range(1, 14):
    COPY[f'quit_{i:02d}.png'] = sprite(492, i)
# game over
COPY['go_bubble.png'] = shape(493)
COPY['go_zookeeper.png'] = shape(498)
COPY['go_boss.png'] = shape(236)
for i in range(1, 11):
    COPY[f'go_arm_{i:02d}.png'] = sprite(234, i)
for name, bid in [('go_retry', 508), ('go_submit', 503), ('go_title', 147)]:
    for st in ('up', 'over', 'down'):
        COPY[f'{name}_{st}.png'] = button(bid, st)

SOUNDS = {
 'buu': '1_buu.flv', 'fallSnd': '2_fallSnd.flv', 'bomsnd': '3_bomsnd.mp3', 'vanish6': '4_vanish6.mp3',
 'vanish3': '5_vanish3.mp3', 'vanish2': '6_vanish2.mp3', 'vanish1': '7_vanish1.mp3', 'notime': '8_notime.mp3',
 'spvanish': '9_spvanish.mp3', 'Snd_opening': '10_Snd_opening.mp3', 'select': '11_select.mp3',
 'up4': '12_up4.mp3', 'up3': '13_up3.mp3', 'up2': '14_up2.mp3', 'up1': '15_up1.mp3',
 'clearSnd': '16_clearSnd.mp3', 'pyoyon': '17_pyoyon.mp3', 'PIYO3': '18_PIYO3.mp3', 'PIYO2': '19_PIYO2.mp3',
 'PIYO1': '20_PIYO1.mp3', 'PIPO2': '21_PIPO2.mp3', 'PIPO1': '22_PIPO1.mp3', 'curtain': '23_curtain.mp3',
 'click': '24_click.flv', 'catch1': '25_catch1.mp3', 'catch': '26_catch.mp3', 'fallend': '27_fallend.mp3',
 'bounce': '28_bounce.mp3', 'bepbeep': '29_bepbeep.mp3', 'beep': '30_beep.mp3', 'snd_game': '31_snd_game.mp3',
}

def build_images():
    os.makedirs(IMG, exist_ok=True)
    missing = []
    for dst, src in COPY.items():
        if not os.path.exists(src):
            missing.append((dst, src)); continue
        shutil.copyfile(src, os.path.join(IMG, dst))
    print('images copied:', len(COPY) - len(missing), 'missing:', len(missing))
    for m in missing[:10]: print('  MISSING', m)
    # tinted vanish rays per animal (Flash used multiply=0 + add=color on shape 293)
    from PIL import Image, ImageDraw, ImageFont
    import numpy as np
    ray_colors = [(255,0,0),(153,153,153),(233,189,0),(182,111,150),(116,175,186),(65,149,0),(255,153,0),(240,148,80)]
    rays_src = shape(293)
    if os.path.exists(rays_src):
        base_rays = np.array(Image.open(rays_src).convert('RGBA'))
        alpha = base_rays[:, :, 3]
        for i, col in enumerate(ray_colors, 1):
            out = np.zeros_like(base_rays)
            out[:, :, 0] = col[0]; out[:, :, 1] = col[1]; out[:, :, 2] = col[2]; out[:, :, 3] = alpha
            Image.fromarray(out, 'RGBA').save(os.path.join(IMG, f'rays_{i}.png'))
    # digit atlases from Onesize pixel font
    ttf = glob.glob(os.path.join(SRC, 'fonts', '*Onesize*.ttf'))
    if not ttf:
        print('WARN: Onesize ttf not found; digit atlases skipped'); return
    font_path = ttf[0]
    def make_atlas(out_name, color, pitch, cell_h, glyph_w, glyph_h, xoff, yoff, digits='0123456789'):
        # Render at high resolution then squash to the measured pixel box (Flash text was x-scaled).
        f = ImageFont.truetype(font_path, 64)
        atlas = Image.new('RGBA', (pitch * len(digits), cell_h), (0, 0, 0, 0))
        for i, ch in enumerate(digits):
            bb = f.getbbox(ch)
            w = max(1, bb[2] - bb[0]); h = max(1, bb[3] - bb[1])
            g = Image.new('RGBA', (w, h), (0, 0, 0, 0))
            ImageDraw.Draw(g).text((-bb[0], -bb[1]), ch, font=f, fill=tuple(color) + (255,))
            g2 = g.resize((glyph_w, glyph_h), Image.LANCZOS)
            atlas.alpha_composite(g2, (i * pitch + xoff, yoff))
        atlas.save(os.path.join(IMG, out_name))
    # HUD score: white, pitch 14, glyph 10x11 (edit text 'score'), cell 14x15
    make_atlas('digits_white.png', (255, 255, 255), 14, 15, 10, 11, 2, 3)
    # level number: brown, pitch 9, glyph 7x11, cell 10x14
    make_atlas('digits_brown.png', (84, 68, 41), 9, 14, 7, 11, 1, 3)
    # game over big score: brown, pitch 32, glyph 25x25, cell 32x36
    make_atlas('digits_go.png', (100, 77, 47), 32, 36, 25, 25, 0, 9)
    print('digit atlases generated')

def trim_wav_silence(path, thresh=0.0008, pre_ms=3.0, post_ms=12.0):
    """Remove encoder-delay leading silence and trailing silence so click SFX start instantly.

    The Flash-exported MP3s carry ~110-150 ms of encoder delay padding, which ffmpeg keeps as
    (near) silence. Trimming makes sound start at the exact click frame and loops seamless.
    """
    import wave, numpy as np
    w = wave.open(path, 'rb')
    ch, sw, fr, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
    raw = w.readframes(n); w.close()
    if sw != 2 or n == 0: return 0.0
    frames = np.frombuffer(raw, dtype=np.int16).reshape(-1, ch).astype(np.float32) / 32768.0
    amp = np.abs(frames).max(axis=1)
    nz = np.nonzero(amp > thresh)[0]
    if len(nz) == 0: return 0.0
    pre = int(fr * pre_ms / 1000.0); post = int(fr * post_ms / 1000.0)
    a = max(0, int(nz[0]) - pre); b = min(len(amp), int(nz[-1]) + 1 + post)
    y = frames[a:b].copy()
    fi = min(len(y) // 2, max(1, int(fr * 0.001)))
    fo = min(len(y) // 2, max(1, int(fr * 0.004)))
    y[:fi] *= np.linspace(0.0, 1.0, fi, dtype=np.float32)[:, None]
    y[-fo:] *= np.linspace(1.0, 0.0, fo, dtype=np.float32)[:, None]
    out = np.round(y * 32767.0).clip(-32768, 32767).astype(np.int16).tobytes()
    w = wave.open(path, 'wb'); w.setnchannels(ch); w.setsampwidth(2); w.setframerate(fr); w.writeframes(out); w.close()
    return a / fr * 1000.0

OPUS_BITRATE = '24k'  # libopus target bitrate for every sound / BGM

def build_sounds():
    os.makedirs(SND, exist_ok=True)
    ffmpeg = shutil.which('ffmpeg') or r'C:\Softs\ffmpeg\ffmpeg.exe'
    ok = 0; trimmed_total = 0.0
    import tempfile
    with tempfile.TemporaryDirectory() as td:
        for name, fn in SOUNDS.items():
            src = os.path.join(SRC, 'sounds', fn)
            if not os.path.exists(src):
                print('  MISSING sound', fn); continue
            tmpwav = os.path.join(td, name + '.wav')
            out = os.path.join(SND, name + '.opus')
            r = subprocess.run([ffmpeg, '-y', '-v', 'error', '-i', src, '-acodec', 'pcm_s16le', '-ar', '22050', '-ac', '1', tmpwav])
            if r.returncode != 0:
                print('  ffmpeg decode failed for', fn); continue
            trimmed_total += trim_wav_silence(tmpwav)
            r = subprocess.run([ffmpeg, '-y', '-v', 'error', '-i', tmpwav, '-c:a', 'libopus', '-b:a', OPUS_BITRATE,
                                '-vbr', 'on', '-application', 'audio', '-ar', '48000', '-ac', '1', out])
            if r.returncode == 0: ok += 1
            else: print('  ffmpeg opus encode failed for', fn)
    print('sounds converted to opus (%s):' % OPUS_BITRATE, ok, '/', len(SOUNDS), 'avg silence trimmed: %.1f ms' % (trimmed_total / max(1, ok)))

if __name__ == '__main__':
    build_images()
    build_sounds()
    print('done ->', os.path.normpath(DST))
