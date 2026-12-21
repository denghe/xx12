"""Compare shared and per-process AMD caches using the exact same console EXE."""
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
from pathlib import Path
import argparse
import json
import os
import subprocess
import tempfile


def close_worker(process):
    process.stdin.close()
    try:
        process.wait(timeout=5)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait()
    process.stdout.close()


def run_group(exe, count, separate):
    results = []
    live = []
    with (tempfile.TemporaryDirectory(prefix="dx12-cache-") as tmp,
          ThreadPoolExecutor(max_workers=1) as reader, ExitStack() as workers):
        def receive(p):
            line = reader.submit(p.stdout.readline).result(timeout=10)
            if not line:
                raise RuntimeError(f"probe PID {p.pid} closed its output, exit={p.poll()}")
            return line.strip()

        # Start sequentially so creation order is unambiguous. Keep every
        # successful device alive until the final process has been checked.
        for i in range(1, count + 1):
            root = Path(tmp) / (str(i) if separate else "shared")
            root.mkdir(exist_ok=True)
            p = subprocess.Popen([str(exe)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                 text=True, creationflags=subprocess.CREATE_NO_WINDOW,
                                 env=dict(os.environ, AMD_SHADER_DISK_CACHE_PATH=str(root)))
            workers.callback(close_worker, p)
            row = dict(field.split("=", 1) for field in receive(p).split())
            row.update(index=i, pid=p.pid, cacheRoot=root.name)
            results.append(row)
            if row["hr"] == "0x00000000":
                live.append((p, row))

        for p, row in live:
            p.stdin.write("\n")
            p.stdin.flush()
            row["removedReason"] = receive(p)
        if any(p.poll() is not None for p, _ in live):
            raise RuntimeError("a device holder exited before the end of the batch")
        files = sorted(str(f.relative_to(tmp)) for f in Path(tmp).glob("*/AMD/DxcCache/*.parc"))
        roots = {Path(f).parts[0] for f in files}
        return dict(processes=results, created=len(live),
                    healthy=sum(row["removedReason"] == "0x00000000" for _, row in live),
                    cacheRoots=len(roots), files=files)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("executable", type=Path)
    parser.add_argument("report", type=Path)
    parser.add_argument("--count", type=int, default=12)
    args = parser.parse_args()
    if args.count < 1:
        parser.error("--count must be positive")
    exe = args.executable.resolve(strict=True)
    report = dict(executable=str(exe), count=args.count)
    for mode in ("shared", "isolated"):
        group = report[mode] = run_group(exe, args.count, mode == "isolated")
        print(mode, "healthy", group["healthy"], "of", args.count,
              "cache roots", group["cacheRoots"], "files", len(group["files"]), flush=True)
    report["passed"] = (report["isolated"]["healthy"] == args.count
                        and report["isolated"]["cacheRoots"] == args.count)
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(report, indent=2) + "\n")
    if not report["passed"]:
        raise SystemExit("isolated devices or AMD cache files missing")


if __name__ == "__main__":
    main()
