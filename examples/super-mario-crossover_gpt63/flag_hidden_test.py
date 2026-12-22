"""Verify six 1-1 captures or all 432 exits using isolated Debug instances."""
import ctypes as ct
from ctypes import wintypes as wt
import json
import math
import os
from pathlib import Path
import subprocess
import sys
import time

from PIL import Image, ImageChops, ImageDraw

HERE = Path(__file__).resolve().parent
BUILD = HERE.parents[1] / "cmake-build-debug"
HEROES = ("Mario", "Link", "Bill", "Simon", "MegaMan", "Samus")
# Widescreen logical backbuffer; check the field below the HUD plus a clear
# high-grab strip between the left score block and right-aligned WORLD/TIME.
WIDTH = 854
FIELD = (0, 64, WIDTH, 480)
# Clear strip between the left score block and the right-aligned WORLD/TIME HUD.
HIGH = (WIDTH//2-60, 0, WIDTH//2+60, 64)
DROP = math.ceil((344 - 102.4) * 60 / 220)
WALK = DROP + 18


class Startup(ct.Structure):
    _fields_ = [("cb", wt.DWORD), ("reserved", wt.LPWSTR), ("desktop", wt.LPWSTR),
                ("title", wt.LPWSTR), ("settings", wt.DWORD * 8),
                ("show", wt.WORD), ("size", wt.WORD), ("data", ct.c_void_p),
                ("handles", wt.HANDLE * 3)]


class Process(ct.Structure):
    _fields_ = [("process", wt.HANDLE), ("thread", wt.HANDLE),
                ("pid", wt.DWORD), ("tid", wt.DWORD)]


user = ct.WinDLL("user32", use_last_error=True)
kernel = ct.WinDLL("kernel32", use_last_error=True)
user.CreateDesktopW.restype = wt.HANDLE
user.CloseDesktop.argtypes = [wt.HANDLE]
kernel.WaitForSingleObject.argtypes = [wt.HANDLE, wt.DWORD]
kernel.CloseHandle.argtypes = [wt.HANDLE]
kernel.TerminateProcess.argtypes = [wt.HANDLE, wt.UINT]
kernel.GetExitCodeProcess.argtypes = [wt.HANDLE, ct.POINTER(wt.DWORD)]


def launch(exe, root, index, actions, args=(), extra_env=None):
    name = f"smc_flag_{os.getpid()}_{index}_{time.monotonic_ns()}"
    env = dict(os.environ, SMC_TEST_DIR=str(root), SMC_FLAG_TEST_HERO=str(index),
               SMC_ACTION_TEST="1" if actions else "0", LOCALAPPDATA=str(root))
    env.update(extra_env or {})
    block = ct.create_unicode_buffer("\0".join(f"{k}={v}" for k, v in
                                    sorted(env.items(), key=lambda kv: kv[0].upper())) + "\0")
    cmd = ct.create_unicode_buffer(subprocess.list2cmdline([str(exe),*args]))
    si = Startup(cb=ct.sizeof(Startup), desktop=f"WinSta0\\{name}")
    pi = Process()
    desktop = user.CreateDesktopW(name, None, None, 0, 0x01FF, None)
    if not desktop:
        raise ct.WinError(ct.get_last_error())
    try:
        if not kernel.CreateProcessW(None, cmd, None, None, False, 0x08000400, block,
                                     str(root), ct.byref(si), ct.byref(pi)):
            raise ct.WinError(ct.get_last_error())
    except BaseException:
        user.CloseDesktop(desktop)
        raise
    kernel.CloseHandle(pi.thread)
    return desktop, pi


def run(exe, out, jobs=None, actions=False, extra_env=None):
    cases = {}
    try:
        for name, index, manifest in jobs or [(h,i,None) for i,h in enumerate(HEROES)]:
            root = out / name
            root.mkdir()
            if manifest:
                (root/("input.txt" if actions else "cases.txt")).write_text(manifest)
            cases[name] = launch(exe, root, index, actions, extra_env=extra_env)
        timeout = float(os.environ.get("SMC_TEST_TIMEOUT", "600")) if jobs and not actions else 45
        deadline = time.monotonic() + timeout
        while any(kernel.WaitForSingleObject(pi.process, 0) for _, pi in cases.values()):
            if time.monotonic() >= deadline:
                raise TimeoutError("Flag capture did not finish")
            time.sleep(.05)
        results = {}
        for hero, (_, pi) in cases.items():
            code = wt.DWORD()
            if not kernel.GetExitCodeProcess(pi.process, ct.byref(code)):
                raise ct.WinError(ct.get_last_error())
            results[hero] = dict(pid=pi.pid, exitCode=code.value)
        (out/"processes.json").write_text(json.dumps(results, indent=2))
        return results
    finally:
        for desktop, pi in cases.values():
            if kernel.WaitForSingleObject(pi.process, 0) == 0x102:
                kernel.TerminateProcess(pi.process, 99)
                kernel.WaitForSingleObject(pi.process, 3000)
            kernel.CloseHandle(pi.process)
            user.CloseDesktop(desktop)


def rooms():
    lines = iter((HERE/"assets/levels.txt").read_text().splitlines())
    for header in lines:
        lv, room, _, sky, _, columns = header.split()
        world, level = map(int,lv.split("-"))
        def section():
            return [v.split() for v in iter(lambda: next(lines), "-1")]
        art, objects = section(), section()
        if any(s.startswith("flagPoleTop") for _,s in art):
            yield (world-1)*4+level-1, room, sky, int(columns), art, objects

def matrix_jobs():
    stages = list(rooms())
    assert len(stages)==24
    return [(f"{hero}_{p}",i,"".join(f"{stage} {room} {p}\n" for stage,room,*_ in stages))
            for p in range(3) for i,hero in enumerate(HEROES)]


class Reference:
    """Rebuild the field directly from level data and SWF sprites, without the C++ draw list."""
    def __init__(self):
        assets = HERE / "assets"
        atlas = Image.open(assets / "atlas.png").convert("RGBA")
        self.frames = {}
        tiles = {}
        for line in (assets / "frames.txt").read_text().splitlines():
            clip, n, label, *values = line.split()
            u, v, w, h, dx, dy = map(int, values)
            self.frames[clip, int(n)] = atlas.crop((u, v, u+w, v+h)), dx, dy
            if clip in ("Ground", "Brick", "Scenery"):
                tiles[label] = (clip, int(n))
        self.tiles = tiles
        self.load(next(rooms()))

    def load(self, area, approach_ticks=0):
        self.stage, _, sky, cols, art, objects = area
        self.map = Image.new("RGB", (cols*32,480), "#5c94fc" if sky=="skyBlue" else "black")
        self.black = sky=="black"
        self.battlements = []
        self.platforms = []
        self.pole = next(int(i)%cols*32+16 for i,a in art if a.startswith("flagPoleTop"))
        doors = []
        for pos, a in art:
            row, col = divmod(int(pos), cols)
            if col*32 < self.pole-WIDTH:
                continue
            label = a.split("&&")[0]
            if label in ("flagGreen","flagBlue"):
                self.flag = self.tiles[label]
            elif label.startswith("itemBlock") and label.endswith("Invisible"):
                continue  # Block::Hidden is not drawn until hit.
            elif label == "groundCanon":
                self.blit(self.map,"Canon",0,col*32,row*32)
            elif label.startswith("spring"):
                frame = 5 if label=="springGray" else 0
                self.blit(self.map,"Spring",frame,col*32+(16 if "shiftRight" in a else 0)+16,row*32+32)
            else:
                if row==8 and label.startswith("castle"):
                    self.battlements.append((label,col*32))
                if row==12 and label.endswith("DoorBottom"):
                    doors.append(col*32+16)
                self.blit(self.map,*self.tiles[label],col*32,row*32)
        for pos, obj in objects:
            row, col = divmod(int(pos),cols)
            if col*32 < self.pole-WIDTH-64:
                continue
            x = col*32+(32 if "shiftRight" in obj else 16)
            if obj=="levelExit":
                self.exit = x
            elif obj.startswith("platform&&"):
                width = int(obj.split("width=")[1].split("&&")[0])
                if "waveHorizontal" in obj:
                    # The 1-1 approach advances moving platforms before touching the pole.
                    x = ct.c_float(x+60*math.sin(approach_ticks*1.5/60)).value
                self.platforms.append((width-1,x,row*32))
            elif obj.startswith("coin") and not any(i==pos for i,_ in art):
                self.blit(self.map,"Coin",0,x,(row+1)*32)
        if self.exit-32 not in doors:
            raise ValueError("no door at entry point")

    def blit(self, dst, clip, n, x, y, mirror=False):
        pic, dx, dy = self.frames[clip, n]
        if mirror:
            pic = pic.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
            dx = -dx - pic.width
        dst.paste(pic, (x+dx, y+dy), pic)

    def background(self, camera, f):
        view = self.map.crop((camera, 0, camera+WIDTH, 480))
        self.blit(view, *self.flag, self.pole-camera, round(min(344, 102.4+f*220/60)))
        for n,x,y in self.platforms:
            # Snap the screen-space left edge, including negative half-pixel ties.
            pic,dx,dy = self.frames["Platform",n]
            left = x+dx-camera
            pos = math.floor(left+.5) if left>=0 else math.ceil(left-.5)
            view.paste(pic,(pos,y+dy),pic)
        return view

    def actor(self, view, hero, phase, age, x, y, mario_walk, power):
        # SWF timeline labels, including the two-part Bill and Mega Man child clips.
        slide, hold, fall = phase == "slide", phase == "hold", phase == "fall"
        slow, very_slow = age//6, age*10//69
        if hero == "Mario":
            n = (28,58,95)[power] + (age//3%2 if slide else 0) if slide or hold else (
                (6,37,74)[power] if fall else (2,33,64)[power]+mario_walk)
            self.blit(view,hero,n,x,y,hold)
        elif hero == "Link":
            base = (0,34,60)[power]
            n = (22,57,83)[power]+slow%2 if slide else base+(1 if hold else
                    (17 if power else 16) if fall else 2+slow%2)
            self.blit(view,hero,n,x,y)
        elif hero == "Bill" and phase not in ("slide","flip"):
            legs = 0 if hold else 1 if fall else 2+very_slow%3
            torso = 0 if hold else 4 if fall else 5+very_slow%6
            self.blit(view,"BillLegs",power*6+legs,x,y-38)
            self.blit(view,"BillTorso",torso,x,y-36 if legs==3 else y-38)
            return f"legs{power*6+legs}+torso{torso}",2
        elif hero == "Bill":
            n = (0,15,25)[power]+(1 if slide else 4+age*2//9%4)
            self.blit(view,hero,n,x,y)
        elif hero == "Simon":
            n = (0,29,56)[power]+(25 if slide else 1 if hold or fall else 2+very_slow%4)
            self.blit(view,hero,n,x,y)
        elif hero == "MegaMan":
            pose = 16+slow%2 if slide else 3 if hold else 14 if fall else 4+slow%4
            n = pose+(23 if power==2 else 0)
            self.blit(view,hero,n,x,y)
            _, dx, dy = self.frames["MegaManAnchor",n]
            wind = 0 if slide or hold else (slow+int(fall))%2
            head = (8 if power==1 else 13)+(4 if slide else 3 if pose==6 else int(fall)) if power else (
                7 if slide else (5 if pose==6 else 2 if fall else 0)+wind)
            self.blit(view,"MegaManHead",head,x+dx,y+dy)
            if power or not self.black:
                return f"body{n}+head{head}",2
            self.blit(view,"MegaManHairOutline",wind,x+dx+1,y+dy-4)
            return f"body{n}+head{head}+hair{wind}",3
        else:
            n = power*35+(27 if slide else 1 if hold else 19 if fall else
                          23+age//2%4 if phase=="flip" else 3+age//3%3)
            self.blit(view,hero,n,x,y)
        return str(n),1


def pixels(a, b):
    diff = ImageChops.difference(a, b)
    if not diff.getbbox():
        return 0
    r, g, b = diff.split()
    return diff.width*diff.height - ImageChops.lighter(r, ImageChops.lighter(g, b)).histogram()[0]


def parse(line):
    return {k: float(v) for k, v in (item.split("=") for item in line.split())}


def audit(ref, root, hero, power=0, matrix=False):
    folder = root / "flag_frames"
    header, *lines = (folder / "flag_frames.log").read_text().splitlines()
    fixture = dict(hero=HEROES.index(hero), goal=ref.pole, exit=ref.exit)
    if matrix:
        fixture.update(stage=ref.stage,power=power)
    if parse(header) != fixture:
        raise ValueError("unexpected fixture")
    rows = [parse(line) for line in lines]
    if not rows or [row["frame"] for row in rows] != list(range(len(rows))):
        raise ValueError("missing, repeated or out-of-order frames")
    if {p.name for p in folder.glob("*.png")} != {f"{hero}_{i}.png" for i in range(len(rows))}:
        raise ValueError("PNG sequence differs from log")
    if matrix and rows[0]["y"]!=(300,90,384)[power]:
        raise ValueError("wrong grab height")
    phases = {}
    failures = []
    total = residual = hidden_sprites = 0
    prev = None
    # LevelExit symbol 1616 has HRect [-16,-32,16,0]. HitTester uses inclusive edges.
    edge = ref.exit-16-{"Mario":13.5 if power else 13, "Bill":13.504, "Samus":13.504, "Simon":13.501}.get(hero, 13.5)
    # Predict arrival independently of the captured positions and visibility bits.
    pole_x = ref.pole-{"Simon":20,"Samus":15}.get(hero,0)
    target_x, speed = pole_x, 0
    with (root / "pixel_check.csv").open("w", encoding="utf-8") as trace:
        print("frame,phase,expectedPose,heroSprites,actualForegroundPixels,mismatchedPixels,errors", file=trace)
        for f, row in enumerate(rows):
            x, y = row["x"], row["y"]
            if f>=WALK and target_x<edge:
                if hero=="Mario":
                    if f==WALK:
                        target_x += 6
                    speed += 400/3600
                    if speed>150/60:
                        speed *= .02**(1/60)
                elif hero in ("Link","MegaMan"):
                    speed = min((175 if hero=="Link" else 150)/60,speed+600/3600)
                else:
                    speed = 150/60
                target_x += speed
            # Level.scrollScreen keeps the pole centred, with Mario's 6px release offset.
            camera = math.floor(x + .5) - WIDTH//2 - (6 if hero=="Mario" and f>=WALK else 0)
            camera = min(camera,ref.map.width-WIDTH)
            if f<DROP:
                phase = "slide"
            elif target_x>=edge:
                phase = "hidden"
            elif y<384 and not (hero=="Mario" and f<WALK):
                phase = "flip" if hero in ("Bill","Samus") else "fall"
            elif f<WALK:
                phase = "hold"
            else:
                phase = "fall" if 384<y<416 else "walk"
            phases.setdefault(phase, f)
            if phase != prev:
                age = mario_walk = 0
            else:
                age += 1
                if hero == "Mario" and phase == "walk":
                    # 400 px/s^2 acceleration from rest, then the 75 ms walk timer.
                    period = 345 if f-WALK<7 else 300 if f-WALK<15 else 225
                    if age*50//period != (age-1)*50//period:
                        mario_walk = (mario_walk+1)%3
            prev = phase
            errors = []
            if row["camera"] != camera or abs(row["flagY"]-min(344,102.4+f*220/60)) > .01:
                errors.append("camera or flag position")
            if f<WALK:
                target = rows[0]["y"]+min(f,DROP)*220/60
                if f>DROP and hero!="Mario":
                    gravity = {"MegaMan":1100,"Simon":1500,"Samus":700}.get(hero,1000)
                    target += (f-DROP)*(f-DROP+1)*gravity/7200
                if x != pole_x or abs(y-min(384,target)) > .01:
                    errors.append("pole position")
            # C++ accumulates positions in float32 at world coordinates up to 12,000.
            elif abs(x-target_x)>.05 or (x>=edge)!=(target_x>=edge):
                errors.append("walk displacement")
            if "hidden" in phases and (x != rows[phases["hidden"]]["x"] or y!=416 or x>=ref.exit):
                errors.append("exit position")
            bg = ref.background(camera, f)
            # FlagPole score uses the grab midpoint and the embedded ScoreFont.
            # Matrix cases use player={} (h=30). The approach uses the air HRect.
            half_height = 15 if matrix else (31.5,30,63,60,48,62)[HEROES.index(hero)]/2
            fraction = (384-rows[0]["y"]+half_height)/(9.3*32)
            score = 5000 if fraction>=.9 else 2000 if fraction>=.65 else 800 if fraction>=.4 else 400 if fraction>=.2 else 100
            if phase=="hidden" and f>=phases["hidden"]+240 and ref.stage%4!=2:
                rise = min(25.6,(f-phases["hidden"]-239)*1.5)
                # Castle flag is behind the battlements.
                origin = ref.exit-48-camera
                ref.blit(bg,"CastleFlag",0,origin,math.floor(256-rise+.5))
                for label, pos in ref.battlements:
                    ref.blit(bg,*ref.tiles[label],pos-camera,256)
            expected = bg.copy()
            pose, count = "-", 0
            if phase != "hidden":
                pose_age = min(age, max(0,math.ceil((384-rows[0]["y"])*60/220)-1)) if hero=="Mario" and phase=="slide" else age
                pose, count = ref.actor(expected, hero, phase, pose_age, math.floor(x+.5)-camera,
                                        math.floor(y+.5), mario_walk, power)
            # scoreTxtCont is a LevObj in front of the actor. White digits
            # overlap the raised arm on the way up.
            left = ref.pole-camera+8
            for ch in str(score):
                for image in (bg,expected):
                    ref.blit(image,"ScoreFont",int(ch),left,round(max(102.4,344-f*220/60)+5))
                left += ref.frames["ScoreFont",int(ch)][0].width
            with Image.open(folder / f"{hero}_{f}.png") as shot:
                if shot.size != (WIDTH,480):
                    raise ValueError(f"frame {f} unexpected capture size {shot.size}")
                rgb = shot.convert("RGB")
                actual = rgb.crop(FIELD)
            changed = pixels(actual, bg.crop(FIELD))
            mismatch = pixels(actual, expected.crop(FIELD))
            if y<145:
                changed += pixels(rgb.crop(HIGH),bg.crop(HIGH))
                mismatch += pixels(rgb.crop(HIGH),expected.crop(HIGH))
            sprites = int(row["heroSprites"])
            if phase=="hidden":
                residual += changed
                hidden_sprites += sprites
            elif not changed:
                errors.append("missing actor")
            if mismatch:
                errors.append("image mismatch")
                if not total:
                    expected.save(root / f"expected_{f}.png")
                    diff = Image.new("RGB",rgb.size)
                    diff.paste(ImageChops.difference(actual,expected.crop(FIELD)),FIELD)
                    if y<145:
                        diff.paste(ImageChops.difference(rgb.crop(HIGH),expected.crop(HIGH)),HIGH)
                    diff.save(root / f"diff_{f}.png")
                total += mismatch
            if sprites != count or row["hidden"] != (phase=="hidden") or row["slide"] != (phase=="slide"):
                errors.append("state or draw count")
            print(f"{f},{phase},{pose},{sprites},{changed},{mismatch},{'|'.join(errors)}", file=trace)
            if errors:
                failures.append(f)
    if not {"slide","walk","fall","hidden"} <= phases.keys() or phases["hidden"] >= len(rows)-1:
        raise ValueError(f"incomplete set of phases {phases}")
    song = (5400,7390,3730,4080,5480,4250)[HEROES.index(hero)]
    expected_end = max(WALK+15+math.ceil((song+1000)*.06),phases["hidden"]+359)
    if len(rows)!=expected_end:
        raise ValueError(f"capture ended at {len(rows)} instead of {expected_end}")
    return dict(frames=len(rows), screenshots=len(rows), phaseStarts=phases,
                hiddenFrames=len(rows)-phases["hidden"], hiddenSprites=hidden_sprites,
                residualPixels=residual, mismatchedPixels=total, failedFrames=failures,
                passed=not failures)


def contact(out, results):
    sheet = Image.new("RGB", (6*166, len(HEROES)*160), "#17202a")
    draw = ImageDraw.Draw(sheet)
    for i, hero in enumerate(HEROES):
        phases = results[hero]["phaseStarts"]
        enter = phases["hidden"]
        root = out / hero / "flag_frames"
        rows = (root / "flag_frames.log").read_text().splitlines()[1:]
        for j, (label, f) in enumerate(zip(("slide","hold","walk","last visible","entry","end"),
                                         (9, DROP+2, enter-20, enter-1, enter, len(rows)-1))):
            row = parse(rows[f])
            cx = round(row["x"]-row["camera"]) if j<3 else 6512-int(row["camera"])
            with Image.open(root / f"{hero}_{f}.png") as shot:
                crop = shot.crop((cx-80, 250 if j==0 else 304, cx+80, 374 if j==0 else 428))
            x, y = j*166+3, i*160+2
            draw.text((x, y), f"{hero}   {label}   {f}", fill="white")
            sheet.paste(crop, (x, y+20))
    sheet.save(out / "flag_contact.png")


def verify(out, results):
    ref = Reference()
    for hero in HEROES:
        result = results[hero]
        try:
            # The smaller Mario collision box needs one more tick from goal-24.
            ref.load(next(rooms()),2 if hero=="Mario" else 1)
            result.update(audit(ref, out / hero, hero))
            if (out / hero / "progress.txt").read_text().strip() != "1":
                result.update(passed=False, error="stage 1-2 not unlocked")
            if result["exitCode"]:
                result["passed"] = False
        except (OSError, ValueError, KeyError) as error:
            result.update(passed=False, error=str(error))
        print(hero, str(result)[:360])
    (out / "summary.json").write_text(json.dumps(results, indent=2), encoding="utf-8")
    if all("phaseStarts" in r for r in results.values()):
        contact(out, results)
    return all(r["passed"] for r in results.values())


def check_stage(args):
    out, stage = args
    ref = Reference()
    ref.load(next(a for a in rooms() if a[0]==stage))
    results = {}
    for name, index, _ in matrix_jobs():
        root = out / name / str(stage)
        try:
            result = audit(ref,root,HEROES[index],int(name[-1]),True)
        except (ValueError,KeyError,OSError) as error:
            result = dict(passed=False,error=str(error))
        results[f"{name}/{stage}"] = result
    return results


def verify_matrix(out):
    from concurrent.futures import ProcessPoolExecutor
    processes = json.loads((out/"processes.json").read_text())
    results = {}
    with ProcessPoolExecutor(max_workers=min(12,os.cpu_count() or 1)) as pool:
        for group in pool.map(check_stage,[(out,a[0]) for a in rooms()]):
            results.update(group)
            print(len(results), "cases checked", flush=True)
    failed = [name for name,r in results.items() if not r["passed"]]
    bad = [name for name,_,_ in matrix_jobs() if processes[name]["exitCode"] or
           (out/name/"progress.txt").read_text().strip()!="31"]
    stats = {k:sum(r.get(k,0) for r in results.values()) for k in
             ("frames","hiddenFrames","hiddenSprites","mismatchedPixels","residualPixels")}
    stats.update(cases=len(results),failedCases=failed,failedProcesses=bad)
    print(stats)
    (out/"summary.json").write_text(json.dumps(dict(stats=stats,results=results),indent=2))
    return len(results)==432 and not failed and not bad


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser()
    parser.add_argument("exe",type=Path,nargs="?",default=BUILD/"examples"/HERE.name/(HERE.name+".exe"))
    parser.add_argument("out",type=Path,nargs="?",default=BUILD/"smc_flag_audit"/str(time.time_ns()))
    parser.add_argument("--matrix",action="store_true")
    parser.add_argument("--recheck",type=Path,help="audit a captured matrix without starting games")
    args = parser.parse_args()
    if args.recheck:
        raise SystemExit(0 if verify_matrix(args.recheck.resolve()) else 1)
    out = args.out.resolve()
    out.mkdir(parents=True,exist_ok=False)
    print(out,flush=True)
    results = run(args.exe.resolve(),out,matrix_jobs() if args.matrix else None)
    passed = verify_matrix(out) if args.matrix else verify(out,results)
    raise SystemExit(0 if passed else 1)
