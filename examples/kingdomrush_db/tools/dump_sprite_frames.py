"""Dump per-frame active character at a given depth for a DefineSprite, and (optionally)
copy exported shape PNGs into clip folders by frame index.

usage:
  python dump_sprite_frames.py <swf> <spriteId> <depth>            # print frame:char
  python dump_sprite_frames.py <swf> <spriteId> <depth> --map      # csv frame,char
"""
import struct, zlib, sys


def read_rect(data, pos):
    nb = data[pos] >> 3
    return pos + (5 + nb * 4 + 7) // 8


def tags(data, pos, end):
    while pos < end:
        v = struct.unpack_from('<H', data, pos)[0]
        pos += 2
        code = v >> 6
        ln = v & 0x3f
        if ln == 0x3f:
            ln = struct.unpack_from('<I', data, pos)[0]
            pos += 4
        yield code, data[pos:pos + ln]
        pos += ln
        if code == 0:
            return


raw = open(sys.argv[1], 'rb').read()
data = zlib.decompress(raw[8:]) if raw[:3] == b'CWS' else raw[8:]
pos = read_rect(data, 0)
pos += 4
target = int(sys.argv[2])
want_depth = int(sys.argv[3])

for code, body in tags(data, pos, len(data)):
    if code != 39:
        continue
    sid, n = struct.unpack_from('<HH', body, 0)
    if sid != target:
        continue

    # placements: frame index -> char at want_depth (None = removed)
    active = {}
    frame = 0
    for c, b in tags(body, 4, len(body)):
        if c == 1:  # ShowFrame
            frame += 1
        elif c in (26, 70):
            flags = b[0]
            depth = struct.unpack_from('<H', b, 1)[0]
            if depth != want_depth:
                continue
            cid = struct.unpack_from('<H', b, 3)[0] if flags & 0x02 else None
            if flags & 0x01:  # move
                if cid is not None:
                    active[frame] = cid
                elif frame in active and flags == 0x01:
                    del active[frame]
            elif cid is not None:
                active[frame] = cid

    cur = None
    for f in range(n):
        if f in active:
            cur = active[f]
        print(f'{f},{cur}')
    break
