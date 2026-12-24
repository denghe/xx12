# Build pause-notification (sendPauseNotification) atlases & button patches.
# Inputs:
#  - FFDec sprite PNG exports in C:/Soft/kr_clips/pn_modal (7606 Goblin, 7335 Reinf, 7344 Fireball, 7162 TipChallenges)
#  - Original live captures (in build/Release/ref_*.png, produced via capshell sendnote / card click + evn on butClose)
#  - Existing assets/sprites/NotificationPowerFireball.png and NotificationPowerReinforcement.png
#    (50-frame 587x456 16-col atlases; cell 33 idle is upgraded to the live-baked idle pixels).

import glob
import json
import os
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC_SPR = os.path.join(HERE, "assets", "sprites")
MOD = r"C:/Soft/kr_clips/pn_modal"


def sub_dir(sid):
    return next(d for d in glob.glob(os.path.join(MOD, f"DefineSprite_{sid}_*")))


def pack_grid(frames, out_path, cols):
    w, h = frames[0].size
    rows = (len(frames) + cols - 1) // cols
    atlas = Image.new("RGBA", (w * cols, h * rows), (0, 0, 0, 0))
    for i, im in enumerate(frames):
        atlas.paste(im, ((i % cols) * w, (i // cols) * h))
    atlas.save(out_path)
    print("wrote", os.path.basename(out_path), atlas.size)
    return (w, h, cols, rows, len(frames))


def load_rgb(name):
    for cand in (name + ".png", "ref_" + name + ".png"):
        p = os.path.join(HERE, "build", "Release", cand)
        if os.path.exists(p):
            return np.asarray(Image.open(p).convert("RGB"), dtype=np.float32)
    raise FileNotFoundError(name)


def main():
    # tag, symbol id, idle 0-based index, live idle name, approx top-left, close patch prefix
    specs = [
        ("Goblin", 7606, 33, "gob_idle", (13, 79), "gb"),
        ("Reinf", 7335, 33, "rei_idle", (64, 88), "ri"),
        ("Fireball", 7344, 33, "fb_idle", (64, 88), "fi"),
        ("Tip", 7162, 17, "tip_idle", (84, 31), "ti"),
    ]
    # Measure top-lefts (fixed from paper alignment, stored here for reproducibility)
    toplefts = {"Goblin": (13, 79), "Reinf": (64, 88), "Fireball": (64, 88), "Tip": (84, 31)}
    modal_meta = {}

    for tag, sid, idle_idx, live_name, _, _ in specs:
        sdir = sub_dir(sid)
        nframes = len(glob.glob(os.path.join(sdir, "*.png")))
        cw, ch = Image.open(os.path.join(sdir, "1.png")).size
        idle_im = Image.open(f"{SRC_SPR}/ModalIdle{tag}.png").convert("RGBA")
        assert idle_im.size == (cw, ch)
        tx, ty = toplefts[tag]
        live_idle = load_rgb(live_name)

        # Save 1x1 static idle atlas entry for direct reuse
        modal_meta[tag] = {"atlas": f"ModalIdle{tag}", "topleft": (tx, ty), "size": (cw, ch), "idleIdx": idle_idx}

        # Build / update full animation atlas
        if tag in ("Reinf", "Fireball"):
            name = "NotificationPowerReinforcement" if tag == "Reinf" else "NotificationPowerFireball"
            apath = os.path.join(SRC_SPR, f"{name}.png")
            atlas = Image.open(apath).convert("RGBA")
            # overwrite cell 33 (16 cols)
            atlas.paste(idle_im, ((idle_idx % 16) * cw, (idle_idx // 16) * ch))
            atlas.save(apath)
            print("updated idle cell 33 in", name)
            modal_meta[tag].update({"animAtlas": name, "cols": 16, "count": 50, "cell": (cw, ch)})
        else:
            frames = [Image.open(f"{sdir}/{i+1}.png").convert("RGBA") for i in range(nframes)]
            frames[idle_idx] = idle_im
            anim_name = f"ModalAnim{tag}"
            cols = 6 if tag == "Goblin" else 5
            rows = (len(frames) + cols - 1) // cols
            pack_grid(frames, os.path.join(SRC_SPR, f"{anim_name}.png"), cols)
            modal_meta[tag].update({"animAtlas": anim_name, "cols": cols, "count": len(frames), "cell": (cw, ch)})

        # Close button over / press rectangular patches: pre-verified boxes measured on the original live captures.
        # (patch boxes are union of button idle rect and over/press diff clusters; pixels copied directly from live over/press.)
        key = live_name.split("_")[0]
        ov = load_rgb(f"{key}_over")
        pr = load_rgb(f"{key}_press")
        boxes = {
            "Goblin": ((405, 340, 567, 418), (402, 363, 570, 424)),
            "Reinf": ((451, 352, 570, 409), (433, 350, 586, 415)),
            "Fireball": ((440, 377, 559, 434), (433, 376, 579, 438)),
            "Tip": ((413, 443, 575, 521), (410, 448, 578, 527)),
        }
        idle_box, (bx0, by0, bx1, by1) = boxes[tag]
        bw, bh = bx1 - bx0, by1 - by0
        for st_name, src_arr in (("Over", ov), ("Press", pr)):
            patch = src_arr[by0:by1, bx0:bx1].astype(np.uint8)
            rgba = np.dstack([patch, np.full((bh, bw), 255, dtype=np.uint8)])
            pname = f"ModalBtn{tag}{st_name}"
            Image.fromarray(rgba).save(os.path.join(SRC_SPR, f"{pname}.png"))
            modal_meta[tag][st_name + "Atlas"] = pname
        modal_meta[tag]["btnBox"] = (bx0, by0, bx1, by1)
        modal_meta[tag]["btnIdleBox"] = idle_box

    out_json = os.path.join(HERE, "tools", "pause_modals.json")
    json.dump(modal_meta, open(out_json, "w", encoding="utf-8"), indent=1)
    print("wrote", out_json)


if __name__ == "__main__":
    main()
