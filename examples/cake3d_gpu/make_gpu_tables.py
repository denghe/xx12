import re
import sys
from pathlib import Path

source = Path(sys.argv[1]).read_text(encoding="utf-8")
output = Path(sys.argv[2])

def array(name):
    match = re.search(rf"{name}\[\]\s*=\s*\{{(.*?)\}};", source, re.S)
    if not match:
        raise SystemExit(f"missing {name}")
    values = re.findall(r"-?\d+", match.group(1))
    return values

edge = array("edgeTable")
tri = array("triTable")
if len(edge) != 256 or len(tri) != 4096:
    raise SystemExit(f"unexpected table sizes: edge={len(edge)} tri={len(tri)}")
counts = [str(tri[i:i + 16].index('-1')) for i in range(0, len(tri), 16)]
if any(int(count) % 3 for count in counts):
    raise SystemExit("incomplete triangle in marching cubes table")

def format_values(values, width):
    return "\n".join("    " + ", ".join(values[i:i + width]) + ","
                     for i in range(0, len(values), width))

output.write_text(
    "// Generated from examples/cake3d/tables.h. Do not edit.\n"
    "static const uint vertexCount[256] = {\n" + format_values(counts, 16) + "\n};\n"
    "static const int edgeTable[256] = {\n" + format_values(edge, 16) + "\n};\n"
    "static const int triTable[4096] = {\n" + format_values(tri, 16) + "\n};\n",
    encoding="utf-8")
