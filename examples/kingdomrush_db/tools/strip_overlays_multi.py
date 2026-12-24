"""Strip frame-0 overlay PlaceObject tags (depth >= minDepth) from DefineSprites.

Usage: strip_overlays_multi.py in.swf out.swf minDepth
"""
import struct, zlib, sys


def read_rect(data, pos):
    nb = data[pos] >> 3
    return pos + (5 + nb * 4 + 7) // 8


def iter_tags(data, pos, end):
    while pos < end:
        start = pos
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


def main():
    src, dst, min_depth_s = sys.argv[1:4]
    min_depth = int(min_depth_s)
    raw = open(src, 'rb').read()
    data = zlib.decompress(raw[8:]) if raw[:3] == b'CWS' else raw[8:]
    out = bytearray(data)
    pos0 = read_rect(data, 0) + 4
    count = 0
    for code, v, bs, be in iter_tags(data, pos0, len(data)):
        if code != 39:
            continue
        frame = 0
        for c2, v2, b2, e2 in iter_tags(data, bs + 4, be):
            if c2 == 1:
                frame += 1
            elif c2 in (2, 70, 26) and frame == 0:
                depth = struct.unpack_from('<H', data, b2)[0]
                if depth >= min_depth:
                    struct.pack_into('<H', out, b2 - 2, (1023 << 6) | (v2 & 0x3f))
                    count += 1
    body = bytes(out)
    open(dst, 'wb').write(b'FWS' + raw[3:4] + struct.pack('<I', len(body) + 8) + body)
    print('stripped', count, 'overlays ->', dst)


main()
