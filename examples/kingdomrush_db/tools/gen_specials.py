# Generates src/data_specials.h from tools/settings.json (SWF GameSettings.as dump).
# Values are raw frames at 30 Hz / SWF units exactly as stored in settings.json.
import json, os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = json.load(open(os.path.join(ROOT, 'tools', 'settings.json'), encoding='utf-8'))

def item(key, label, cost1, costNext, maxlv, cd, p):
    p = (list(p) + [0] * 6)[:6]
    return key, label, cost1, costNext, maxlv, cd, p

A = S['archers']; M = S['mages']; E = S['engineers']; B = S['soldiers']
sets = [
    (0, 1, [  # ranger
        item('poison', 'PSN', A['ranger']['poisonCost'], A['ranger']['poisonCostLevel'], A['ranger']['poisonLevels'],
             A['ranger']['poisonCoolDown'], [A['ranger']['poisonDuration'], A['ranger']['poisonDamage']]),
        item('thorn', 'THN', A['ranger']['thornCost'], A['ranger']['thornCostLevel'], A['ranger']['thornLevels'],
             A['ranger']['thornCoolDown'], [A['ranger']['thornMinEnemies'], A['ranger']['thornMaxEnemies'],
             A['ranger']['thornDuration'], A['ranger']['thornDamageTime'], A['ranger']['thornDamage'], 34]),
    ]),
    (0, 2, [  # musketeer
        item('sniper', 'SNP', A['musketeer']['sniperCost'], A['musketeer']['sniperCostLevel'], A['musketeer']['sniperLevels'],
             A['musketeer']['sniperCoolDown'], [A['musketeer']['sniperDamagePercent'], round(A['musketeer']['sniperRange'] * 100), 18]),
        item('shrapnel', 'SHR', A['musketeer']['shrapnelCost'], A['musketeer']['shrapnelCostLevel'], A['musketeer']['shrapnelLevels'],
             A['musketeer']['shrapnelCoolDown'], [A['musketeer']['shrapnelMinDamage'], A['musketeer']['shrapnelMaxDamage'],
             A['musketeer']['shrapnelArea'], round(A['musketeer']['shrapnelRange'] * 100), 16, 6]),
    ]),
    (1, 1, [  # arcane
        item('deathray', 'RAY', M['arcane']['deathRayCost'], M['arcane']['deathRayCostLevel'], M['arcane']['deathRayLevels'],
             M['arcane']['deathRayCoolDown'], [M['arcane']['deathRayLessCoolDown']]),
        item('teleport', 'TLP', M['arcane']['teleportCost'], M['arcane']['teleportCostLevel'], M['arcane']['teleportLevels'],
             M['arcane']['teleportCoolDown'], [M['arcane']['teleportMaxEnemies'], M['arcane']['teleportExtraEnemies'],
             M['arcane']['teleportNodes'], M['arcane']['teleportExtraNodes'], M['arcane']['teleportMaxTimes']]),
    ]),
    (1, 2, [  # sorcerer (menu order: elemental slot 0, polymorph slot 1)
        item('elemental', 'ELM', M['sorcerer']['elementalCost'], M['sorcerer']['elementalCostLevel'], M['sorcerer']['elementalLevels'],
             0, [M['sorcerer']['elementalMaxSize'], M['sorcerer']['elementalHealth'], M['sorcerer']['elementalExtraHealth'],
             M['sorcerer']['elementalMinDamage'], M['sorcerer']['elementalMaxDamage'], M['sorcerer']['elementalRange']]),
        item('polymorph', 'PLY', M['sorcerer']['polymorphCost'], M['sorcerer']['polymorphCostLevel'], M['sorcerer']['polymorphLevels'],
             M['sorcerer']['polymorphCoolDown'], [M['sorcerer']['polymorphDamage'], M['sorcerer']['polymorphLessCoolDown'],
             round(M['sorcerer']['polymorphSpeedMultiplier'] * 100)]),
    ]),
    (2, 1, [  # bfg (menu order: cluster slot 0, missile slot 1)
        item('cluster', 'CLU', E['bfg']['clusterCost'], E['bfg']['clusterCostLevel'], E['bfg']['clusterLevels'],
             E['bfg']['clusterCoolDown'], [E['bfg']['clusterArea'], E['bfg']['clusterMinDamage'], E['bfg']['clusterMaxDamage'],
             E['bfg']['clusterMinBombs'], E['bfg']['clusterIncrementBombs']]),
        item('missile', 'MSL', E['bfg']['missileCost'], E['bfg']['missileCostLevel'], E['bfg']['missileLevels'],
             E['bfg']['missileCoolDown'], [round(E['bfg']['missileRangeIncrement'] * 100), E['bfg']['missileArea'],
             E['bfg']['missileMinDamage'], E['bfg']['missileMaxDamage'], E['bfg']['missileIncrementDamage']]),
    ]),
    (2, 2, [  # tesla (menu order: overcharge slot 0, charged bolt slot 1)
        item('overcharge', 'OCH', E['tesla']['overchargeCost'], E['tesla']['overchargeCostLevel'], E['tesla']['overchargeLevels'],
             E['tesla']['overchargeCoolDown'], [E['tesla']['overchargeArea'], E['tesla']['overchargeMinDamage'],
             E['tesla']['overchargeMaxDamage'], E['tesla']['overchargeDamageIncrement'],
             round(E['tesla']['overchargeDisplayRatio'] * 100), 15]),
        item('charged', 'CHG', E['tesla']['chargedBoltCost'], E['tesla']['chargedBoltCostLevel'], E['tesla']['chargedBoltLevels'],
             E['tesla']['chargedBoltCoolDown'], [3, E['tesla']['chargedBoltIncrementEnemies'], E['tesla']['chargedBoltRange']]),
    ]),
    (3, 1, [  # paladin
        item('healing', 'HEA', B['paladin']['healingCost'], B['paladin']['healingCostLevel'], B['paladin']['healingLevels'],
             B['paladin']['healingCoolDown'], [B['paladin']['healingMin'], B['paladin']['healingMax']]),
        item('holystrike', 'HOL', B['paladin']['holyStrikeCost'], B['paladin']['holyStrikeCostLevel'], B['paladin']['holyStrikeLevels'],
             0, [B['paladin']['holyStrikeRange'], B['paladin']['holyStrikeMinEnemies'], B['paladin']['holyStrikeMinDamage'],
             B['paladin']['holyStrikeMaxDamage'], B['paladin']['holyStrikeChance']]),
        item('shield', 'SHD', B['paladin']['shieldCost'], B['paladin']['shieldCostLevel'], B['paladin']['shieldLevels'],
             0, [B['paladin']['shieldArmor'], B['paladin']['shieldMaxSize']]),
    ]),
    (3, 2, [  # barbarian
        item('throwing', 'AXE', B['barbarian']['throwingCost'], B['barbarian']['throwingCostLevel'], B['barbarian']['throwingLevels'],
             B['barbarian']['throwingCoolDown'], [B['barbarian']['throwingRange'], B['barbarian']['throwingMinRange'],
             B['barbarian']['throwingMinDamage'], B['barbarian']['throwingMaxDamage'], B['barbarian']['throwingIncrementDamage'],
             B['barbarian']['throwingIncrementRange']]),
        item('dual', 'DWL', B['barbarian']['dualWeaponsCost'], B['barbarian']['dualWeaponsCostLevel'], B['barbarian']['dualWeaponsLevels'],
             0, [B['barbarian']['dualWeaponsIncrementDamage']]),
        item('nets', 'NET', B['barbarian']['huntingNetsCost'], B['barbarian']['huntingNetsCostLevel'], B['barbarian']['huntingNetsLevels'],
             B['barbarian']['huntingNetsCoolDown'], [B['barbarian']['huntingNetsRange'], B['barbarian']['huntingNetsDuration'],
             B['barbarian']['huntingNetsNewSpeed'], B['barbarian']['huntingNetsNewSpeedIncrement']]),
    ]),
]

L = []
L.append('// Generated by tools/gen_specials.py from tools/settings.json (SWF GameSettings.as). Do not edit by hand.')
L.append('// Special params p[0..5] are raw SWF frames (30 Hz) / counts / damage; see the per-key comments in game.cpp.')
L.append('#pragma once')
L.append('namespace kr {')
L.append('')
L.append('struct TowerSpecialDef {')
L.append('    char const* key; char const* label;')
L.append('    int cost1, costNext, maxLevel;')
L.append('    int cd;            // cooldown in frames (0 = not timer driven)')
L.append('    int p[6];')
L.append('};')
L.append('struct TowerSpecSet { int type; int spec; TowerSpecialDef const* items; int count; };')
L.append('')
for si, (ty, sp, items) in enumerate(sets):
    L.append(f'static const TowerSpecialDef kSpecials_{si}[] = {{')
    for key, label, c1, cn, mx, cd, p in items:
        ps = ', '.join(str(int(x)) for x in p)
        L.append(f'    {{ "{key}", "{label}", {int(c1)}, {int(cn)}, {int(mx)}, {int(cd)}, {{ {ps} }} }},')
    L.append('};')
L.append('')
L.append('static const TowerSpecSet kTowerSpecSets[] = {')
for si, (ty, sp, items) in enumerate(sets):
    L.append(f'    {{ {ty}, {sp}, kSpecials_{si}, {len(items)} }},')
L.append('};')
L.append('')
L.append('} // namespace kr')
out = os.path.join(ROOT, 'src', 'data_specials.h')
open(out, 'w', encoding='utf-8', newline='\n').write('\n'.join(L) + '\n')
print('wrote', out, len(L), 'lines')
