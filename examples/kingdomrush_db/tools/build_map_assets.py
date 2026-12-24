"""Pack the world-map assets used by the ported menu.

Sources are FFDec sprite exports under C:\\Soft\\kr_clips (see tools/capshell and
COMPARE.md for how they were produced).  Everything here is original art from
kingdom-rush-12141.swf -- nothing is redrawn by hand.
"""
import glob
import os
import shutil

from PIL import Image

CLIPS = r"C:\Soft\kr_clips"
ASSETS = r"C:\Codes\xx12\examples\kingdomrush_db\assets"

# name -> (export dir, frame numbers, output cell box is the union of frames)
SHEETS = {
    "MapFlag": (r"thumb", [1, 2, 3, 4, 5], None),
    "MapBtnMenu": (r"mapbtn\4755", [1, 2, 3], None),
    "MapBtnUpgrade": (r"mapbtn\4741", [1, 2, 3], None),
    "MapBtnHero": (r"mapbtn\4781", [1, 2, 3], None),
    "MapBtnEncyclopedia": (r"mapbtn\4788", [1, 2, 3], None),
    "MapBtnAchievements": (r"mapbtn\4795", [1, 2, 3], None),
    "MapBtnPremium": (r"mapbtn\4748", [1, 2, 3, 4, 5, 6], None),
    # the mute cross is a separate child (char 4094) -- exported from a stripped copy
    "MapBtnMusic": (r"nox\4095", [1, 2], None),
    "MapBtnSound": (r"nox\4098", [1, 2], None),
    "SignStart": (r"mapbtn\374", list(range(1, 10)), None),
}


def frames_of(pattern):
    return {int(os.path.splitext(os.path.basename(f))[0]): f
            for f in glob.glob(os.path.join(pattern, "**", "*.png"), recursive=True)}


def pack(name, sub, wanted):
    files = frames_of(os.path.join(CLIPS, sub))
    missing = [w for w in wanted if w not in files]
    if missing:
        raise SystemExit(f"{name}: missing frames {missing}")
    ims = [Image.open(files[w]).convert("RGBA") for w in wanted]
    w = max(i.width for i in ims)
    h = max(i.height for i in ims)
    sheet = Image.new("RGBA", (w * len(ims), h), (0, 0, 0, 0))
    for i, im in enumerate(ims):
        sheet.alpha_composite(im, (i * w, 0))
    out = os.path.join(ASSETS, "sprites", name + ".png")
    sheet.save(out)
    print(f"{name}: {len(ims)} frames {w}x{h} -> {out}")
    return w, h, len(ims)


def main():
    os.makedirs(os.path.join(ASSETS, "sprites"), exist_ok=True)
    shutil.copyfile(r"C:\Soft\krdb_export\images\4719.png", os.path.join(ASSETS, "map.png"))
    print("map.png <- 4719.png")
    for name, (sub, wanted, _) in SHEETS.items():
        pack(name, sub, wanted)

    # star badge: cut out of the (now digit-free) MapStarProgress plate.  The plate's
    # wood is much darker than the badge, so a soft luminance key isolates the star.
    import numpy as np
    plate = Image.open(os.path.join(ASSETS, "sprites", "MapStarProgress.png")).convert("RGBA")
    star = plate.crop((106, 104, 144, 138)).convert("RGB")
    arr = np.array(star).astype(np.int16)
    alpha = np.clip((arr.mean(2) - 90) * 10, 0, 255).astype(np.uint8)
    Image.fromarray(np.dstack([np.array(star), alpha]), "RGBA").save(
        os.path.join(ASSETS, "sprites", "MapStarIcon.png"))
    print("MapStarIcon: 38x34 (luminance keyed)")


if __name__ == "__main__":
    main()
