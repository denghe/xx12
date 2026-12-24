"""Probe which child depth carries the red hover reticle overlay."""
import os
import struct
import subprocess
import sys
import zlib
from PIL import Image

SWF = sys.argv[1]
JAVA = sys.argv[2]
FFDEC = sys.argv[3]
SID = int(sys.argv[4])
DEPTHS = [int(x) for x in sys.argv[5].split(',')]


def read_rect(data, pos):
    nb = data[pos] >> 3
    return pos + (5 + nb * 4 + 7) // 8


def iter_tags(data, pos, end):
    while pos < end:
        v = struct.unpack_from('<H', data, pos)[0]
        pos += 2
        code = v >> 6
        ln = v & 0x3f
        if ln == 0x3f:
            ln = struct.unpack_from('<I', data, pos)[0]
            pos += 4
        bs = pos
        pos += ln
        yield code, v, bs, pos


def strip(raw, remove_depth):
    data = zlib.decompress(raw[8:]) if raw[:3] == b'CWS' else raw[8:]
    out = bytearray(data)
    pos0 = read_rect(data, 0) + 4
    for code, v, bs, be in iter_tags(data, pos0, len(data)):
        if code != 39:
            continue
        spid, _ = struct.unpack_from('<HH', data, bs)
        if spid != SID:
            continue
        frame = 0
        for c2, v2, b2, e2 in iter_tags(data, bs + 4, be):
            if c2 == 1:
                frame += 1
            elif c2 in (2, 70, 26) and frame == 0:
                depth = struct.unpack_from('<H', data, b2)[0]
                if depth == remove_depth:
                    struct.pack_into('<H', out, b2 - 2, (1023 << 6) | (v2 & 0x3f))
        break
    body = bytes(out)
    return b'FWS' + raw[3:4] + struct.pack('<I', len(body) + 8) + body


def red_count(p):
    im = Image.open(p).convert('RGBA')
    px = im.load()
    red = area = 0
    for y in range(im.height):
        for x in range(im.width):
            r, g, b, a = px[x, y]
            if a > 40:
                area += 1
                if r > 170 and g < 90 and b < 90:
                    red += 1
    return red, area


raw = open(SWF, 'rb').read()
base = os.path.dirname(SWF)
for d in DEPTHS:
    out_swf = os.path.join(base, f'probe_{d}.swf')
    open(out_swf, 'wb').write(strip(raw, d))
    outdir = os.path.join(base, f'probe_out_{d}')
    subprocess.run([JAVA, '-jar', FFDEC, '-selectid', str(SID), '-export', 'sprite', outdir, out_swf],
                   check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    frame_dir = None
    for root, dirs, files in os.walk(outdir):
        if any(f.endswith('.png') for f in files):
            frame_dir = root
            break
    if not frame_dir:
        print(d, 'no export')
        continue
    scores = []
    for f in ('10.png', '39.png', '58.png'):
        p = os.path.join(frame_dir, f)
        if os.path.exists(p):
            scores.append(f + ':' + str(red_count(p)))
    print(d, scores)
