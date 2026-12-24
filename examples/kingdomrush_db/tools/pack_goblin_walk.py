"""Rebuild assets/sprites/EnemyGoblin.png from body-only shapes (no FX overlays).

The EnemyGoblin DefineSprite places the body at depth 1 and 8 effect clips at depths 2..23
(colorTransform alpha 0). FFDec's sprite-frame export renders those effects, which is why the
old sheet looked "polluted". Here we rebuild the same 16x9 grid (49x44 cells, 131 frames) using
only the depth-1 body shape for each frame, pasted bottom-centre.

usage: python pack_goblin_walk.py <map.csv> <shapesDir> <out.png>
"""
import os, struct, sys, zlib

CELL_W, CELL_H, COLS, ROWS = 49, 44, 16, 9


def read_png(path):
    data = open(path, 'rb').read()
    pos = 8
    w = h = None
    idat = b''
    while pos < len(data):
        ln = struct.unpack_from('>I', data, pos)[0]
        typ = data[pos + 4:pos + 8]
        body = data[pos + 8:pos + 8 + ln]
        pos += 12 + ln
        if typ == b'IHDR':
            w, h, bitd, ctype = struct.unpack('>IIBB', body[:10])
            assert bitd == 8 and ctype == 6, (path, bitd, ctype)
        elif typ == b'IDAT':
            idat += body
        elif typ == b'IEND':
            break
    raw = zlib.decompress(idat)
    stride = w * 4
    out = bytearray(w * h * 4)
    prev = bytearray(stride)
    p = 0
    for y in range(h):
        f = raw[p]; p += 1
        line = bytearray(raw[p:p + stride]); p += stride
        if f == 1:
            for i in range(4, stride):
                line[i] = (line[i] + line[i - 4]) & 255
        elif f == 2:
            for i in range(stride):
                line[i] = (line[i] + prev[i]) & 255
        elif f == 3:
            for i in range(stride):
                a = line[i - 4] if i >= 4 else 0
                line[i] = (line[i] + ((a + prev[i]) >> 1)) & 255
        elif f == 4:
            for i in range(stride):
                a = line[i - 4] if i >= 4 else 0
                b = prev[i]
                c = prev[i - 4] if i >= 4 else 0
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                line[i] = (line[i] + pr) & 255
        out[y * stride:(y + 1) * stride] = line
        prev = line
    return w, h, out


def write_png(path, w, h, rgba):
    raw = bytearray()
    stride = w * 4
    for y in range(h):
        raw.append(0)
        raw += rgba[y * stride:(y + 1) * stride]

    def chunk(t, b):
        return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b) & 0xffffffff)

    png = b'\x89PNG\r\n\x1a\n'
    png += chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0))
    png += chunk(b'IDAT', zlib.compress(bytes(raw), 9))
    png += chunk(b'IEND', b'')
    open(path, 'wb').write(png)


def main():
    map_csv, shapes, out_path = sys.argv[1], sys.argv[2], sys.argv[3]
    frames = {}
    for line in open(map_csv):
        line = line.strip()
        if not line:
            continue
        f, cid = line.split(',')
        frames[int(f)] = cid

    W, H = CELL_W * COLS, CELL_H * ROWS
    canvas = bytearray(W * H * 4)
    cache = {}
    missing = 0

    for f in range(COLS * ROWS):
        cid = frames.get(f)
        if cid in (None, 'None'):
            missing += 1
            continue
        if cid not in cache:
            p = os.path.join(shapes, cid + '.png')
            cache[cid] = read_png(p) if os.path.exists(p) else None
        img = cache[cid]
        if img is None:
            missing += 1
            continue
        sw, sh, spx = img
        cx, cy = f % COLS, f // COLS
        ox = cx * CELL_W + (CELL_W - sw) // 2
        oy = cy * CELL_H + (CELL_H - sh - 2)
        for y in range(sh):
            dy = oy + y
            if dy < 0 or dy >= H:
                continue
            row = (dy * W + ox) * 4
            src = y * sw * 4
            for x in range(sw):
                si = src + x * 4
                a = spx[si + 3]
                if a == 0:
                    continue
                di = row + x * 4
                if a == 255:
                    canvas[di:di + 4] = spx[si:si + 4]
                else:
                    for k in range(3):
                        canvas[di + k] = (spx[si + k] * a + canvas[di + k] * (255 - a)) // 255
                    canvas[di + 3] = min(255, a + canvas[di + 3] * (255 - a) // 255)

    write_png(out_path, W, H, canvas)
    print('frames missing:', missing, 'size:', W, H)


main()
