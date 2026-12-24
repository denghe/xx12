"""Remove specific depth placements from a DefineSprite and rebuild the SWF.

FFDec's sprite export renders every child placed in the container, including the 8 enemy
effect clips (heal / holy strike / burn / stun / curse / tesla / poison / sniper) that are
normally toggled by ActionScript. Dropping those placements gives clean body frames for
asset extraction. Apply to a copy used only for exporting.

usage: python strip_sprite_children.py <in.swf> <out.swf> <spriteId> <depth[,depth...]>
"""
import struct, zlib, sys


def rect_end(data, pos):
    nb = data[pos] >> 3
    return pos + (5 + nb * 4 + 7) // 8


def read_tags(data, pos, end):
    out = []
    while pos < end:
        v = struct.unpack_from('<H', data, pos)[0]
        code, ln = v >> 6, v & 0x3F
        head = 2
        if ln == 0x3F:
            ln = struct.unpack_from('<I', data, pos + 2)[0]
            head = 6
        out.append((code, data[pos + head:pos + head + ln]))
        pos += head + ln
        if code == 0:
            break
    return out


def write_tag(code, body):
    if len(body) >= 0x3F:
        return struct.pack('<HI', (code << 6) | 0x3F, len(body)) + body
    return struct.pack('<H', (code << 6) | len(body)) + body


def main():
    src, dst, sprite_id, depths = sys.argv[1], sys.argv[2], int(sys.argv[3]), {int(x) for x in sys.argv[4].split(',')}
    raw = open(src, 'rb').read()
    header = raw[:8]
    body = zlib.decompress(raw[8:]) if raw[:3] == b'CWS' else raw[8:]

    start = rect_end(body, 0) + 4
    out = bytearray(body[:start])
    pos = start
    removed = 0
    while pos < len(body):
        v = struct.unpack_from('<H', body, pos)[0]
        code, ln = v >> 6, v & 0x3F
        head = 2
        if ln == 0x3F:
            ln = struct.unpack_from('<I', body, pos + 2)[0]
            head = 6
        tb = pos + head
        orig_len = ln
        tag_body = body[tb:tb + orig_len]

        if code == 39:
            sid, frames = struct.unpack_from('<HH', tag_body, 0)
            if sid == sprite_id:
                inner = read_tags(tag_body, 4, len(tag_body))
                kept = []
                for tcode, tbody in inner:
                    if tcode == 26 and len(tbody) >= 3:
                        depth = struct.unpack_from('<H', tbody, 1)[0]
                        if depth in depths:
                            removed += 1
                            continue
                    kept.append((tcode, tbody))
                new_body = bytearray(tag_body[:4])
                for tcode, tbody in kept:
                    new_body += write_tag(tcode, tbody)
                tag_body = bytes(new_body)
                ln = len(tag_body)

        out += write_tag(code, tag_body)
        pos = tb + orig_len
        if code == 0:
            break

    if header[:3] == b'CWS':
        payload = zlib.compress(bytes(out), 9)
        final = bytearray(header) + payload
        struct.pack_into('<I', final, 4, len(final))
    else:
        final = bytearray(header) + out
        struct.pack_into('<I', final, 4, len(final))
    open(dst, 'wb').write(final)
    print(f'removed {removed} placements from sprite {sprite_id} -> {dst}')


main()
