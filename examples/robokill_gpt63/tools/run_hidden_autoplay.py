#!/usr/bin/env python3
"""Long hidden-desktop Robokill stress driver.

The driver uses only window messages and an isolated LOCALAPPDATA profile. It
walks a deterministic room sweep while firing in the current movement direction,
occasionally aims at the nearest enemy reported by trace-input, and audits the
serialized weapon mounts and enemy animation telemetry. The optional crash pass
uses the test-only crash trigger to verify the SEH checkpoint ring.
"""
from contextlib import suppress
from pathlib import Path
import math
import os
import re
import sys
import tempfile
import time

from run_hidden_interaction import (
    Driver, launch, require, send, WM_KEYDOWN, WM_KEYUP, WM_MOUSEMOVE,
    WM_LBUTTONDOWN, WM_LBUTTONUP,
)


def seed_profile(root):
    root.mkdir(parents=True, exist_ok=True)
    # Test-only high-level loadout. It still uses the ordinary save parser and
    # ordinary pickup, collision, firing, and room-transition code.
    (root / "profile0.sav").write_text(
        "version=3\nname=AUTOPLAY\nepisode=0\nroomX=3\nroomY=-2\nlevel=250\n"
        "experience=0\ncredits=999999\nscore=0\nkeys=99\nshield=1\ncompleted=0\n"
        "item=0 3 0 0 0 0\nitem=1 6 0 0 0 0\nitem=2 9 0 0 0 0\nitem=3 12 0 0 0 0\n"
        "item=4 16 0 0 0 0\nitem=5 17 0 0 0 0\nitem=6 18 0 0 0 0\nitem=7 19 0 0 0 0\n"
    )


def key_down(hwnd, vk):
    scan = __import__("ctypes").windll.user32.MapVirtualKeyW(vk, 0)
    flags = 1 | (scan << 16)
    send(hwnd, WM_KEYDOWN, vk, flags)
    return flags


def key_up(hwnd, vk, flags):
    send(hwnd, WM_KEYUP, vk, flags | 0xC0000000)


def latest_state(path):
    # Avoid re-reading megabytes per poll in each parallel worker.
    with path.open("rb") as stream:
        size = stream.seek(0, 2)
        stream.seek(max(0, size - 32768))
        lines = stream.read().split(b"\n")
        return lines[-2].decode().strip() if len(lines) >= 2 else ""


def update_aim(driver, x, y):
    send(driver.hwnd, WM_MOUSEMOVE, 1, driver.point(x, y))


def run_sweep(driver, seconds):
    directions = [("W", 400, 18), ("D", 782, 300), ("S", 400, 582), ("A", 18, 300)]
    vk = {c: ord(c) for c, _, _ in directions}
    end = min(driver.deadline, time.monotonic() + seconds)
    rooms = set()
    max_enemies = max_blocks = max_bullets = max_pickups = max_drops = 0
    direction_index = 0
    fire_lp = driver.point(400, 18)
    send(driver.hwnd, WM_MOUSEMOVE, 0, fire_lp)
    send(driver.hwnd, WM_LBUTTONDOWN, 1, fire_lp)
    try:
        while time.monotonic() < end:
            line = latest_state(driver.trace)
            if not line.startswith("game "):
                send(driver.hwnd, WM_LBUTTONUP, 0, fire_lp)
                driver.key(0x1B if line.startswith(("inventory ", "shop ", "map ")) else 0x0D)
                send(driver.hwnd, WM_LBUTTONDOWN, 1, fire_lp)
                continue
            fields = line.split()
            try:
                room = (int(fields[3]), int(fields[4]))
                rooms.add(room)
                blocks, enemies, bullets = map(int, fields[7:10])
                max_blocks = max(max_blocks, blocks)
                max_enemies = max(max_enemies, enemies)
                max_bullets = max(max_bullets, bullets)
                pickup = re.search(r"pickups=(\d+)", line)
                drop = re.search(r"drops=(\d+)", line)
                if pickup:
                    max_pickups = max(max_pickups, int(pickup.group(1)))
                if drop:
                    max_drops = max(max_drops, int(drop.group(1)))
            except (ValueError, IndexError):
                pass

            c, aim_x, aim_y = directions[direction_index % len(directions)]
            flags = key_down(driver.hwnd, vk[c])
            # Traverse to the door so the ordinary room transition path is
            # exercised. The segment is long enough to cross a 300 px room.
            segment_end = min(end, time.monotonic() + 5.0)
            try:
                while time.monotonic() < segment_end:
                    # Alternate between the sweep ray, the nearest traced target,
                    # and the opposite ray so destructible props are hit as well.
                    now = time.monotonic()
                    if int(now * 10) % 3 == 1 and "target=" in line:
                        try:
                            target = line.split("target=", 1)[1].split()[0]
                            tx, ty = map(float, target.split(","))
                            update_aim(driver, tx, ty)
                        except (ValueError, IndexError):
                            update_aim(driver, aim_x, aim_y)
                    elif int(now * 10) % 3 == 2:
                        update_aim(driver, 800 - aim_x, 600 - aim_y)
                    else:
                        update_aim(driver, aim_x, aim_y)
                    line = latest_state(driver.trace) or line
                    if not line.startswith("game "):
                        break
                    time.sleep(.025)
            finally:
                key_up(driver.hwnd, vk[c], flags)
            direction_index += 1
    finally:
        send(driver.hwnd, WM_LBUTTONUP, 0, fire_lp)
        send(driver.hwnd, WM_MOUSEMOVE, 0, driver.point(400, 300))
    return {"rooms": rooms, "max_blocks": max_blocks, "max_enemies": max_enemies,
            "max_bullets": max_bullets, "max_pickups": max_pickups, "max_drops": max_drops,
            "last": latest_state(driver.trace)}


def audit_visual_trace(trace):
    with Path(trace).open() as stream:
        return audit_visual_lines(stream)


def audit_visual_lines(lines):
    finite = True
    mount_samples = enemy_samples = 0
    max_mount_error = max_sprite_offset = 0.0
    mount_offsets = ((6, 14), (-6, 14), (16, 16), (-16, 16))
    for line in lines:
        if not line.startswith("game "):
            continue
        mount = re.search(r"mounts=([^ ]+)", line)
        if mount:
            player = re.search(r"game \d+ idle [-\d]+ [-\d]+ ([\d.-]+) ([\d.-]+)", line)
            body = re.search(r"body=([\d.-]+)", line)
            if not player or not body:
                finite = False
                continue
            px, py, rotation = float(player.group(1)), float(player.group(2)), float(body.group(1))
            c, s = math.cos(rotation), math.sin(rotation)
            for pair in mount.group(1).split("|"):
                x, y = map(float, pair.split(","))
                finite = finite and math.isfinite(x) and math.isfinite(y)
                mount_samples += 1
                index = (mount_samples - 1) % 4
                side, back = mount_offsets[index]
                ex = px + c * side - s * back
                ey = py + s * side + c * back
                max_mount_error = max(max_mount_error, math.hypot(x - ex, y - ey))
        enemies = re.search(r"enemyAudit=([^ ]*)", line)
        if enemies:
            for item in enemies.group(1).split(";"):
                if not item:
                    continue
                parts = item.split(":")
                if len(parts) != 2:
                    finite = False
                    continue
                values = [float(v) for v in parts[1].split(",")]
                finite = finite and len(values) == 7 and all(math.isfinite(v) for v in values)
                enemy_samples += 1
                if len(values) == 7:
                    max_sprite_offset = max(max_sprite_offset,
                                            math.hypot(values[5] - values[3], values[6] - values[4]))
    require(finite, "non-finite weapon mount or enemy animation telemetry")
    require(mount_samples >= 4, "weapon mount telemetry missing")
    require(enemy_samples > 0, "enemy animation telemetry missing")
    require(max_mount_error <= 12.0, f"weapon mount visual offset too large {max_mount_error:.2f}")
    require(max_sprite_offset <= 40.0, f"enemy sprite visual offset too large {max_sprite_offset:.2f}")
    return mount_samples, enemy_samples, max_mount_error, max_sprite_offset


def crash_ring_pass(exe, report, speed):
    with tempfile.TemporaryDirectory(prefix="robokill-test-") as tmp:
        os.environ["LOCALAPPDATA"] = tmp
        root = Path(tmp) / "xx12" / "Robokill"
        seed_profile(root)
        crashed = False
        try:
            with launch(exe, root, 30, "--state", "game", "--slot", "1",
                        "--autoplay-cheat", "--speed", str(speed), "--crash-test-after", "600") as driver:
                driver.wait("game 1 idle")
                run_sweep(driver, 10)
        except RuntimeError as exc:
            crashed = True
            report.write(f"controlled crash observed: {exc}\n")
        crash = root / "robokill-crash.log"
        if crash.exists():
            crashed = True
        require(crashed and crash.exists(), "controlled crash did not produce crash log")
        text = crash.read_text(errors="replace")
        tails = [line for line in text.splitlines() if line.startswith("tail[")]
        report.write("crash-log-preview:\n" + text[-4000:] + "\n")
        require(1 <= len(tails) <= 64, f"invalid crash ring size {len(tails)}")
        require("crash test requested" in text, "crash checkpoint missing")
        require("combat " in text or "state game" in text, "last gameplay checkpoints missing")
        report.write(f"crash log tails={len(tails)} bytes={len(text.encode())}\n")


def main(exe, output, speed=1):
    exe = Path(exe).resolve()
    report = Path(output).open("w", encoding="utf-8")
    with report:
        crash_ring_pass(exe, report, speed)
        with tempfile.TemporaryDirectory(prefix="robokill-test-") as tmp:
            os.environ["LOCALAPPDATA"] = tmp
            root = Path(tmp) / "xx12" / "Robokill"
            seed_profile(root)
            with launch(exe, root, 150, "--state", "game", "--slot", "1", "--autoplay-cheat",
                        "--speed", str(speed)) as driver:
                driver.wait("game 1 idle")
                result = run_sweep(driver, 130)
            mounts, enemies, mount_error, sprite_offset = audit_visual_trace(root / "interaction.log")
            require(len(result["rooms"]) >= 3, f"autoplay explored too few rooms: {result}")
            require(result["max_pickups"] > 0 and result["max_drops"] > 0,
                    f"autoplay did not expose pickups and drops: {result}")
            report.write(f"stress rooms={len(result['rooms'])} maxBlocks={result['max_blocks']} "
                         f"maxEnemies={result['max_enemies']} maxBullets={result['max_bullets']} "
                         f"maxPickups={result['max_pickups']} maxDrops={result['max_drops']} "
                         f"mountSamples={mounts} enemySamples={enemies} "
                         f"maxMountError={mount_error:.2f} maxEnemySpriteOffset={sprite_offset:.2f}\n")
            report.write(f"last={result['last']}\nPASS hidden autoplay stress\n")
    print("PASS", output)


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4):
        raise SystemExit("usage: run_hidden_autoplay.py executable report [speed]")
    main(sys.argv[1], sys.argv[2], float(sys.argv[3]) if len(sys.argv) == 4 else 1)
