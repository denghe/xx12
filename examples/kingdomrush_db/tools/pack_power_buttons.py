# Pack all 36 frames of PowerFireball (6926) and PowerReinforcement (6915) into 6x6 atlases.
# Frame labels (tools/labels.json): 0 idle, 1 refresh, 18 over, 19 selected, 20 opening.
import argparse
import os
import subprocess
import tempfile
from PIL import Image

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CELL_W, CELL_H = 55, 63
COLS, ROWS = 6, 6

JAVA = r"C:\Soft\tools\jre\jdk-21.0.13.1+2-jre\bin\java.exe"
FFDEC = r"C:\Soft\tools\ffdec\ffdec-cli.jar"


def export_frames(swf, out_dir):
    subprocess.run([
        JAVA, "-Xmx4g", "-jar", FFDEC,
        "-selectid", "6926,6915", "-format", "sprite:png",
        "-export", "sprite", out_dir, swf,
    ], check=True)


def pack(src_root, dst_dir):
    specs = [
        (6926, "PowerFireball"),
        (6915, "PowerReinforcement"),
    ]
    for sid, name in specs:
        sub = next(
            os.path.join(src_root, d)
            for d in os.listdir(src_root)
            if d.startswith(f"DefineSprite_{sid}_")
        )
        atlas = Image.new("RGBA", (CELL_W * COLS, CELL_H * ROWS), (0, 0, 0, 0))
        for i in range(36):
            im = Image.open(os.path.join(sub, f"{i + 1}.png")).convert("RGBA")
            assert im.size == (CELL_W, CELL_H), (im.size, name, i)
            atlas.paste(im, ((i % COLS) * CELL_W, (i // COLS) * CELL_H))
        out = os.path.join(dst_dir, f"{name}.png")
        atlas.save(out)
        print("wrote", out, atlas.size)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--swf", default=os.path.join(HERE, "kingdom-rush-12141.swf"))
    ap.add_argument("--from-dir", default=None, help="reuse an existing FFDec sprite export dir")
    args = ap.parse_args()
    dst = os.path.join(HERE, "assets", "sprites")
    if args.from_dir:
        pack(args.from_dir, dst)
    else:
        with tempfile.TemporaryDirectory(prefix="kr_powers_") as tmp:
            export_frames(args.swf, tmp)
            pack(tmp, dst)


if __name__ == "__main__":
    main()
