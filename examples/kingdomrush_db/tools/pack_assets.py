"""Pack FFDec sprite frame exports into atlases and build data_sprites.h.

- Each class becomes one horizontal/vertical grid atlas: assets/sprites/<Class>.png
- Frames are aligned bottom-center inside each cell (units/towers use feet anchor).
- Emits C++ header with atlas metadata + frame label -> frame index mapping.
"""
import json
import os
import shutil
import struct
import sys
from PIL import Image

# class name -> (directory prefix match, anchorY)
SPRITES = [
    # enemies
    "EnemyBandit", "EnemyBossBandit", "EnemyBossGoblinChieftain", "EnemyBrigand",
    "EnemyDarkKnight", "EnemyDemon", "EnemyDemonImp", "EnemyDemonMage", "EnemyDemonWolf",
    "EnemyDesintegrateNormal", "EnemyExplodeNormal", "EnemyFatOrc", "EnemyForestTroll",
    "EnemyGargoyle", "EnemyGoblin", "EnemyGoblinZapper", "EnemyGolemHead", "EnemyJuggernaut",
    "EnemyLavaElemental", "EnemyMarauder", "EnemyNecromancer", "EnemyOgre", "EnemyOrcArmored",
    "EnemyOrcWolfRider", "EnemyPillager", "EnemyPolymorphNormal", "EnemyRaider", "EnemyRocketeer",
    "EnemyRottenBoss", "EnemyRottenSpider", "EnemyRottenTree", "EnemySarelgaz", "EnemySarelgazSmall",
    "EnemyShadowArcher", "EnemyShaman", "EnemySheepGround", "EnemySheepFlying", "EnemySlayer",
    "EnemySpider", "EnemySpiderSmall", "EnemySpiderTiny", "EnemyThing", "EnemyTroll",
    "EnemyTrollAxeThrower", "EnemyTrollBoss", "EnemyTrollBrute", "EnemyTrollChieftain",
    "EnemyTrollSkater", "EnemyWhiteWolf", "EnemyWolf", "EnemyWolfSmall", "EnemyYeti",
    "EnemyYetiBoss", "EnemyZombie", "EnemySkeleton",
    # soldiers
    "SoldierMilitia", "SoldierKnight", "SoldierPaladin", "SoldierBarbarian", "SoldierElf",
    "SoldierReinforcementLevel2A", "SoldierReinforcementLevel3A", "SoldierReinforcementLevel4A",
    "SoldierHeroGerald",
    # towers
    "GTowerArcherStandar1", "GTowerArcherStandar2", "GTowerArcherStandar3",
    "GTowerMageStandar1", "GTowerMageStandar2", "GTowerMageStandar3",
    "GTowerSoldierStandar1", "GTowerSoldierStandar2", "GTowerSoldierStandar3",
    "GTowerEngineerStandar1", "GTowerEngineerStandar2", "GTowerEngineerStandar3",
    "TowerHolder", "TowerSoldierElfDestroyed",
    # projectiles / effects
    "Arrow", "ArrowEnemy", "BombCommon", "BombBfg", "BombShrapnel", "BoltSorcerer",
    "RayTesla", "RayArcaneCommon", "Blood", "BloodDecal", "Pop", "HitGroundSmoke",
    "ScorchedEarth", "TowerBuildingCloud", "TowerSellSmoke", "IceBlock",
    # ui
    "MenuBottom", "TowerMenu", "TowerMenuItem", "LifeBarSmall", "LifeBarMedium", "LifeBarBig",
    "WaveFlag", "Hud", "LevelSelectModeCampaign", "LevelSelectModeHeroic", "LevelSelectModeIron",
    "MenuVictory", "MenuVictoryHeroic", "MenuVictoryIron", "Map", "MapBlock", "MapStarProgress",
    "NotificationPowerFireball", "NotificationPowerReinforcement", "NotificationTowerLevel2",
]

ANCHOR_Y = {
    "Arrow": 0.5, "ArrowEnemy": 0.5, "BombCommon": 0.5, "BombBfg": 0.5, "BombShrapnel": 0.5,
    "BoltSorcerer": 0.5, "RayTesla": 0.5, "RayArcaneCommon": 0.5, "Pop": 0.5,
    "Blood": 0.5, "BloodDecal": 0.5, "HitGroundSmoke": 0.5, "ScorchedEarth": 0.5,
    "TowerBuildingCloud": 0.5, "TowerSellSmoke": 0.5, "LifeBarSmall": 0.5, "LifeBarMedium": 0.5,
    "LifeBarBig": 0.5, "MenuBottom": 0.5, "TowerMenu": 0.5, "TowerMenuItem": 0.5,
    "WaveFlag": 0.5, "Hud": 0.5, "MenuVictory": 0.5, "MenuVictoryHeroic": 0.5,
    "MenuVictoryIron": 0.5,
}


def find_dir(root, cls):
    for name in os.listdir(root):
        if name.endswith("_" + cls) or name.endswith("." + cls):
            return os.path.join(root, name)
    return None


def frame_score(im):
    """Penalize overlay artifacts (red targeting reticle / white sparkles)."""
    px = im.load()
    w, h = im.size
    score = 0
    for y in range(0, h, 2):
        for x in range(0, w, 2):
            r, g, b, a = px[x, y]
            if a < 40:
                continue
            if r > 170 and g < 90 and b < 90:
                score += 8
            elif r > 235 and g > 120 and g < 215 and b < 90:
                score += 4
            elif r > 243 and g > 232 and b > 225:
                score += 2
    return score


def choose_poses(cls, imgs, lab):
    """Pick the cleanest representative frame for each animation segment."""
    poses = {}
    for state in ("walking", "walkingUp", "walkingDown", "fighting", "dead", "idle"):
        if state not in lab:
            continue
        start = lab[state]
        end = lab.get(state + "End")
        if end is None or end <= start:
            end = start + 1
        best, best_score = start, None
        areas = []
        for i in range(start, min(end, len(imgs))):
            px = imgs[i].load()
            a = 0
            for y in range(0, imgs[i].height, 2):
                for x in range(0, imgs[i].width, 2):
                    if px[x, y][3] > 40:
                        a += 1
            areas.append(max(a, 1))
        max_area = max(areas) if areas else 1
        for n, i in enumerate(range(start, min(end, len(imgs)))):
            s = frame_score(imgs[i])
            if areas[n] < max_area * 0.55:
                s += 60
            if best_score is None or s < best_score:
                best, best_score = i, s
        poses[state] = best
    return poses


def main():
    sprite_root, labels_json, out_dir, header_path = sys.argv[1:5]
    labels = json.load(open(labels_json, encoding="utf-8"))["sprites"]
    os.makedirs(out_dir, exist_ok=True)
    entries = []
    poses = []
    for cls in SPRITES:
        d = find_dir(sprite_root, cls)
        if not d:
            print("MISSING", cls)
            continue
        files = sorted((f for f in os.listdir(d) if f.endswith(".png")),
                       key=lambda s: int(os.path.splitext(s)[0]))
        if not files:
            print("EMPTY", cls)
            continue
        imgs = [Image.open(os.path.join(d, f)).convert("RGBA") for f in files]
        cw = max(i.width for i in imgs)
        ch = max(i.height for i in imgs)
        n = len(imgs)
        cols = min(n, 16)
        rows = (n + cols - 1) // cols
        atlas = Image.new("RGBA", (cw * cols, ch * rows), (0, 0, 0, 0))
        for idx, im in enumerate(imgs):
            cx = (idx % cols) * cw + (cw - im.width) // 2
            cy = (idx // cols) * ch + (ch - im.height)
            atlas.alpha_composite(im, (cx, cy))
        atlas.save(os.path.join(out_dir, cls + ".png"), optimize=True)
        lab = {int(k): v for k, v in labels.get(cls, {}).get("labels", {}).items()}
        entries.append((cls, cw, ch, cols, rows, n, lab, ANCHOR_Y.get(cls, 1.0)))
        if cls.startswith("Enemy"):
            p = choose_poses(cls, imgs, {v: k for k, v in lab.items()})
            for state, idx in p.items():
                poses.append((cls, state, idx))
        print(f"{cls}: {n} frames {cw}x{ch} -> {cols}x{rows}")
    with open(header_path, "w", encoding="utf-8") as f:
        f.write("// Generated by tools/pack_assets.py - do not edit.\n#pragma once\n\n")
        f.write("struct SpriteSheetDef { char const* name; int cellW, cellH, cols, rows, count; float anchorY; };\n")
        f.write("static const SpriteSheetDef kSpriteSheets[] = {\n")
        for cls, cw, ch, cols, rows, n, lab, ay in entries:
            f.write(f'    {{"{cls}", {cw}, {ch}, {cols}, {rows}, {n}, {ay}f}},\n')
        f.write("};\n\n")
        f.write("struct SpriteLabelDef { char const* sprite; int frame; char const* label; };\n")
        f.write("static const SpriteLabelDef kSpriteLabels[] = {\n")
        for cls, cw, ch, cols, rows, n, lab, ay in entries:
            for k in sorted(lab):
                if 0 <= k < n:
                    f.write(f'    {{"{cls}", {k}, "{lab[k]}"}},\n')
        f.write("};\n\n")
        f.write("struct EnemyPoseDef { char const* sprite; char const* anim; int frame; };\n")
        f.write("static const EnemyPoseDef kEnemyPoses[] = {\n")
        for cls, state, idx in poses:
            f.write(f'    {{"{cls}", "{state}", {idx}}},\n')
        f.write("};\n")


if __name__ == "__main__":
    main()
