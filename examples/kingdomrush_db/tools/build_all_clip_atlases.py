"""Rebuild every enemy atlas from the SWF with effect children stripped.

Why: each Enemy* sprite places its body on one animated depth and 8 status-effect clips
(heal / holy strike / burn / stun / curse / tesla / poison / sniper) on static depths.
FFDec renders the static children on every exported frame, so frame-by-frame exports come
out covered in blood/heal effects. Stripping the static depths gives the real animation.

Pipeline per class: strip -> FFDec sprite export -> tile -> metadata.
Also regenerates src/data_clips.h and patches the cell size in src/data_sprites.h.
"""
import json, math, os, re, shutil, struct, subprocess, sys, zlib
from PIL import Image

ROOT = r'C:\Codes\xx12\examples\kingdomrush_db'
SWF = os.path.join(ROOT, 'kingdom-rush-12141.swf')
WORK = r'C:\Soft\kr_clips\batch'
JAVA = r'C:\Soft\tools\jre\jdk-21.0.13.1+2-jre\bin\java.exe'
FFDEC = r'C:\Soft\tools\ffdec\ffdec-cli.jar'
SYMBOLS = r'C:\Soft\krdb_export\symbolClass\symbols.csv'
LABELS = os.path.join(ROOT, 'tools', 'labels.json')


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


def place_depth(body):
    """depth of a PlaceObject2 tag body"""
    return struct.unpack_from('<H', body, 1)[0]


def effect_ids_from_symbols(symbols):
    """every Effect*/buff_* helper sprite shares the '_-O.' prefix in its class name.
    Those are state visuals (burn/heal/shield/net/rage), never body art."""
    ids = set()
    for name, sid in symbols.items():
        if re.search(r'_-O\.(buff|effect|debuff)_', name):
            ids.add(sid)
    return ids | {10778, 10784, 10788, 10797, 10803, 10807, 10813, 10866}


def build_stripped(src_body, sprite_id, effect_ids):
    """keep only depths that actually animate; drop static (effect) placements"""
    start = rect_end(src_body, 0) + 4
    out = bytearray(src_body[:start])
    pos = start
    while pos < len(src_body):
        v = struct.unpack_from('<H', src_body, pos)[0]
        code, ln = v >> 6, v & 0x3F
        head = 2
        if ln == 0x3F:
            ln = struct.unpack_from('<I', src_body, pos + 2)[0]
            head = 6
        tb = pos + head
        orig_len = ln
        tag_body = src_body[tb:tb + orig_len]
        if code == 39:
            sid, frames = struct.unpack_from('<HH', tag_body, 0)
            if sid == sprite_id:
                inner = read_tags(tag_body, 4, len(tag_body))
                EFFECTS = effect_ids
                dropped = set()
                for tcode, tbody in inner:
                    if tcode == 26 and len(tbody) >= 5 and (tbody[0] & 0x02):
                        cid = struct.unpack_from('<H', tbody, 3)[0]
                        if cid in EFFECTS:
                            dropped.add(place_depth(tbody))
                kept = []
                for tcode, tbody in inner:
                    if tcode == 26 and len(tbody) >= 3 and place_depth(tbody) in dropped:
                        continue
                    kept.append((tcode, tbody))
                new_body = bytearray(tag_body[:4])
                for tcode, tbody in kept:
                    if len(tbody) >= 0x3F:
                        new_body += struct.pack('<HI', (tcode << 6) | 0x3F, len(tbody)) + tbody
                    else:
                        new_body += struct.pack('<H', (tcode << 6) | len(tbody)) + tbody
                ln = len(new_body)
                tag_body = bytes(new_body)
        if ln >= 0x3F:
            out += struct.pack('<HI', (code << 6) | 0x3F, ln) + tag_body
        else:
            out += struct.pack('<H', (code << 6) | ln) + tag_body
        pos = tb + orig_len
        if code == 0:
            break
    return bytes(out)


def load_symbols():
    m = {}
    for line in open(SYMBOLS, encoding='utf-8', errors='ignore'):
        parts = line.strip().split(';')
        if len(parts) >= 2 and parts[0].isdigit():
            name = parts[1].strip('"')
            m.setdefault(name, int(parts[0]))
    return m


def main():
    raw = open(SWF, 'rb').read()
    body = zlib.decompress(raw[8:]) if raw[:3] == b'CWS' else raw[8:]
    header = raw[:8]
    symbols = load_symbols()
    labels = json.load(open(LABELS, encoding='utf-8'))['sprites']

    effect_ids = effect_ids_from_symbols(symbols)
    print('effect ids:', len(effect_ids))
    enemies = sorted({m for m in re.findall(r'"(Enemy[A-Za-z]+)"', open(os.path.join(ROOT, 'src', 'data_stats.h'), encoding='utf-8').read())})
    only = set(sys.argv[1:])
    if only:
        enemies = sorted(only)          # e.g. polymorph-only classes absent from data_stats.h
        print('filter:', enemies)
    os.makedirs(WORK, exist_ok=True)
    results = {}
    for cls in enemies:
        sid = symbols.get(cls)
        if sid is None:
            print('no symbol id for', cls)
            continue
        out_swf = os.path.join(WORK, cls + '.swf')
        new_body = build_stripped(body, sid, effect_ids)
        payload = zlib.compress(new_body, 6)
        final = bytearray(header) + payload
        struct.pack_into('<I', final, 4, 8 + len(new_body))  # FileLength is the UNCOMPRESSED size
        open(out_swf, 'wb').write(final)

        out_dir = os.path.join(WORK, cls)
        shutil.rmtree(out_dir, ignore_errors=True)
        os.makedirs(out_dir, exist_ok=True)
        r = subprocess.run([JAVA, '-jar', FFDEC, '-selectid', str(sid), '-format', 'sprite:png',
                            '-export', 'sprite', out_dir, out_swf],
                           capture_output=True, text=True)
        sub = os.path.join(out_dir, f'DefineSprite_{sid}_{cls}')
        if not os.path.isdir(sub):
            cand = [d for d in os.listdir(out_dir) if d.startswith('DefineSprite')]
            if not cand:
                print('export failed', cls, r.stdout[-200:])
                continue
            sub = os.path.join(out_dir, cand[0])
        frames = sorted(os.listdir(sub), key=lambda f: int(f.split('.')[0]))
        if not frames:
            print('no frames', cls)
            continue
        results[cls] = (sub, frames)
        print(f'{cls}: {len(frames)} frames')

    json.dump({k: v[0] for k, v in results.items()}, open(os.path.join(WORK, 'frames.json'), 'w'), indent=1)


main()
