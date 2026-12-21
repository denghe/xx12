"""Copy FFDec exports into stable runtime names used by the native port.

Run after exporting the SWF with JPEXS FFDec. The checked-in game only needs
the generated assets directory, while the original robokill.swf remains beside it.
"""
from pathlib import Path
import subprocess
import shutil

root = Path(__file__).resolve().parents[2]
export = root / "robokill_export2"
out = Path(__file__).resolve().parent / "assets"
(out / "images").mkdir(parents=True, exist_ok=True)
(out / "sounds").mkdir(parents=True, exist_ok=True)

for src in (export / "images").glob("*"):
    if not src.is_file():
        continue
    name = src.name.split("_GlobalSetup.Embeds_", 1)[-1]
    if name.endswith("_png.png"):
        name = name[:-8] + ".png"
    elif name.endswith("_jpg.png"):
        name = name[:-8] + ".jpg"
    shutil.copy2(src, out / "images" / name)

for src in (export / "sounds").glob("*"):
    if not src.is_file():
        continue
    name = src.name.split("_Sounds_", 1)[-1]
    name = name.replace("_embed_Sounds_", "_")
    if name.endswith(".mp3"):
        target = out / "sounds" / (name[:-4] + ".opus")
        subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-i", str(src),
                        "-c:a", "libopus", "-b:a", "24k", "-vbr", "off", str(target)], check=True)

print(f"prepared {len(list((out / 'images').glob('*')))} images and {len(list((out / 'sounds').glob('*')))} sounds")
