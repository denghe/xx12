"""Pair every Adobe sample by timestamp. Keep timing, sprite and scene checks separate."""
import argparse
import csv
import json
import math
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw
from action_matrix_test import MODES, HEROES, trace, inputs
from flag_hidden_test import Reference, parse, pixels

FIELD = (0,64,512,480)
BACKGROUND = Image.new("RGB",(160,112),"#666666")


def load(path):
    with Image.open(path) as image:
        return image.convert("RGB")


def pose(pic):
    box = ImageChops.difference(pic,BACKGROUND).getbbox()
    if box:
        sprite = pic.crop(box)
        return (sprite.size,sprite.tobytes())
    return None


def door(image, ref, camera):
    # Compare the doorway and the bricks on both sides, including the old
    # right-side ghost. Flash snaps fractional scroll to a pixel on rasterization.
    x = ref.exit-92
    clean = ref.map.crop((x,316,x+124,416))
    return min(pixels(clean,image.crop((x-c,316,x-c+124,416)))
               for c in {math.floor(camera),math.ceil(camera)})


def compare(ref, flash, cpp, out, hero, mode):
    name = f"{hero}_{mode}"
    folder = out/name
    folder.mkdir()
    original = flash/name
    native = cpp/mode/hero/"flag_frames"
    rows = trace(original)
    keys = inputs(rows,mode)
    game = [parse(line) for line in (native/"flag_frames.log").read_text().splitlines()]
    if (native.parent/"input.txt").read_text()!=keys or [r["frame"] for r in game]!=list(range(len(keys.splitlines())-1)):
        raise ValueError(f"Bad replay {name}")
    if any(float(rows[0][i])!=game[0][k] for i,k in ((6,"x"),(7,"y"))) or int(rows[0][12])!=game[0]["power"]+1:
        raise ValueError(f"Incompatible starting state {name}")
    native_poses = set()
    for j in range(len(game)):
        native_poses.add(pose(load(native/f"actor_{j}.png").crop((0,0,160,112))))
        if not (native/f"{hero}_{j}.png").is_file():
            raise ValueError(f"Missing stage {name}/{j}")
    report = dict(compared=len(rows),cppTicks=len(game),sameActor=0,sameField=0,unseenFrames=[],
                  maxWorldDx=0,maxWorldDy=0,hiddenFlash=0,hiddenCpp=0,doorResidualFlash=0,doorResidualCpp=0)
    sheet = Image.new("RGB",(6*240,126),"#242932")
    draw = ImageDraw.Draw(sheet)
    targets = dict(move=[0,240,570,1160,1450,1950],shoot=[0,180,218,265,330,450],
                   brick=[0,180,260,330,420,560],up=[0,260,530,1260,1670,2650],
                   pipe=[500,950,3000,4050,4450,4900],flag=[400,1260,1700,2150,2580,3150])[mode]
    samples = {min(range(len(rows)),key=lambda i:abs(int(rows[i][1])-t)):k for k,t in enumerate(targets)}
    log = []
    for i,row in enumerate(rows):
        ms = int(row[1])
        j = (ms*60+500)//1000
        r = game[j]
        # The action harness keeps the Adobe-era camera; compare its original
        # 512px left viewport against the 854x480 widescreen backbuffer.
        a,b = load(original/f"{i}.png"),load(native/f"{hero}_{j}.png").crop((0,0,512,480))
        actor = load(original/f"actor_{i}.png")
        other = load(native/f"actor_{j}.png").crop((0,0,160,112))
        ImageChops.difference(a,b).save(folder/f"diff_{i}.png",compress_level=1)
        field = pixels(a.crop(FIELD),b.crop(FIELD))
        hud = pixels(a.crop((0,0,512,64)),b.crop((0,0,512,64)))
        change = pixels(actor,other)
        dx,dy = r["x"]-float(row[6]),r["y"]-float(row[7])
        report["maxWorldDx"] = max(report["maxWorldDx"],round(abs(dx),2))
        report["maxWorldDy"] = max(report["maxWorldDy"],round(abs(dy),2))
        report["sameField"] += field==0
        report["sameActor"] += change==0
        missing = pose(actor) not in native_poses
        if missing:
            report["unseenFrames"].append(i)
        residual = 0
        if mode=="flag" and row[11]=="false":
            residual = door(a,ref,-float(row[20]))
            report["doorResidualFlash"] += residual
            report["hiddenFlash"] += 1
            report.setdefault("flashEntry",[ms,float(row[6])])
        if i in samples or missing or residual or (field and "firstFieldDiff" not in report):
            if field:
                report.setdefault("firstFieldDiff",i)
            pair = Image.new("RGB",(1536,480))
            for x,pic in enumerate((a,b,ImageChops.difference(a,b))):
                pair.paste(pic,(x*512,0))
            pair.save(folder/f"pair_{i}.png")
        if i in samples:
            x = samples[i]*240
            draw.text((x+3,2),f"{hero}    {ms}ms    F{i} / C{j}")
            for k,pic in enumerate((a,b)):
                cx = round(float(row[8]) if k==0 else r["x"]-r["camera"])
                cy = round(float(row[9]) if k==0 else r["y"])
                sheet.paste(pic.crop((cx-59,cy-98,cx+59,cy+7)),(x+k*120,20))
        log.append([i,ms,j,row[4],round(dx,3),round(dy,3),change,field,hud,int(missing),residual])
    if mode=="flag":
        for j,r in enumerate(game):
            if r["hidden"]:
                report.setdefault("cppEntry",[round(j*1000/60),r["x"]])
                report["hiddenCpp"] += 1
                value = door(load(native/f"{hero}_{j}.png"),ref,r["camera"])
                report["doorResidualCpp"] += value
                if value:
                    load(native/f"{hero}_{j}.png").save(folder/f"door_{j}.png")
        if not report["hiddenFlash"] or not report["hiddenCpp"]:
            raise ValueError(f"No doorway contact in {name}")
    with (folder/"frames.csv").open("w",newline="") as f:
        csv.writer(f).writerows([["flash","ms","cpp","label","dx","dy","actorPixels","fieldPixels",
                                  "hudPixels","absentFromCppPoseSet","doorResidualFlash"],*log])
    sheet.save(folder/"samples.png")
    (folder/"summary.json").write_text(json.dumps(report,indent=2))
    return report,log,sheet


def main(flash,cpp,out,modes):
    out.mkdir(parents=True)
    ref = Reference()
    results,viewer = {},{}
    for mode in modes:
        sheet = Image.new("RGB",(1440,126*6))
        for k,hero in enumerate(HEROES):
            name = f"{hero}_{mode}"
            result,frames,strip = compare(ref,flash,cpp,out,hero,mode)
            results[name] = result
            viewer[name] = frames
            sheet.paste(strip,(0,k*126))
        sheet.save(out/f"{mode}.png")
        print(mode,flush=True)
    (out/"summary.json").write_text(json.dumps(results,indent=2))
    page = """<!doctype html><meta charset="utf-8"><title>Adobe / C++</title>
<style>body{background:#181c26;color:#eee;font:16px system-ui}img{width:32%;image-rendering:pixelated}
input{width:60%}pre{white-space:pre-wrap}canvas{width:32%;image-rendering:pixelated}</style>
<p>Adobe Flash Player　/　C++ Debug　/　RGB 绝对差值　　← → 逐帧</p>
<select id="caseName"></select> <input type="range" id="slider" min="0" value="0">
<pre id="info"></pre><img id="left"> <img id="right"> <img id="diff">
<script>const data=ROWS;
const sel=document.querySelector('select'), bar=document.querySelector('input');
for(let k in data)sel.add(new Option(k,k));
function show(){
 const key=sel.value, [hero,mode]=key.split('_'), rows=data[key];
 bar.max=rows.length-1;
 const [i,ms,j,label,x,y,actor,field,hud,missing,door]=rows[+bar.value];
 document.querySelector('#info').textContent=
 `Flash ${i}  ${ms} ms  ${label}    C++ ${j}    Δx ${x}  Δy ${y}    角色 ${actor} px  场景 ${field} px  HUD ${hud} px  门口残留 ${door} px`;
 document.querySelector('#left').src='FLASH/'+key+'/'+i+'.png';
 document.querySelector('#right').src='CPP/'+mode+'/'+hero+'/flag_frames/'+hero+'_'+j+'.png';
 document.querySelector('#diff').src=key+'/diff_'+i+'.png';
}
bar.oninput=show; sel.onchange=()=>{bar.value=0;show()};
document.onkeydown=e=>{if(['ArrowLeft','ArrowRight'].includes(e.key)){
 e.preventDefault();bar.value=+bar.value+(e.key=='ArrowRight'?1:-1);show()}};show()</script>"""
    import os
    page = page.replace("ROWS",json.dumps(viewer,ensure_ascii=False))
    for tag,path in (("FLASH",flash),("CPP",cpp)):
        page = page.replace(tag,Path(os.path.relpath(path,out)).as_posix())
    (out/"index.html").write_text(page,encoding="utf-8")


if __name__=="__main__":
    p = argparse.ArgumentParser()
    p.add_argument("--modes",nargs="+",choices=MODES,default=MODES[:-1])
    for option in ("flash","cpp","out"):
        p.add_argument("--"+option,type=Path,required=True)
    args = p.parse_args()
    main(args.flash.resolve(),args.cpp.resolve(),args.out.resolve(),args.modes)
