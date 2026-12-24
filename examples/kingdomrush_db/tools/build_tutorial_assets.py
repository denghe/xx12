# Build TutorialIntro (symbol 370) playhead atlases + SKIP/NEXT/GotIt over/press button atlases.
# Raw 370 export is 830x616 with symbol registration such that cropping at (127,52) and drawing
# at stage (-2, 1) aligns static pages 13/28/43 (indices 12/27/42) pixel-exactly with the live stage.
# Frame 0-based labels (SWF tags): 0 "in", 12 "enabled", 27 "enabled2", 42 "enabled3"; no "out" label.
import argparse
import glob
import os
import subprocess
import tempfile
from PIL import Image

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
JAVA = r"C:\Soft\tools\jre\jdk-21.0.13.1+2-jre\bin\java.exe"
FFDEC = r"C:\Soft\tools\ffdec\ffdec-cli.jar"
CROP_X, CROP_Y = 127, 52
CELL_W, CELL_H = 700, 600


def find_sub(root, sid):
    return next(d for d in glob.glob(os.path.join(root, f"DefineSprite_{sid}_*")) if os.path.isdir(d))


def pack_grid(cells, dst_path, cols):
    cw, ch = cells[0].size
    rows = (len(cells) + cols - 1) // cols
    atlas = Image.new("RGBA", (cw * cols, ch * rows), (0, 0, 0, 0))
    for i, im in enumerate(cells):
        atlas.paste(im, ((i % cols) * cw, (i // cols) * ch))
    atlas.save(dst_path)
    print("wrote", dst_path, atlas.size)


def build(src370, src270, src276, src281, out_dir):
    frames = []
    for idx in range(44):
        im = Image.open(os.path.join(src370, f"{idx + 1}.png")).convert("RGBA")
        cropped = Image.new("RGBA", (CELL_W, CELL_H), (0, 0, 0, 0))
        cropped.paste(im, (-CROP_X, -CROP_Y))
        frames.append(cropped)
    pack_grid(frames[:24], os.path.join(out_dir, "TutorialA.png"), 4)      # indices 0..23
    pack_grid(frames[24:], os.path.join(out_dir, "TutorialB.png"), 4)      # indices 24..43

    for name, sdir, cell in [
        ("TutBtnNext", src270, (188, 71)),
        ("TutBtnSkip", src276, (188, 84)),
        ("TutBtnGotIt", src281, (198, 89)),
    ]:
        # frame 2 = label "over", frame 3 = label "press"
        over = Image.open(os.path.join(sdir, "2.png")).convert("RGBA")
        press = Image.open(os.path.join(sdir, "3.png")).convert("RGBA")
        assert over.size == cell and press.size == cell, (name, over.size, press.size)
        pack_grid([over, press], os.path.join(out_dir, f"{name}.png"), 2)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--swf", default=os.path.join(HERE, "kingdom-rush-12141.swf"))
    ap.add_argument("--src370", default=r"C:/Soft/kr_clips/t370all")
    ap.add_argument("--src270", default=None)
    ap.add_argument("--src276", default=None)
    ap.add_argument("--src281", default=None)
    ap.add_argument("--from-exports", action="store_true")
    args = ap.parse_args()
    out_dir = os.path.join(HERE, "assets", "sprites")
    if args.from_exports:
        build(
            next(d for d in glob.glob(os.path.join(args.src370, "DefineSprite_370_*")) if os.path.isdir(d)),
            next(d for d in glob.glob(r"C:/Soft/kr_clips/tutb/DefineSprite_270_*")),
            next(d for d in glob.glob(r"C:/Soft/kr_clips/tutb/DefineSprite_276_*")),
            next(d for d in glob.glob(r"C:/Soft/kr_clips/tutb/DefineSprite_281_*")),
            out_dir,
        )
        return
    with tempfile.TemporaryDirectory(prefix="kr_tut_") as tmp:
        subprocess.run([
            JAVA, "-Xmx4g", "-jar", FFDEC, "-selectid", "370,270,276,281",
            "-format", "sprite:png", "-export", "sprite", tmp, args.swf,
        ], check=True)
        build(find_sub(tmp, 370), find_sub(tmp, 270), find_sub(tmp, 276), find_sub(tmp, 281), out_dir)


if __name__ == "__main__":
    main()
