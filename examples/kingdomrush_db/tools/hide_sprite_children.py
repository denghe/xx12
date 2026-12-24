"""Zero out the scale of specific child placements inside a DefineSprite.

Kingdom Rush enemy containers place 8 effect clips (heal / holy strike / burn / stun /
curse / tesla / poison / sniper) at depths >= 2 on frame 0. FFDec renders those effects
when exporting the sprite frame-by-frame, so the "walk" frames come out covered in blood
and heal crosshairs.

This patch keeps every tag byte-identical in length (structure preserved) and only clears
the bits of the MATRIX ScaleX/ScaleY fields for the selected placements, so the children
render at zero size. Apply it to a *copy* used only for asset export.

usage: python hide_sprite_children.py <in.swf> <out.swf> <spriteId> <depth[,depth...]>
"""
import struct, zlib, sys


def read_rect_end(data, pos):
    nb = data[pos] >> 3
    return pos + (5 + nb * 4 + 7) // 8


class Bits:
    def __init__(self, buf, byte_pos):
        self.buf = buf
        self.bit = byte_pos * 8

    def get(self, n):
        v = 0
        for _ in range(n):
            byte = self.buf[self.bit >> 3]
            v = (v << 1) | ((byte >> (7 - (self.bit & 7))) & 1)
            self.bit += 1
        return v

    def clear(self, start_bit, n):
        for i in range(start_bit, start_bit + n):
            p = i >> 3
            self.buf[p] &= ~(1 << (7 - (i & 7))) & 0xFF


def main():
    src, dst, sprite_id, depths = sys.argv[1], sys.argv[2], int(sys.argv[3]), {int(x) for x in sys.argv[4].split(',')}
    raw = open(src, 'rb').read()
    header = raw[:8]
    body = bytearray(zlib.decompress(raw[8:]) if raw[:3] == b'CWS' else raw[8:])

    pos = read_rect_end(body, 0) + 4  # frame rate + frame count
    patched = 0
    while pos < len(body):
        v = struct.unpack_from('<H', body, pos)[0]
        code, ln = v >> 6, v & 0x3F
        head = 2
        if ln == 0x3F:
            ln = struct.unpack_from('<I', body, pos + 2)[0]
            head = 6
        tag_body = pos + head
        if code == 39:  # DefineSprite
            sid, frames = struct.unpack_from('<HH', body, tag_body)
            if sid == sprite_id:
                p = tag_body + 4
                end = tag_body + ln
                while p < end:
                    tv = struct.unpack_from('<H', body, p)[0]
                    tcode, tlen = tv >> 6, tv & 0x3F
                    th = 2
                    if tlen == 0x3F:
                        tlen = struct.unpack_from('<I', body, p + 2)[0]
                        th = 6
                    tb = p + th
                    if tcode == 26:  # PlaceObject2
                        flags = body[tb]
                        depth = struct.unpack_from('<H', body, tb + 1)[0]
                        if depth in depths:
                            off = tb + 3
                            if flags & 0x02:
                                off += 2  # character id
                            if flags & 0x04:
                                bits = Bits(body, off)
                                start = bits.bit
                                has_scale = bits.get(1)
                                if has_scale:
                                    nbits = bits.get(5)
                                    scale_start = bits.bit
                                    bits.clear(scale_start, nbits * 2)
                                    patched += 1
                                    print(f'patched depth {depth} scale nbits={nbits} at bit {scale_start}')
                                else:
                                    print(f'depth {depth} already scale-less')
                    p = tb + tlen if tlen else p + 2
                    if tcode == 0:
                        break
        pos = tag_body + ln
        if code == 0:
            break

    out = bytearray(header) + body
    if header[:3] == b'CWS':
        out = bytearray(header) + zlib.compress(bytes(body), 9)
        struct.pack_into('<I', out, 4, len(out))
    open(dst, 'wb').write(out)
    print('patched placements:', patched, '->', dst)


main()
