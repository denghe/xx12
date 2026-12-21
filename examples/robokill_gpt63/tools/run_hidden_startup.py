"""Controlled same-image title screen test. No input or profile loading."""
from contextlib import ExitStack
from pathlib import Path
import argparse
import json
import os
import shutil
import tempfile
import time

from run_hidden_interaction import kernel32, launch


STAGES = ["font", "assets", "uploaded", "layout", "recorded", "drawn", "presented", "retired"]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("executable", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--count", type=int, default=12)
    parser.add_argument("--per-image", type=int, help="control group with renamed copies")
    parser.add_argument("--pause", nargs="*", choices=STAGES, default=["presented"])
    parser.add_argument("--variant", nargs="+", default=[], choices=["no-save", "menu-only", "clear-only", "sdr", "ascii", "no-sdf", "no-text", "no-images"])
    parser.add_argument("--hold", type=float, default=1.5)
    parser.add_argument("--observe", type=float, default=3)
    parser.add_argument("--interval", type=float, default=0)
    ns = parser.parse_args()
    if ns.count < 1 or (ns.per_image is not None and ns.per_image < 1) or min(ns.hold, ns.observe, ns.interval) < 0:
        parser.error("invalid count or duration")
    stages = [stage for stage in STAGES if stage in ns.pause]
    if ns.hold >= 20 or ns.interval * ns.count > 15:
        parser.error("pause must fit the 30 second watchdog")
    source = ns.executable.resolve(strict=True)
    out = ns.output
    out.mkdir(parents=True, exist_ok=True)
    batch = f"robokill_probe_{os.getpid()}_{time.monotonic_ns()}"
    players, snapshots, errors = [], [], []

    def snapshot(label):
        rows = []
        for name, root, driver, image in players:
            lines = (root / "startup.log").read_text().splitlines()
            rows.append(dict(name=name, exe=image.name, pid=driver.pid,
                alive=kernel32.WaitForSingleObject(driver.handle, 0) == 0x102,
                reached=any(f"reach {label} " in line for line in lines),
                timeout=any(" timeout " in line for line in lines),
                last=lines[-1] if lines else "", lost=any(" lost " in line or " removed " in line for line in lines)))
        snapshots.append(dict(stage=label, processes=rows))
        print(label, "alive", sum(row["alive"] for row in rows), "losses", sum(row["lost"] for row in rows),
              "reached", sum(row["reached"] for row in rows), flush=True)

    with ExitStack() as files:
        tmp = Path(files.enter_context(tempfile.TemporaryDirectory(prefix="robokill-probe-")))
        with ExitStack() as running:
            def close(context, name):
                try:
                    context.__exit__(None, None, None)
                except Exception as exc:
                    errors.append([name, str(exc)])

            for i in range(ns.count):
                name = f"title-{i+1:02d}"
                image = tmp / f"{source.stem}_{tmp.name[-8:]}_{i // (ns.per_image or ns.count)}.exe"
                if not image.exists():
                    shutil.copyfile(source, image)
                profile = files.enter_context(tempfile.TemporaryDirectory(prefix="robokill-test-"))
                os.environ["LOCALAPPDATA"] = profile
                root = Path(profile) / "xx12" / "Robokill"
                context = launch(image, root, 30 + ns.observe + ns.count * ns.interval + len(stages) * (ns.hold + 5), "--startup-probe", ",".join(stages + ns.variant) or "run",
                                 "--instance", name, desktop_name=batch, workdir=source.parent, ready_file="startup.log")
                driver = context.__enter__()
                running.callback(close, context, name)
                players.append((name, root, driver, image))
                if ns.interval:
                    time.sleep(ns.interval)
            for stage in stages:
                deadline = time.monotonic() + 5
                while time.monotonic() < deadline:
                    logs = [(root / "startup.log").read_text() for _, root, _, _ in players]
                    if all(f"reach {stage} " in log or " lost " in log or " removed " in log for log in logs):
                        break
                    time.sleep(.04)
                time.sleep(ns.hold)
                snapshot(stage)
                for _, root, _, _ in players:
                    (root / ("release-" + stage)).touch()
            time.sleep(ns.observe)
            snapshot("running")
        for name, root, _, _ in players:
            for path in root.glob("*.log"):
                shutil.copyfile(path, out / f"{name}.{path.name}")
        if (tmp / "xx_error.log").exists():
            shutil.copyfile(tmp / "xx_error.log", out / "xx_error.log")
        failed = [name for name, root, _, _ in players if
                  (root / "robokill-crash.log").exists() or (root / "device-recovery.log").exists()]
    ok = not errors and not failed and all(row["alive"] and row["reached"] and not row["timeout"] and not row["lost"]
                                         for stage in snapshots for row in stage["processes"])
    report = dict(ok=ok, deviceOrCrashLogs=failed, count=ns.count, variants=ns.variant, stages=stages, hold=ns.hold, observe=ns.observe,
                  interval=ns.interval, snapshots=snapshots, exitErrors=errors)
    (out / "summary.json").write_text(json.dumps(report, indent=2))
    print("exit errors", len(errors), "PASS" if ok else "FAIL")
    if not ok:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
