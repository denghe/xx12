import struct, zlib, sys


def read_rect(data, pos):
    nb = data[pos] >> 3
    return pos + (5 + nb * 4 + 7) // 8


def tags(data, pos, end):
    out = []
    while pos < end:
        v = struct.unpack_from('<H', data, pos)[0]
        pos += 2
        code = v >> 6
        ln = v & 0x3f
        if ln == 0x3f:
            ln = struct.unpack_from('<I', data, pos)[0]
            pos += 4
        out.append((code, data[pos:pos + ln]))
        pos += ln
        if code == 0:
            break
    return out


raw = open(sys.argv[1], 'rb').read()
data = zlib.decompress(raw[8:]) if raw[:3] == b'CWS' else raw[8:]
pos = read_rect(data, 0)
pos += 4
target = int(sys.argv[2])
for code, body in tags(data, pos, len(data)):
    if code != 39:
        continue
    sid, n = struct.unpack_from('<HH', body, 0)
    if sid != target:
        continue
    frame = 0
    print('sprite', sid, 'frames', n)
    for c, b in tags(body, 4, len(body)):
        if c == 1:
            frame += 1
        elif c == 26:
            flags = b[0]
            depth = struct.unpack_from('<H', b, 1)[0]
            cid = struct.unpack_from('<H', b, 3)[0] if flags & 0x02 else None
            print('frame', frame, 'depth', depth, 'char', cid, 'flags', hex(flags))
    break
