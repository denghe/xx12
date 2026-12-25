"""Append two independent part collections: blender -b -P assemble.py -- 07 14."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shipkit import assemble

args = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
if len(args) != 2:
    raise SystemExit('Usage: blender -b -P assemble.py -- BODY DRILL')
assemble(*args)
