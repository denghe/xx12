"""Check shot recoil, block contact and both upgrades against the exported AS colors."""
import argparse
import json
import math
from pathlib import Path
import re
import time

from PIL import Image, ImageChops, ImageDraw

from flag_hidden_test import BUILD, HERE, HEROES, Reference, parse, pixels, run

HIT_Y = dict(zip(HEROES,(351.5,350,352.5,380,375,370)))


def colors(folder, hero, key):
    source = (folder / (hero+".as")).read_text(encoding="utf-8")
    matches = re.findall(key+r"_(\d)_(\d):uint\s*=\s*(\d+)", source)
    result = {(int(i),int(j)):int(color) for i,j,color in matches}
    return [[result[i,j] for i in range(1,4)] for j in range(1,4)]


def recolor(view, inputs, outputs):
    # Character.updClone compares the full ARGB value, including Simon's unused key.
    for src, dest in zip(inputs,outputs):
        if src>>24 != 255:
            continue
        dest += dest in inputs
        key = tuple(src.to_bytes(4,"big")[1:])
        replacement = tuple(dest.to_bytes(4,"big")[1:])
        mask = ImageChops.difference(view,Image.new("RGB",view.size,key))
        r,g,b = mask.split()
        equal = ImageChops.lighter(r,ImageChops.lighter(g,b)).point(lambda x: 0 if x else 255)
        view.paste(replacement,(0,0,*view.size),equal)


def expected(ref, hero, row, inputs, outputs, hit):
    f = int(row["frame"])
    x,y = math.floor(row["x"]+.5),math.floor(row["y"]+.5)
    if f==hit:
        y = math.floor(HIT_Y[hero]+.5)
    box = (172,320,248,416)
    view = Image.new("RGB",(512,480),"#5c94fc")
    phase = 0
    for start in (95,161):
        age = f-start
        if 0<=age and age*125/60<=80:
            left = x-16
            for digit in (1,0,0,0):
                ref.blit(view,"ScoreFont",digit,left,math.floor(377-age*125/60+.5))
                left += 8
    if hero=="Bill" and f<40:
        for start,bx,by,dx,dy in ((3,243,371,340/60,0),(16,244,401,340/60,0),
                                   (28,237.5,347,4.25,-4.25)):
            if f>=start:
                age = f-start+1
                ref.blit(view,"BillBullet",0,math.floor(bx+age*dx+.5),math.floor(by+age*dy+.5))
        if 15<=f<=21:
            ref.blit(view,"Bill",8,x,y+(2 if 16<=f<=19 else 0))
        else:
            offset = 2 if 3<=f<=6 else 3 if 28<=f<=31 else 0
            ref.blit(view,"BillLegs",2 if f==28 else 0,x,y-38)
            ref.blit(view,"BillTorso",2 if f==28 else 1 if 29<=f<=32 else 0,x,y-38+offset)
        box = (172,320,260,416)
    elif hero=="Simon" and f==40:
        ref.blit(view,hero,17,x,y)
    elif 40<=f<95 and row["y"]<416:
        if hero=="Simon" and f<hit:
            ref.blit(view,hero,15,x,y)
        else:
            ref.actor(view,hero,"flip" if hero=="Bill" else "fall",f-40,x,y,0,0)
    elif hero=="Mario" and 95<=f<155:
        ref.blit(view,hero,100+min(12,(f-95)//3),x,y)
    else:
        power = int(f>=155)+int(f>=221)
        if 95<=f<155 or 161<=f<221:
            age = f-(95 if f<155 else 161)
            phase = age//2%4
            if (hero=="MegaMan" and f<155) or (hero=="Samus" and f>=161):
                power += age//6%2
        if hero=="Mario":
            ref.blit(view,hero,(1,32,63)[power],x,y)
        else:
            ref.actor(view,hero,"hold",0,x,y,0,power)
    crop = view.crop(box)
    if phase:
        recolor(crop,inputs[power],outputs[phase-1])
    return box,crop


def check(out, sources, processes):
    ref = Reference()
    results = {}
    sheet = Image.new("RGB",(10*104,6*144),"#17202a")
    draw = ImageDraw.Draw(sheet)
    for index,hero in enumerate(HEROES):
        base = out/hero
        folder = base/"flag_frames"
        inputs = colors(sources,hero,"REPL_COLOR")
        outputs = (colors(sources,hero,"FLASH_COLOR") if hero in ("Simon","MegaMan")
                   else colors(sources,"Character","STAR_COLOR"))
        rows = [parse(r) for r in (folder/"flag_frames.log").read_text().splitlines()]
        if [r["frame"] for r in rows]!=list(range(1,226)):
            raise ValueError(f"{hero} incomplete capture")
        hit = int(next(r["frame"] for r in rows if r["coins"]))
        samples = [hit-1,hit,hit+2,95,97,99,101,155,165,221]
        failed = []
        total = 0
        with (base/"pixel_check.csv").open("w") as log:
            print("frame,mismatchedPixels,errors",file=log)
            for f,row in enumerate(rows,1):
                box,target = expected(ref,hero,row,inputs,outputs,hit)
                with Image.open(folder/f"{hero}_{f}.png") as pic:
                    rgb = pic.convert("RGB")
                actual = rgb.crop(box)
                wrong = pixels(target,actual)
                errors = []
                if wrong:
                    errors.append("pixels")
                    if not total:
                        target.save(base/f"expected_{f}.png")
                        ImageChops.difference(target,actual).save(base/f"diff_{f}.png")
                    total += wrong
                if row["crouch"] != (hero=="Bill" and 15<=f<=21):
                    errors.append("unexpected crouch")
                if row["transform"] != (155-f if 95<=f<155 else 221-f if 161<=f<221 else 0):
                    errors.append("freeze")
                if f==hit and row["y"]!=HIT_Y[hero]:
                    errors.append("ceiling contact")
                if errors:
                    failed.append(f)
                print(f"{f},{wrong},{'|'.join(errors)}",file=log)
                if f in samples:
                    u,v = samples.index(f)*104,index*144
                    draw.text((u+2,v+1),f"{hero}  {f}",fill="white")
                    sheet.paste(rgb.crop((160,292,260,416)),(u+2,v+18))
        results[hero] = dict(frames=len(rows),hitFrame=hit,failedFrames=failed,
                             mismatchedPixels=total,passed=not failed and processes[hero]["exitCode"]==0)
        print(hero,str(results[hero])[:240])
    sheet.save(out/"actions.png")
    sheet = Image.new("RGB",(6*164,3*216),"#17202a")
    draw = ImageDraw.Draw(sheet)
    for i,seq in enumerate(((2,3,4,5,6,7),(15,16,17,18,19,20),(27,28,29,30,31,32))):
        for j,f in enumerate(seq):
            with Image.open(out/"Bill"/"flag_frames"/f"Bill_{f}.png") as pic:
                crop = pic.crop((171,321,251,419)).resize((160,196),Image.Resampling.NEAREST)
            draw.text((j*164+2,i*216),f"Bill   frame {f}",fill="white")
            sheet.paste(crop,(j*164,i*216+17))
    sheet.save(out/"recoil.png")
    (out/"summary.json").write_text(json.dumps(results,indent=2))
    return all(v["passed"] for v in results.values())


if __name__=="__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--sources",type=Path,default=BUILD/"smc_audit/exp/scripts/com/smbc/characters")
    parser.add_argument("--exe",type=Path,default=BUILD/"examples"/HERE.name/(HERE.name+".exe"))
    parser.add_argument("--out",type=Path,default=BUILD/"smc_actions"/str(time.time_ns()))
    parser.add_argument("--recheck",type=Path)
    args = parser.parse_args()
    root = (args.recheck or args.out).resolve()
    print(root)
    if args.recheck:
        procs = json.loads((root/"processes.json").read_text())
    else:
        root.mkdir(parents=True)
        procs = run(args.exe.resolve(),root,actions=True)
    raise SystemExit(0 if check(root,args.sources,procs) else 1)
