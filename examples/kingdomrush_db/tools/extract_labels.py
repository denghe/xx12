"""Read SWF frame labels for every DefineSprite and map them to class names.

Produces JSON: { "ClassName": { "frames": N, "labels": {frameIndex: label} } }
Frame indices are 0-based, matching Flash frame numbers - 1.
"""
import csv
import json
import struct
import sys
import zlib


def read_rect(data, pos):
    nbits = data[pos] >> 3
    total_bits = 5 + nbits * 4
    nbytes = (total_bits + 7) // 8
    vals = []
    bits = 0
    bitcount = 0
    for b in data[pos:pos + nbytes]:
        bits = (bits << 8) | b
        bitcount += 8
    # skip first 5 bits
    shift = bitcount - 5
    for i in range(4):
        shift -= nbits
        vals.append((bits >> shift) & ((1 << nbits) - 1))
    return [v / 20.0 for v in vals], pos + nbytes


def parse_tags(data, pos, end, sprite=None, out=None):
    frame = 0
    labels = {}
    while pos < end:
        code_len = struct.unpack_from("<H", data, pos)[0]
        pos += 2
        code = code_len >> 6
        length = code_len & 0x3F
        if length == 0x3F:
            length = struct.unpack_from("<I", data, pos)[0]
            pos += 4
        body = data[pos:pos + length]
        if code == 0:
            break
        if code == 39:  # DefineSprite
            sid, nframes = struct.unpack_from("<HH", body, 0)
            sub = {"id": sid, "frames": nframes, "labels": {}}
            out[sid] = sub
            parse_tags(body, 4, len(body), sid, out)
        elif code == 43:  # FrameLabel
            label = body.split(b"\x00", 1)[0].decode("utf-8", "replace")
            labels[frame] = label
        elif code == 1:  # ShowFrame
            frame += 1
        pos += length
    if sprite is not None:
        out[sprite]["labels"] = labels
    return out


def main():
    swf_path, symbols_csv, out_path = sys.argv[1:4]
    raw = open(swf_path, "rb").read()
    sig = raw[:3]
    if sig == b"CWS":
        data = zlib.decompress(raw[8:])
    elif sig == b"ZWS":
        raise SystemExit("LZMA SWF not supported")
    else:
        data = raw[8:]
    pos = 0
    rect, pos = read_rect(data, pos)
    frame_rate = struct.unpack_from("<H", data, pos)[0] / 256.0
    pos += 4
    sprites = parse_tags(data, pos, len(data), None, {})
    classes = {}
    with open(symbols_csv, encoding="utf-8", errors="replace") as f:
        for line in f:
            parts = line.strip().split(";")
            if len(parts) >= 2:
                try:
                    classes[int(parts[0])] = parts[1].strip('"')
                except ValueError:
                    pass
    result = {}
    for sid, sp in sprites.items():
        name = classes.get(sid)
        if not name:
            continue
        result[name] = {"frames": sp["frames"], "labels": {str(k): v for k, v in sp["labels"].items()}}
    meta = {"stage": rect, "fps": frame_rate, "sprites": len(sprites), "classes": len(result)}
    json.dump({"meta": meta, "sprites": result}, open(out_path, "w", encoding="utf-8"), indent=1)
    print(meta)
    for n in ("EnemyGoblin", "TowerArcher", "SoldierStandar", "GLevel1"):
        if n in result:
            print(n, result[n]["frames"], result[n]["labels"])


if __name__ == "__main__":
    main()
