"""Replay Adobe projector inputs on six isolated Win32 desktops per action."""
import argparse
import json
from pathlib import Path
from flag_hidden_test import HEROES, BUILD, HERE, run

MODES = ("move", "shoot", "brick", "up", "flag", "pipe")


def trace(root):
    rows = [line.split() for line in (root/"frames.log").read_text().splitlines()
            if not line.startswith("-1 ")]
    expected = int((root/"run.log").read_text().split("done b'")[-1].split("'")[0])
    if [int(r[0]) for r in rows] != list(range(expected)):
        raise ValueError(f"Incomplete Flash trace {root}")
    return rows


def inputs(rows, mode):
    # Probe.inputs dispatches on the first ENTER_FRAME at or after each deadline.
    def edge(ms):
        return next((int(r[1])*60+999)//1000 for r in rows if int(r[1])>=ms)
    end = edge(int(rows[-1][1]))
    keys = []
    for f in range(end+1):
        right = mode=="flag" or (mode=="move" and edge(100)<=f<edge(600))
        jump = (mode=="move" and edge(1100)<=f<edge(1550)) or (mode=="brick" and edge(150)<=f<edge(600))
        attack = mode=="shoot" and edge(150)<=f<edge(300)
        pickup = 0
        if mode=="pipe":
            right = edge(2600)<=f<edge(3200)
            jump = edge(150)<=f<edge(400)  # down in the pipe replay
            pickup = int(f==edge(2600))
        if mode=="up":
            pickup = int(f==edge(150))+2*int(f==edge(1450))
        keys.append(f"{int(right)} {int(jump)} {int(attack)} {pickup}")
    return rows[0][12]+"\n"+"\n".join(keys)+"\n"


def capture(exe, flash, out, modes=MODES[:-1]):
    out.mkdir(parents=True)
    results = {}
    for mode in modes:
        folder = out/mode
        folder.mkdir()
        jobs = [(h,i,inputs(trace(flash/f"{h}_{mode}"),mode)) for i,h in enumerate(HEROES)]
        codes = run(exe,folder,jobs,True,{"SMC_ACTION_MODE":mode})
        for h,_,keys in jobs:
            base = folder/h
            name = f"{h}_{mode}"
            results[name] = codes[h]
            if codes[h]["exitCode"] or f"mode={mode} " not in (base/"action_init.log").read_text():
                raise RuntimeError(name)
            frames = base/"flag_frames"
            count = len(keys.splitlines())-1
            if len(list(frames.glob("*.png"))) != count*2:
                raise ValueError(f"Missing frame in {name}")
            results[name]["ticks"] = count
        print(mode,"complete",flush=True)
    (out/"processes.json").write_text(json.dumps(results,indent=2))


if __name__=="__main__":
    p = argparse.ArgumentParser()
    p.add_argument("--exe",type=Path,default=BUILD/"examples"/HERE.name/(HERE.name+".exe"))
    p.add_argument("--flash",type=Path,required=True)
    p.add_argument("--out",type=Path,required=True)
    p.add_argument("--modes",nargs="+",choices=MODES,default=MODES[:-1])
    a = p.parse_args()
    capture(a.exe.resolve(),a.flash.resolve(),a.out.resolve(),a.modes)
