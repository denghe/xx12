"""Extract GameSettings balance tables from FFDec ActionScript output to JSON."""
import json
import math
import re
import sys

CONST_RE = re.compile(r"public static const (\S+?):(\w+) = (-?\d+(?:\.\d+)?);")


def load_consts(src):
    consts = {}
    for name, typ, val in CONST_RE.findall(src):
        try:
            consts[name] = float(val) if "." in val else int(val)
        except ValueError:
            pass
    return consts


def eval_expr(expr, consts):
    expr = expr.strip()
    if expr in ("true", "false"):
        return expr == "true"
    if expr.startswith('"') and expr.endswith('"'):
        return expr[1:-1]
    if expr in ("null", "undefined"):
        return None
    py = expr
    for name in sorted(consts, key=len, reverse=True):
        py = py.replace(name, repr(consts[name]))
    py = py.replace("this.framesRate", "30")
    py = py.replace("this.ModifEnemyHealth", "1").replace("this.ModifSoldierHealth", "1")
    py = py.replace("Math.round", "__round").replace("Math.ceil", "__ceil").replace("Math.floor", "__floor")
    py = py.replace("new Array", "__arr")
    py = re.sub(r"\btrue\b", "True", py)
    py = re.sub(r"\bfalse\b", "False", py)
    # remove remaining identifiers like this.foo
    py = re.sub(r"this\.\w+", "0", py)
    try:
        return eval(py, {"__builtins__": {}}, {
            "__round": lambda x: int(math.floor(x + 0.5)),
            "__ceil": math.ceil,
            "__floor": math.floor,
            "__arr": lambda *a: list(a),
        })
    except Exception:
        return expr


def main():
    src = open(sys.argv[1], encoding="utf-8").read()
    out = sys.argv[2]
    consts = load_consts(src)
    groups = {}
    result = {}
    cur = None
    for line in src.splitlines():
        s = line.strip()
        m = re.match(r"(?:var )?(_loc\d+_)(?::\*)? = *new Object\(\);", s)
        if m:
            cur = m.group(1)
            groups[cur] = {}
            continue
        m = re.match(r"var (_loc\d+_):\* = *undefined;", s)
        if m:
            cur = m.group(1)
            groups.setdefault(cur, {})
            continue
        m = re.match(r"(?:var )?(_loc\d+_)\.(\w+) = (.*);$", s)
        if m and m.group(1) in groups:
            groups[m.group(1)][m.group(2)] = eval_expr(m.group(3), consts)
            continue
        m = re.match(r"this\.(\w+)\.(\w+) = (_loc\d+_);", s)
        if m and m.group(3) in groups:
            result.setdefault(m.group(1), {})[m.group(2)] = dict(groups[m.group(3)])
    json.dump(result, open(out, "w", encoding="utf-8"), indent=1)
    print({k: len(v) for k, v in result.items()})


if __name__ == "__main__":
    main()
