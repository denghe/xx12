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

def float_array(name):
    match = re.search(rf"{name}\[\]\s*=\s*\{{(.*?)\}};", source, re.S)
    if not match:
        raise SystemExit(f"missing {name}")
    values = re.findall(r"-?\d+(?:\.\d+)?f?", match.group(1))
    return values

edge = array("edgeTable")
tri = array("triTable")
if len(edge) != 256 or len(tri) != 4096:
    raise SystemExit(f"unexpected table sizes: edge={len(edge)} tri={len(tri)}")
counts = [str(tri[i:i + 16].index('-1')) for i in range(0, len(tri), 16)]
if any(int(count) % 3 for count in counts):
    raise SystemExit("incomplete triangle in marching cubes table")

ico = float_array("icosahedron")
dodeca = float_array("dodecahedron")
ico_index = array("icosahedronIndices")
dodeca_index = array("dodecahedronIndices")
if len(ico) != 12 * 3 or len(dodeca) != 20 * 3 or len(ico_index) != 60 or len(dodeca_index) != 108:
    raise SystemExit(f"unexpected crystal table sizes: {len(ico)} {len(dodeca)} {len(ico_index)} {len(dodeca_index)}")

def format_values(values, width):
    return "\n".join("    " + ", ".join(values[i:i + width]) + ","
                     for i in range(0, len(values), width))

def format_float3(values):
    entries = []
    for i in range(0, len(values), 3):
        entries.append("float3(" + ", ".join(values[i:i + 3]) + ")")
    return ",\n".join("    " + entry for entry in entries) + ","

output.write_text(
    "// Generated from examples/cake3d/tables.h. Do not edit.\n"
    "static const uint vertexCount[256] = {\n" + format_values(counts, 16) + "\n};\n"
    "static const int edgeTable[256] = {\n" + format_values(edge, 16) + "\n};\n"
    "static const int triTable[4096] = {\n" + format_values(tri, 16) + "\n};\n"
    "static const float3 icosahedron[12] = {\n" + format_float3(ico) + "\n};\n"
    "static const int icosahedronIndices[60] = {\n" + format_values(ico_index, 12) + "\n};\n"
    "static const float3 dodecahedron[20] = {\n" + format_float3(dodeca) + "\n};\n"
    "static const int dodecahedronIndices[108] = {\n" + format_values(dodeca_index, 12) + "\n};\n",
    encoding="utf-8")
