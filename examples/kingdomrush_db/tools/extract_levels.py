"""Extract Kingdom Rush level data from FFDec-decompiled ActionScript 3 sources.

Usage: python extract_levels.py <scripts_dir> <out_json>
"""
import json
import os
import re
import sys

LEVELS = range(1, 20)


def find_call(text, keyword, start=0):
    """Return (args_text, end_index) for the next `keyword(...)` occurrence."""
    i = text.index(keyword, start)
    i += len(keyword)
    assert text[i] == "("
    depth = 0
    j = i
    in_str = False
    while j < len(text):
        c = text[j]
        if in_str:
            if c == "\\":
                j += 2
                continue
            if c == '"':
                in_str = False
        elif c == '"':
            in_str = True
        elif c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
            if depth == 0:
                return text[i + 1:j], j + 1
        j += 1
    raise ValueError("unbalanced")


def split_top(text):
    out = []
    depth = 0
    in_str = False
    cur = []
    for c in text:
        if in_str:
            cur.append(c)
            if c == '"':
                in_str = False
            continue
        if c == '"':
            in_str = True
            cur.append(c)
        elif c in "([{":
            depth += 1
            cur.append(c)
        elif c in ")]}":
            depth -= 1
            cur.append(c)
        elif c == "," and depth == 0:
            out.append("".join(cur).strip())
            cur = []
        else:
            cur.append(c)
    if "".join(cur).strip():
        out.append("".join(cur).strip())
    return out


def parse_num(v, default=0.0):
    v = v.strip()
    m = re.match(r"-?\d+(?:\.\d+)?$", v)
    if m:
        return float(v)
    return default


def parse_nested_points(text):
    i = 0
    n = len(text)

    def parse_value():
        nonlocal i
        while i < n and text[i] in " \t\r\n":
            i += 1
        if text[i] == "[":
            i += 1
            out = []
            while True:
                while i < n and text[i] in " \t\r\n,":
                    i += 1
                if text[i] == "]":
                    i += 1
                    return out
                out.append(parse_value())
        if text.startswith("new Point(", i):
            i += len("new Point(")
            j = text.index(")", i)
            parts = text[i:j].split(",")
            i = j + 1
            return [float(parts[0]), float(parts[1])]
        raise ValueError("unexpected at %d: %r" % (i, text[i:i + 40]))

    return parse_value()


def extract_paths(src):
    m = re.search(r"var _loc\d+_:Array = (\[\[\[new Point.*?\]\]\]);", src, re.S)
    if not m:
        return None
    return parse_nested_points(m.group(1))


def extract_points_array(src, field):
    m = re.search(r"this\." + re.escape(field) + r" = (\[.*?\]);", src, re.S)
    if not m:
        return None
    return parse_nested_points(m.group(1))


TOWER_RE = re.compile(
    r"new (\w+)\(\s*(-?[\d.]+)\s*,\s*(-?[\d.]+)\s*,\s*new Point\(\s*(-?[\d.]+)\s*,\s*(-?[\d.]+)\s*\)"
    r"(?:\s*,\s*\"([^\"]*)\")?"
)


def extract_towers(src):
    modes = {}
    start = src.index("switch(param2)")
    end = src.index("super(", start)
    ctor = src[start:end]
    cases = re.split(r"case\s+GameSettings\.(.*?)\s*:", ctor)[1:]
    for idx in range(0, len(cases), 2):
        key = cases[idx]
        body = cases[idx + 1]
        lm = re.search(r"this\.(load\w+)\(\)", body)
        mode = {
            "loadCampaign": "campaign",
            "loadHeroic": "heroic",
            "loadIron": "iron",
        }.get(lm.group(1) if lm else "", key)
        towers = []
        for m in TOWER_RE.finditer(body):
            towers.append({
                "cls": m.group(1),
                "x": float(m.group(2)),
                "y": float(m.group(3)),
                "px": float(m.group(4)),
                "py": float(m.group(5)),
                "level": m.group(6) or "",
            })
        modes[mode] = towers
    if not any(modes.values()):
        # Levels with a single shared tower layout define the array before the switch.
        towers = []
        for m in TOWER_RE.finditer(src[:start]):
            towers.append({
                "cls": m.group(1),
                "x": float(m.group(2)),
                "y": float(m.group(3)),
                "px": float(m.group(4)),
                "py": float(m.group(5)),
                "level": m.group(6) or "",
            })
        for mode in ("campaign", "heroic", "iron"):
            modes[mode] = towers
    return modes


def parse_waves(text):
    waves = []
    pos = 0
    while True:
        try:
            args, end = find_call(text, "new Wave", pos)
        except ValueError:
            break
        pos = end
        parts = split_top(args)
        if len(parts) < 3 or not parts[0].startswith("["):
            continue
        spawns = []
        spos = 0
        arr = parts[0]
        while True:
            try:
                sargs, send = find_call(arr, "new WaveSpawn", spos)
            except ValueError:
                break
            spos = send
            sp = split_top(sargs)
            if len(sp) < 8:
                continue
            spawns.append({
                "type": sp[0].strip().strip('"'),
                "aux": sp[1].strip().strip('"'),
                "maxSame": parse_num(sp[2]),
                "count": parse_num(sp[3]),
                "interval": parse_num(sp[4]),
                "intervalNext": parse_num(sp[5]),
                "flying": sp[6].strip() == "true",
                "path": parse_num(sp[7]),
            })
        note1 = parts[3].strip().strip('"') if len(parts) > 3 else ""
        note2 = parts[4].strip().strip('"') if len(parts) > 4 else ""
        waves.append({
            "spawns": spawns,
            "interval": parse_num(parts[1]),
            "path": int(parse_num(parts[2])),
            "note1": note1,
            "note2": note2,
        })
    return waves


def extract_mode_data(src, fn_name):
    m = re.search(r"function " + fn_name + r"\(\) : void\s*\{(.*?)\n      \}", src, re.S)
    if not m:
        return None
    body = m.group(1)
    data = {"waves": parse_waves(body)}
    for field in (
        "initLives",
        "cash",
        "unlockMaxArchers",
        "unlockMaxBarracks",
        "unlockMaxEngineers",
        "unlockMaxMages",
    ):
        fm = re.search(r"this\." + field + r"\s*=\s*(-?\d+);", body)
        data[field] = int(fm.group(1)) if fm else None
    for field in ("power1", "power2"):
        fm = re.search(r"this\." + field + r"\s*=\s*(true|false);", body)
        data[field] = (fm.group(1) == "true") if fm else None
    return data


def extract_level(path):
    src = open(path, encoding="utf-8").read()
    name = os.path.basename(path)[:-3]
    lvl = {
        "name": name,
        "index": int(name[5:]),
        "paths": extract_paths(src),
        "exitPoints": extract_points_array(src, "\u00a7_-0i\u00a7"),
        "spawnPoints": extract_points_array(src, "\u00a7_-Bg\u00a7"),
        "towers": extract_towers(src),
        "modes": {},
    }
    for fn, mode in (("loadCampaign", "campaign"), ("loadHeroic", "heroic"), ("loadIron", "iron")):
        d = extract_mode_data(src, fn)
        if d is not None:
            lvl["modes"][mode] = d
    return lvl


def main():
    scripts = sys.argv[1]
    out = sys.argv[2]
    data = []
    for i in LEVELS:
        p = os.path.join(scripts, "Level%d.as" % i)
        if not os.path.exists(p):
            print("missing", p)
            continue
        data.append(extract_level(p))
    json.dump(data, open(out, "w", encoding="utf-8"), indent=1)
    for l in data:
        print("Level%d paths=%s towers=%s modes=%s" % (
            l["index"],
            [len(g) for g in l["paths"]] if l["paths"] else None,
            {k: len(v) for k, v in l["towers"].items()},
            {k: (len(v["waves"]), v["initLives"], v["cash"]) for k, v in l["modes"].items()},
        ))


if __name__ == "__main__":
    main()
