"""Remove PlaceObject entries that reference given character ids (frame 0 only)."""
import struct, sys, zlib


def read_rect(data, pos):
    return pos + (5 + (data[pos] >> 3) * 4 + 7) // 8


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


def main():
    src, dst, ids_s = sys.argv[1:4]
    ids = {int(x) for x in ids_s.split(',')}
    raw = open(src, 'rb').read()
    data = zlib.decompress(raw[8:]) if raw[:3] == b'CWS' else raw[8:]
    out = bytearray(data)
    pos0 = read_rect(data, 0) + 4
    n = 0
    for code, v, bs, be in iter_tags(data, pos0, len(data)):
        if code != 39:
            continue
        frame = 0
        for c2, v2, b2, e2 in iter_tags(data, bs + 4, be):
            if c2 == 1:
                frame += 1
            elif c2 in (2, 70, 26) and frame == 0:
                flags = data[b2]
                if c2 == 26:
                    has_char = flags & 0x40
                elif c2 == 70:
                    has_char = flags & 0x40
                else:
                    has_char = True
                if not has_char:
                    continue
                cid = struct.unpack_from('<H', data, b2 + 3)[0]
                if cid in ids:
                    struct.pack_into('<H', out, b2 - 2, (1023 << 6) | (v2 & 0x3f))
                    n += 1
    body = bytes(out)
    open(dst, 'wb').write(b'FWS' + raw[3:4] + struct.pack('<I', len(body) + 8) + body)
    print('removed', n)


main()


