# Pack SignNewPower (symbol 382) 9 animation frames into a 9x1 atlas (144x54 per cell).
import argparse
import glob
import os
import subprocess
import tempfile
from PIL import Image

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
JAVA = r"C:\Soft\tools\jre\jdk-21.0.13.1+2-jre\bin\java.exe"
FFDEC = r"C:\Soft\tools\ffdec\ffdec-cli.jar"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--swf", default=os.path.join(HERE, "kingdom-rush-12141.swf"))
    args = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="kr_s382_") as tmp:
        subprocess.run([
            JAVA, "-Xmx4g", "-jar", FFDEC, "-selectid", "382", "-format", "sprite:png",
            "-export", "sprite", tmp, args.swf,
        ], check=True)
        sub = glob.glob(os.path.join(tmp, "DefineSprite_382_*"))[0]
        im0 = Image.open(os.path.join(sub, "1.png")).convert("RGBA")
        w, h = im0.size
        atlas = Image.new("RGBA", (w * 9, h), (0, 0, 0, 0))
        for i in range(9):
            im = Image.open(os.path.join(sub, f"{i + 1}.png")).convert("RGBA")
            assert im.size == (w, h)
            atlas.paste(im, (i * w, 0))
        out = os.path.join(HERE, "assets", "sprites", "SignNewPower.png")
        atlas.save(out)
        print("wrote", out, atlas.size)


if __name__ == "__main__":
    main()
