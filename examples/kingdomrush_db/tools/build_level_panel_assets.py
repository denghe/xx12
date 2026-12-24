"""Pack the real LevelSelect parts (sprite 3664's children) into atlases.

The composed panel (3664) bakes one level's title/rules/thumbnail into the bitmap, but
its children are modular:  3529 = clean wood plate, 3473 = gold ribbon, 3576 = 19 title
plaques, 3621 = 19 thumbnails, 3634 = 19 heroic-rule blocks, 3659 = 19 iron-rule blocks,
3540 = difficulty dropdown, 3556 = close, 3663 = TO BATTLE.  Pack them so the port can
compose the genuine panel for any level.
"""
import glob
import os

from PIL import Image

CLIPS = r"C:\Soft\kr_clips\ls_children"
ASSETS = r"C:\Codes\xx12\examples\kingdomrush_db\assets\sprites"

SHEETS = {
    "LevelPanelPlate": (r"s3529", [1]),
    "LevelBanner": (r"s3473", [1]),
    "LevelTitle": (r"s3576", list(range(1, 20))),
    "LevelThumb": (r"s3621", list(range(1, 20))),
    "LevelRulesHeroic": (r"s3634", list(range(1, 20))),
    "LevelRulesIron": (r"s3659", list(range(1, 20))),
    "LevelDiff": (r"s3540", list(range(1, 8))),
    "LevelClose": (r"s3556", [1, 2, 3]),
    "LevelBattle": (r"s3663", [1, 2]),
}


def frames_of(root):
    return {int(os.path.splitext(os.path.basename(f))[0]): f
            for f in glob.glob(os.path.join(CLIPS, root, "**", "*.png"), recursive=True)}


def pack(name, root, wanted):
    files = frames_of(root)
    if not files:
        raise SystemExit(f"{name}: no png under {root}")
    if wanted == [1] and 1 not in files:
        only = glob.glob(os.path.join(CLIPS, root, "**", "*.png"), recursive=True)
        if len(only) == 1:                      # single shape export named <id>.png
            files = {1: only[0]}
    missing = [w for w in wanted if w not in files]
    if missing:
        raise SystemExit(f"{name}: missing {missing} in {root}")
    ims = [Image.open(files[w]).convert("RGBA") for w in wanted]
    w = max(i.width for i in ims)
    h = max(i.height for i in ims)
    sheet = Image.new("RGBA", (w * len(ims), h), (0, 0, 0, 0))
    for i, im in enumerate(ims):
        sheet.alpha_composite(im, (i * w, 0))
    out = os.path.join(ASSETS, name + ".png")
    sheet.save(out)
    print(f"{name}: {len(ims)}f {w}x{h} -> {out}")
    return w, h, len(ims)


def main():
    os.makedirs(ASSETS, exist_ok=True)
    for name, (root, wanted) in SHEETS.items():
        pack(name, root, wanted)


if __name__ == "__main__":
    main()
