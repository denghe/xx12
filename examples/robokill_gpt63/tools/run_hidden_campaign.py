"""Play all missions through ordinary simulation ticks in a brand new hidden process."""
from run_hidden_interaction import launch, require, read_profile, VK_RETURN
from pathlib import Path
import os
import sys
import tempfile
import time


def campaign(exe, log):
    with tempfile.TemporaryDirectory(prefix="robokill-test-") as tmp:
        os.environ["LOCALAPPDATA"] = tmp
        root = Path(tmp)/"xx12"/"Robokill"
        root.mkdir(parents=True)
        save = root/"profile0.sav"
        trace = root/"campaign.log"
        require(not save.exists(), "expected a new profile")
        with launch(exe,root,180,"--campaign-test") as d:
            d.wait("title")
            d.key(VK_RETURN)
            d.wait("slots 1 idle")
            d.key("1")
            while time.monotonic()<d.deadline:
                if trace.exists():
                    lines=trace.read_text().splitlines()
                    if lines:
                        log.write_text("\n".join(lines)+"\n")
                        if lines[-1].startswith(("PASS ","FAIL ")):
                            break
                time.sleep(.2)
            else:
                raise TimeoutError("campaign timeout")
            print(lines[-1])
            require(lines[-1].startswith("PASS "), "campaign stopped")
            require("level=1 xp=0+0 score=0 cash=0" in lines[0] and "gear=1,1,0,0," in lines[0], "invalid starting character")
            wins=[row for row in lines if row.startswith("COMPLETE ")]
            require([int(row.split("mission=")[1].split()[0]) for row in wins]==list(range(1,11)), "mission skipped")
        data,_=read_profile(save)
        require(data["episode"]=="9" and data["completed"]=="1","final save missing")
        with launch(exe,root,20,"--state","game") as d:
            d.wait("complete 1 idle episode=9")
        print("PASS new profile through ten missions and restart")


if __name__=="__main__":
    campaign(Path(sys.argv[1]).resolve(),Path(sys.argv[2]))
