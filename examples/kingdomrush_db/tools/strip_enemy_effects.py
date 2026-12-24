# Strip AS-controlled overlay child MovieClips (effect_* / debuff_*) from enemy DefineSprites.
# At runtime EnemyCommon stops all of them on their blank "off" frame; FFDec's static sprite export
# advances nested MovieClips so later parent frames draw crosshairs/glows. Removing their PlaceObject
# tags (both initial and Move placements) yields clean body frames for FFDec -export sprite.

import argparse
import csv
import re
import struct
import sys
import zlib

sys.path.insert(0, __file__.rsplit("/", 1)[0] if "/" in __file__ else "tools")
import swf_sprite_tags as st

EFF_RE = re.compile(rb"(?:effect|debuff)_[A-Za-z]+\x00")


def depth_of_place(code, body):
    if code == 26:
        return struct.unpack_from("<H", body, 1)[0]
    if code == 70:
        return struct.unpack_from("<H", body, 2)[0]
    if code == 2:  # legacy PlaceObject: characterId uint16, depth uint16
        return struct.unpack_from("<H", body, 2)[0]
    return None


def write_tag(code, body):
    if len(body) >= 0x3F:
        return struct.pack("<HI", (code << 6) | 0x3F, len(body)) + body
    return struct.pack("<H", (code << 6) | len(body)) + body


def build_clean_swf(swf_path, out_path, class_filter=None):
    sym = {}
    for line in open(r"C:\Soft\krdb_export\symbolClass\symbols.csv", encoding="utf-8", errors="replace"):
        p = line.strip().split(";")
        if len(p) >= 2 and p[0].isdigit():
            sym[p[1].strip('"')] = int(p[0])

    data = st.load_body(swf_path)
    pos = 0
    # locate top-level tag area
    nbits = data[0] >> 3
    pos = (5 + nbits * 4 + 7) // 8 + 4

    # Map sid -> (class_name, set of overlay depths)
    targets = {}
    for cname, sid in sym.items():
        if not cname.startswith("Enemy"):
            continue
        if any(cname.startswith(x) for x in ("EnemyExplode", "EnemyDesintegrate", "EnemyPolymorph")):
            continue
        if class_filter and cname not in class_filter:
            continue
        try:
            body = st.find_sprite(data, sid)
        except KeyError:
            continue
        eff_depths = set()
        for code, b, _, _ in st.iter_tags(body, 0, len(body)):
            if code in (2, 26, 70) and EFF_RE.search(b):
                eff_depths.add(depth_of_place(code, b))
        if eff_depths:
            targets[sid] = (cname, eff_depths)

    out = bytearray(data[:pos])
    removed_tags = 0
    touched = 0
    for code, b, bs, be in st.iter_tags(data, pos, len(data)):
        if code == 0:
            out += write_tag(code, b)
            break
        if code == 39:
            sid = struct.unpack_from("<H", b, 0)[0]
            if sid in targets:
                eff_depths = targets[sid][1]
                inner = list(st.iter_tags(b, 4, len(b)))
                new_body = bytearray(b[:4])
                for c2, b2, _, _ in inner:
                    if c2 == 0:
                        break
                    drop = False
                    if c2 in (2, 26, 70) and depth_of_place(c2, b2) in eff_depths:
                        drop = True
                    elif c2 == 28 and struct.unpack_from("<H", b2, 0)[0] in eff_depths:
                        drop = True   # RemoveObject2 of overlay depth
                    elif c2 == 5 and struct.unpack_from("<H", b2, 2)[0] in eff_depths:
                        drop = True   # RemoveObject of overlay depth
                    if drop:
                        removed_tags += 1
                        continue
                    new_body += write_tag(c2, b2)
                new_body += write_tag(0, b"")
                out += write_tag(code, bytes(new_body))
                touched += 1
                continue
        out += write_tag(code, b)

    payload = bytes(out)
    final = b"FWS" + data[:0]  # uncompressed FWS header
    hdr = bytearray(b"FWS" + bytes([data and 15 or 15]) + b"\x00\x00\x00\x00")
    # preserve original SWF version from raw file
    raw_head = open(swf_path, "rb").read(8)
    hdr = bytearray(b"FWS" + raw_head[3:4] + struct.pack("<I", len(payload) + 8))
    final = bytes(hdr) + payload
    open(out_path, "wb").write(final)
    ids = sorted(targets.keys())
    print(f"touched {touched} sprites, removed {removed_tags} overlay tags, ids={len(ids)} -> {out_path}")
    return ids


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--swf", default=r"C:\Codes\xx12\examples\kingdomrush_db\kingdom-rush-12141.swf")
    ap.add_argument("--out", default=r"C:\Codes\xx12\examples\kingdomrush_db\build\enemies_clean.swf")
    ap.add_argument("--classes", default="", help="comma-separated class names to strip (default: all)")
    args = ap.parse_args()
    cf = set(args.classes.split(",")) if args.classes else None
    build_clean_swf(args.swf, args.out, cf)


if __name__ == "__main__":
    main()
