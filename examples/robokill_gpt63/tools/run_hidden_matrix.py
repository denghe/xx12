#!/usr/bin/env python3
"""Run configurable Robokill autoplay cases on independent hidden desktops."""
from concurrent.futures import ProcessPoolExecutor, as_completed
from pathlib import Path
from collections import Counter
import argparse
import json
import os
import re
import shutil
import tempfile
import time

from run_hidden_autoplay import audit_visual_trace, run_sweep, seed_profile
from run_hidden_interaction import launch, monitor_messages, require


DEFAULT_MATRIX = [
    {"name": "slow-pulse", "speed": 1, "density": .75, "loadout": "1,4,7,10"},
    {"name": "normal-mixed", "speed": 1, "density": 1, "loadout": "3,6,9,12"},
    {"name": "fast-heavy", "speed": 4, "density": 1.75, "loadout": "2,5,8,11"},
    {"name": "burst-max", "speed": 10, "density": 2.5, "loadout": "4,7,10,13"},
]


def read_crash(path):
    if not path.exists():
        return {"present": False, "tails": 0, "bytes": 0, "last": ""}
    text = path.read_text(errors="replace")
    tails = [line for line in text.splitlines() if line.startswith("tail[")]
    return {"present": True, "tails": len(tails), "bytes": path.stat().st_size,
            "exceptions": re.findall(r"^exception=(\S+)", text, re.M),
            "last": tails[-1] if tails else ""}


def audit_device_exit(root, result, loss_tick):
    text = (root / "robokill-crash.log").read_text(errors="replace")
    report = f"DX12 device reason=0x887A0005 pid={result['pid']}"
    require(result.get("exitCode") == "0x887A0005" and not result.get("terminatedByHarness"),
            "expected DXGI_ERROR_DEVICE_REMOVED from the game")
    require(text.count(report) == 1 and not result["crash"]["exceptions"], "invalid device crash report")
    engine = (root / "engine.log").read_text(errors="replace")
    require(engine.count(report) == 1, "missing or duplicate device report in engine log")
    require(sum(a["selected"] == "1" for a in result["deviceAttempts"]) == 1, "unexpected device recreation")
    tails = re.findall(r"^tail\[(\d+)\]=(.*)$", text, re.M)
    require(0 < len(tails) <= 64 and all(int(n) == i for i, (n, _) in enumerate(tails)), "invalid crash ring")
    last = re.match(r"device lost tick=(\d+) ", tails[-1][1])
    require(last and int(last[1]) >= loss_tick, "premature device loss or missing final checkpoint")
    result["deviceLossTick"] = int(last[1])
    result["dredLines"] = sum(line.startswith("DRED ") for line in text.splitlines())
    require(all(line in engine for line in text.splitlines() if line.startswith("DRED ")), "DRED log mismatch")
    result["expectedDeviceExit"] = True


def case_name(case):
    name = str(case.get("name", f"case-{case.get('speed', 1)}-{case.get('density', 1)}"))
    return "".join(c if c.isalnum() or c in "-_" else "_" for c in name)


def run_case(args):
    case_exe, workdir, out_dir, case, duration, crash_after, loss_tick, desktop_name, message_timeout_ms, cache_mode, adapter_index = args
    safe = case_name(case)
    speed = float(case.get("speed", 1))
    density = float(case.get("density", 1))
    loadout = str(case.get("loadout", "1,4,7,10"))
    prefix = f"robokill-test-{safe}-"
    result = {"name": safe, "speed": speed, "density": density, "loadout": loadout}
    with tempfile.TemporaryDirectory(prefix=prefix) as tmp:
        os.environ["LOCALAPPDATA"] = tmp
        if cache_mode == "isolated":
            # Exercise the engine's isolation rather than supplying a private path here.
            os.environ.pop("AMD_SHADER_DISK_CACHE_PATH", None)
        if adapter_index is not None:
            os.environ["ROBOKILL_ADAPTER_INDEX"] = str(adapter_index)
        root = Path(tmp) / "xx12" / "Robokill"
        seed_profile(root)
        result["exe"] = case_exe.name
        result["launchTime"] = time.monotonic()
        try:
            with monitor_messages(result, message_timeout_ms), launch(
                        case_exe, root, duration + 60, "--state", "game", "--slot", "1",
                        "--autoplay-cheat", "--speed", str(speed), "--enemy-density", str(density),
                        "--loadout", loadout, "--instance", safe,
                        *( ["--amd-cache", "isolated"] if cache_mode == "isolated" else [] ),
                        *( ["--adapter", "amd"] if adapter_index == 0 else [] ),
                        *(["--crash-test-after", str(crash_after)] if crash_after is not None else []),
                        *(["--device-loss-after", str(loss_tick), "--log-file", str(root / "engine.log")]
                          if loss_tick is not None else []),
                        desktop_name=desktop_name, workdir=workdir) as driver:
                driver.wait("game 1 idle")
                started = result["playStart"] = time.monotonic()
                print(f"playing {safe} pid={driver.pid} root={root}", flush=True)
                sweep = run_sweep(driver, duration)
                result["playEnd"] = time.monotonic()
                result["wallSeconds"] = round(result["playEnd"] - started, 2)
            result.update({"ok": True, "rooms": len(sweep["rooms"]),
                           "maxEnemies": sweep["max_enemies"], "maxBullets": sweep["max_bullets"],
                           "maxPickups": sweep["max_pickups"], "maxDrops": sweep["max_drops"],
                           "maxBlocks": sweep["max_blocks"]})
        except Exception as exc:
            if "playStart" in result and "playEnd" not in result:
                result["playEnd"] = time.monotonic()
                result["wallSeconds"] = round(result["playEnd"] - result["playStart"], 2)
            result["ok"] = False
            if loss_tick is None or not isinstance(exc, ProcessLookupError):
                result["error"] = repr(exc)
        trace = root / "interaction.log"
        try:
            rooms = set()
            ticks = []
            with trace.open() as stream:
                for line in stream:
                    if not line.startswith("game "):
                        continue
                    fields = line.split()
                    match = re.search(r"episode=(\d+).* tick=(\d+) instance=(\S+)", line)
                    require(match and match[3] == safe, "invalid instance telemetry")
                    rooms.add((match[1], fields[3], fields[4]))
                    ticks.append(int(match[2]))
                    for key, idx in (("maxBlocks",7),("maxEnemies",8),("maxBullets",9)):
                        result[key] = max(result.get(key,0), int(fields[idx]))
            result.update(rooms=len(rooms), ticks=ticks[-1], samples=len(ticks))
            if loss_tick is None:
                require(ticks[-1] > ticks[0], "simulation did not advance")
            mounts, enemies, mount_error, sprite_offset = audit_visual_trace(trace)
            result.update({"mountSamples": mounts, "enemySamples": enemies,
                           "maxMountError": round(mount_error, 3),
                           "maxEnemySpriteOffset": round(sprite_offset, 3)})
        except Exception as exc:
            result.update({"ok": False, "auditError": repr(exc)})
        adapter = root / "adapter.log"
        if adapter.exists():
            attempts = [dict(field.split("=", 1) for field in line.split())
                        for line in adapter.read_text().splitlines()]
            result["deviceAttempts"] = attempts
            result["initialVendor"] = next((a["vendor"] for a in attempts if a["selected"] == "1"), "none")
        crash = read_crash(root / "robokill-crash.log")
        result["crash"] = crash
        result["deviceLosses"] = int(crash["present"] and "device lost tick=" in crash["last"])
        if loss_tick is not None:
            try:
                audit_device_exit(root, result, loss_tick)
                result["ok"] = "auditError" not in result and "error" not in result
            except Exception as exc:
                result.update(ok=False, deviceExitError=repr(exc))
        elif crash_after is not None:
            result["expectedCrash"] = (crash.get("exceptions")==["0xC0000005"]
                and crash["tails"] == 64 and crash["last"].startswith(f"tail[63]=crash test requested tick={crash_after} "))
            result["ok"] = result["expectedCrash"] and "auditError" not in result
        elif crash["present"]:
            result["ok"] = False
        caches = [p.parent for p in root.parent.glob("*-amd-cache-*/xx12.lock")]
        result["amdCacheDirs"] = len(caches)
        result["amdCacheFiles"] = sum(1 for p in caches for _ in p.glob("AMD/DxcCache/*.parc"))
        if cache_mode == "isolated" and result.get("initialVendor") == "0x1002" and len(caches) != 1:
            result.update(ok=False, cacheError="expected one engine-managed AMD cache")
        out = Path(out_dir)
        out.mkdir(parents=True, exist_ok=True)
        for source, suffix in ((root / "interaction.log", ".interaction.log"),
                               (adapter, ".adapter.log"),
                               (root / "engine.log", ".engine.log"),
                               (root / "robokill-crash.log", ".crash.log")):
            if source.exists():
                shutil.copyfile(source, out / f"{safe}{suffix}")
        (out / f"{safe}.json").write_text(json.dumps(result, indent=2) + "\n")
    return result


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("executable", type=Path)
    parser.add_argument("report", type=Path)
    parser.add_argument("--matrix", type=Path, help="JSON array or object with a cases array")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    parser.add_argument("--repeat", type=int, default=1, help="copies of each case with separate instance IDs")
    parser.add_argument("--seconds", type=float, default=30)
    parser.add_argument("--stagger", type=float, help="seconds between submissions (default 0.1 above 8 jobs, 0 for instant launch)")
    images = parser.add_mutually_exclusive_group()
    images.add_argument("--same-exe", action="store_true",
                        help="run the original executable directly for all instances, without copying it")
    images.add_argument("--per-image", type=int, choices=range(1,9), default=8,
                        help="maximum cases per executable name (default 8)")
    parser.add_argument("--message-timeout-ms", type=int, default=1500,
                        help="maximum wait for one window message; waits >= 1500 ms always recorded")
    parser.add_argument("--amd-cache", choices=("default", "isolated"), default="default",
                        help="use the engine default or ignore any inherited AMD cache path to test isolation")
    parser.add_argument("--adapter-index", type=int,
                        help="force a DXGI hardware adapter index, for example 0 for the first AMD adapter")
    parser.add_argument("--shared-desktop", action="store_true", help="use one hidden desktop for this batch")
    injection = parser.add_mutually_exclusive_group()
    injection.add_argument("--device-loss-after", type=int, help="remove the device and verify the fatal exit at this tick")
    injection.add_argument("--crash-test-after", type=int, help="inject a test exception at this logic tick")
    ns = parser.parse_args()
    if ns.matrix:
        config = json.loads(ns.matrix.read_text())
        cases = config.get("cases", config) if isinstance(config, dict) else config
    else:
        cases = DEFAULT_MATRIX
    cases = list(cases)
    if not cases or ns.repeat < 1 or ns.jobs < 1 or not ns.seconds > 0:
        parser.error("expected cases and positive repeat, jobs and seconds")
    if ns.repeat > 1:
        cases = [dict(case, name=f"{case.get('name', idx)}-{copy:03d}")
                 for copy in range(1, ns.repeat+1) for idx, case in enumerate(cases)]
    jobs = max(1, min(ns.jobs, len(cases)))
    if ns.stagger is None:
        ns.stagger = .1 if jobs > 8 else 0
    if not 1 <= ns.message_timeout_ms <= 60000:
        parser.error("message timeout must be in 1..60000 ms")
    if ns.adapter_index is not None and ns.adapter_index < 0:
        parser.error("adapter index must be nonnegative")
    if ns.stagger < 0 or (ns.device_loss_after is not None and ns.device_loss_after < 0):
        parser.error("stagger and loss tick must be nonnegative")
    out_dir = ns.report.parent / (ns.report.stem + "-artifacts")
    out_dir.mkdir(parents=True, exist_ok=True)
    desktop_name = f"robokill_batch_{os.getpid()}_{time.monotonic_ns()}" if ns.shared_desktop else None
    results = []
    source = ns.executable.resolve(strict=True)
    names = [case_name(case) for case in cases]
    if len(set(n.casefold() for n in names)) != len(names) or not all(names):
        parser.error("case names must be nonempty and unique after sanitization")
    # Only the parent owns the copies. A worker finishing early must never
    # remove or overwrite a sibling's running image.
    with tempfile.TemporaryDirectory(prefix="robokill-images-") as tmp, ProcessPoolExecutor(max_workers=jobs) as pool:
        engine_log = (source.parent if ns.same_exe else Path(tmp)) / "xx_error.log"
        log_start = engine_log.stat().st_size if engine_log.exists() else 0
        tasks = []
        for index, case in enumerate(cases):
            image = source
            if not ns.same_exe:
                group = index // ns.per_image
                image = Path(tmp) / f"{source.stem}_{Path(tmp).name[-8:]}_{group:03}.exe"
                if index % ns.per_image == 0:
                    shutil.copyfile(source, image)
            tasks.append((image, source.parent, out_dir.resolve(), case, ns.seconds,
                          ns.crash_test_after, ns.device_loss_after, desktop_name, ns.message_timeout_ms,
                          ns.amd_cache, ns.adapter_index))
        futures = []
        for task in tasks:
            if futures and ns.stagger:
                time.sleep(ns.stagger)
            futures.append(pool.submit(run_case, task))
        for future in as_completed(futures):
            results.append(future.result())
            print(results[-1]["name"], results[-1]["ok"], flush=True)
        # Keep only errors appended during this batch, without truncating a user's log.
        if engine_log.exists() and engine_log.stat().st_size > log_start:
            with engine_log.open("rb") as stream, (out_dir / "xx_error.log").open("wb") as dest:
                stream.seek(log_start)
                shutil.copyfileobj(stream, dest)
    results.sort(key=lambda row: row["name"])
    summary = {"executable": str(source), "sameExe": ns.same_exe, "amdCache": ns.amd_cache,
               "adapterIndex": ns.adapter_index, "jobs": jobs, "sharedDesktop": ns.shared_desktop, "stagger": ns.stagger, "cases": results,
               "crashes": sum(int(row.get("crash", {}).get("present", False)) for row in results),
               "failed": sum(not row.get("ok", False) for row in results)}
    events = sorted((row[key], change) for row in results if "playEnd" in row
                    for key, change in (("playStart", 1), ("playEnd", -1)))
    peak = active = 0
    for _, change in events:
        active += change
        peak = max(peak, active)
    overlap = 0
    if len(events) == 2 * len(results):
        overlap = max(0, min(row["playEnd"] for row in results) - max(row["playStart"] for row in results))
    summary.update(images=dict(Counter(row["exe"] for row in results)), peakPlaying=peak,
                   allPlayingSeconds=round(overlap, 3),
                   launchSpanSeconds=round(max(r["launchTime"] for r in results) - min(r["launchTime"] for r in results),3))
    for key in ("deviceLosses", "expectedDeviceExit", "amdCacheDirs", "amdCacheFiles", "mountSamples", "enemySamples"):
        summary[key] = sum(row.get(key, 0) for row in results)
    for key in ("maxMountError", "maxEnemySpriteOffset"):
        summary[key] = max(row.get(key, 0) for row in results)
    summary["initialVendors"] = dict(Counter(row.get("initialVendor", "unknown") for row in results))
    summary.update(messageTimeoutMs=ns.message_timeout_ms,
                   maxMessageMs=max(row.get("maxMessageMs", 0) for row in results),
                   slowMessages=sum(len(row.get("slowMessages", [])) for row in results),
                   sendFailures=sum(len(row.get("sendFailures", [])) for row in results),
                   terminatedByHarness=sum(bool(row.get("terminatedByHarness")) for row in results))
    ns.report.write_text(json.dumps(summary, indent=2) + "\n")
    print(json.dumps({k:v for k,v in summary.items() if k != "cases"}))
    require(summary["failed"] == 0, "one or more autoplay matrix cases failed")


if __name__ == "__main__":
    main()
