# Minimal SWF (CWS/FWS) reader helpers for inspecting DefineSprite tags and matrices.
# usage: python tools/swf_sprite_tags.py <swf> <sprite_id>
import argparse
import struct
import zlib


class BitReader:
    def __init__(self, d, p):
        self.d = d
        self.b = p * 8

    def u(self, n):
        v = 0
        for _ in range(n):
            v = (v << 1) | ((self.d[self.b // 8] >> (7 - self.b % 8)) & 1)
            self.b += 1
        return v

    def s(self, n):
        v = self.u(n)
        if n and (v & (1 << (n - 1))):
            v -= 1 << n
        return v

    def pos(self):
        return (self.b + 7) // 8


def read_rect(d, p):
    nbits = d[p] >> 3
    nb = (5 + nbits * 4 + 7) // 8
    return d[p:p + nb], p + nb


def read_matrix(d, p):
    # Returns (scaleX, scaleY, rotSkew0, rotSkew1, tx, ty) in pixels.
    br = BitReader(d, p)
    if br.u(1):
        n = br.u(5)
        a = br.s(n) / 65536.0
        b = br.s(n) / 65536.0
    else:
        a, b = 1.0, 1.0
    if br.u(1):
        n = br.u(5)
        c = br.s(n) / 65536.0
        dv = br.s(n) / 65536.0
    else:
        c, dv = 0.0, 0.0
    nb = br.u(5)
    tx = br.s(nb) / 20.0
    ty = br.s(nb) / 20.0
    return (a, b, c, dv, tx, ty), br.pos()


def read_cxform(d, p):
    br = BitReader(d, p)
    add = br.u(1)
    mult = br.u(1)
    n = br.u(4)
    vals = []
    if mult:
        vals += [br.u(n) for _ in range(3)]
    if add:
        vals += [br.s(n) for _ in range(3)]
    return vals, br.pos()


def load_body(path):
    raw = open(path, "rb").read()
    if raw[:3] == b"CWS":
        return zlib.decompress(raw[8:])
    if raw[:3] == b"FWS":
        return raw[8:]
    raise RuntimeError("unsupported SWF compression " + repr(raw[:3]))


def iter_tags(d, p, end):
    while p < end:
        cl = struct.unpack_from("<H", d, p)[0]
        p += 2
        code = cl >> 6
        ln = cl & 63
        if ln == 63:
            ln = struct.unpack_from("<I", d, p)[0]
            p += 4
        body = d[p:p + ln]
        yield code, body, p, ln
        p += ln
        if code == 0:
            break


def find_sprite(data, sid):
    # DefineSprite body = spriteId UI16, frameCount UI16, controlTags (NO RECT header).
    _, p = read_rect(data, 0)
    p += 4
    for code, body, _, _ in iter_tags(data, p, len(data)):
        if code == 39 and struct.unpack_from("<H", body, 0)[0] == sid:
            return body[4:]
    raise KeyError(f"DefineSprite {sid} not found")


def place_depth(code, body):
    if code == 26:
        return struct.unpack_from("<H", body, 1)[0]
    if code == 70:
        return struct.unpack_from("<H", body, 2)[0]
    return None


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("swf")
    ap.add_argument("sid", type=int)
    a = ap.parse_args()
    body = find_sprite(load_body(a.swf), a.sid)
    frame = 0
    for code, b, _, _ in iter_tags(body, 0, len(body)):
        if code == 0:
            break
        if code == 43:
            print(f"label f{frame}: {b.split(bytes([0]), 1)[0].decode('utf-8', 'replace')}")
        elif code in (26, 70):
            print(f"place f{frame} depth={place_depth(code, b)} code={code}")
        elif code == 1:
            frame += 1
