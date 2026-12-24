"""Collect frame-0 child character ids for every Enemy* sprite; ids shared by many
sprites are the status-effect clips."""
import collections, json, re, struct, zlib

ROOT = r'C:\Codes\xx12\examples\kingdomrush_db'
SWF = ROOT + r'\kingdom-rush-12141.swf'
SYMBOLS = r'C:\Soft\krdb_export\symbolClass\symbols.csv'


def rect_end(d, p):
    nb = d[p] >> 3
    return p + (5 + nb * 4 + 7) // 8


def tags(d, p, end):
    while p < end:
        v = struct.unpack_from('<H', d, p)[0]
        p += 2
        code, ln = v >> 6, v & 0x3F
        if ln == 0x3F:
            ln = struct.unpack_from('<I', d, p)[0]
            p += 4
        yield code, d[p:p + ln]
        p += ln
        if code == 0:
            return


raw = open(SWF, 'rb').read()
body = zlib.decompress(raw[8:]) if raw[:3] == b'CWS' else raw[8:]
start = rect_end(body, 0) + 4

sym = {}
for line in open(SYMBOLS, encoding='utf-8', errors='ignore'):
    p = line.strip().split(';')
    if len(p) >= 2 and p[0].isdigit():
        sym.setdefault(p[1].strip('"'), int(p[0]))

enemies = {v: k for k, v in sym.items() if k.startswith('Enemy')}
first = collections.defaultdict(set)
for code, tag in tags(body, start, len(body)):
    if code != 39:
        continue
    sid, n = struct.unpack_from('<HH', tag, 0)
    if sid not in enemies:
        continue
    for c, b in tags(tag, 4, len(tag)):
        if c == 26 and len(b) >= 5 and (b[0] & 0x02):
            depth = struct.unpack_from('<H', b, 1)[0]
            cid = struct.unpack_from('<H', b, 3)[0]
            first[cid].add(sid)
        elif c == 1:
            break  # only frame 0

common = sorted((cid, len(s)) for cid, s in first.items() if len(s) >= 20)
print('shared child ids:', [(c, n, enemies.get(c, '')) for c, n in common])
json.dump([c for c, _ in common], open(r'C:\Soft\kr_clips\effect_ids.json', 'w'))
