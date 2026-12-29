#!/usr/bin/env python3
"""Run Robokill on an isolated hidden desktop and post keyboard/mouse messages."""
import ctypes
import ctypes.wintypes as wt
import os
import subprocess
import sys
import time

user32 = ctypes.WinDLL("user32", use_last_error=True)
kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
from pathlib import Path
import tempfile
from contextlib import contextmanager
from contextvars import ContextVar

user32.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
user32.CreateDesktopW.restype = wt.HANDLE
user32.CloseDesktop.argtypes = [wt.HANDLE]
user32.SendMessageTimeoutW.argtypes = [wt.HWND, wt.UINT, wt.WPARAM, wt.LPARAM, wt.UINT, wt.UINT, ctypes.c_void_p]
kernel32.WaitForSingleObject.argtypes = [wt.HANDLE, wt.DWORD]
kernel32.CloseHandle.argtypes = [wt.HANDLE]
kernel32.TerminateProcess.argtypes = [wt.HANDLE, wt.UINT]

WM_KEYDOWN, WM_KEYUP = 0x0100, 0x0101
WM_MOUSEMOVE, WM_LBUTTONDOWN, WM_LBUTTONUP = 0x0200, 0x0201, 0x0202
VK_RETURN, VK_ESCAPE, VK_DELETE, VK_F2 = 0x0D, 0x1B, 0x2E, 0x71
VK_BACK, VK_UP, VK_DOWN, VK_Y, VK_N, VK_P, VK_M, VK_I = 0x08, 0x26, 0x28, 0x59, 0x4E, 0x50, 0x4D, 0x49

DESKTOP_ALL = 0x01FF

class STARTUPINFOW(ctypes.Structure):
    _fields_ = [("cb", wt.DWORD), ("lpReserved", wt.LPWSTR), ("lpDesktop", wt.LPWSTR), ("lpTitle", wt.LPWSTR),
                ("dwX", wt.DWORD), ("dwY", wt.DWORD), ("dwXSize", wt.DWORD), ("dwYSize", wt.DWORD),
                ("dwXCountChars", wt.DWORD), ("dwYCountChars", wt.DWORD), ("dwFillAttribute", wt.DWORD),
                ("dwFlags", wt.DWORD), ("wShowWindow", wt.WORD), ("cbReserved2", wt.WORD),
                ("lpReserved2", ctypes.c_void_p), ("hStdInput", wt.HANDLE), ("hStdOutput", wt.HANDLE), ("hStdError", wt.HANDLE)]

class PROCESS_INFORMATION(ctypes.Structure):
    _fields_ = [("hProcess", wt.HANDLE), ("hThread", wt.HANDLE), ("dwProcessId", wt.DWORD), ("dwThreadId", wt.DWORD)]


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def window(desktop, pid):
    results = []
    callback = ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)

    @callback
    def visit(hwnd, _):
        owner = wt.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        title = ctypes.create_unicode_buffer(256)
        user32.GetWindowTextW(hwnd, title, 256)
        if owner.value == pid and title.value.startswith("Robokill"):
            results.append(hwnd)
        return True

    user32.EnumDesktopWindows(ctypes.c_void_p(desktop), visit, 0)
    return results[0] if results else None


@contextmanager
def launch(exe, root, timeout, *extra, desktop_name=None, workdir=None, ready_file="interaction.log"):
    require(root.resolve()==(Path(os.environ["LOCALAPPDATA"])/"xx12"/"Robokill").resolve()
            and root.parent.parent.name.startswith("robokill-test-"), "expected an isolated test profile")
    # CreateDesktopW reopens an existing desktop with the same name.
    name = desktop_name or f"robokill_{os.getpid()}_{time.monotonic_ns()}"
    require(name.startswith("robokill_") and name.replace("_","").isalnum(), "invalid test desktop")
    desktop = user32.CreateDesktopW(name, None, None, 0, DESKTOP_ALL, None)
    require(desktop, "CreateDesktopW failed")
    si, pi = STARTUPINFOW(), PROCESS_INFORMATION()
    si.cb = ctypes.sizeof(si)
    si.lpDesktop = f"WinSta0\\{name}"
    trace = root / 'interaction.log'
    trace.unlink(missing_ok=True)
    args = [str(exe), '--trace-input', '--headless', '--seconds', str(timeout), *extra]
    cmd = ctypes.create_unicode_buffer(subprocess.list2cmdline(args))
    monitor = _message_monitor.get()
    try:
        require(kernel32.CreateProcessW(None, cmd, None, None, False, 0x08000000, None,
                                        str(workdir or exe.parent), ctypes.byref(si), ctypes.byref(pi)), "CreateProcessW failed")
        if monitor:
            monitor[0]["pid"] = pi.dwProcessId
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            hwnd = window(desktop, pi.dwProcessId)
            if hwnd and (root / ready_file).exists():
                break
            require(kernel32.WaitForSingleObject(pi.hProcess, 0) != 0, "game exited at startup")
            time.sleep(.04)
        else:
            raise TimeoutError("no game window or trace")
        driver = Driver(hwnd, trace, deadline)
        driver.pid = pi.dwProcessId
        driver.handle = pi.hProcess
        yield driver
        send(hwnd, 0x10, 0, 0)
        require(kernel32.WaitForSingleObject(pi.hProcess, 5000) == 0, "shutdown timeout")
        result = wt.DWORD()
        kernel32.GetExitCodeProcess(ctypes.c_void_p(pi.hProcess), ctypes.byref(result))
        require(result.value == 0, f"game exit {result.value}")
    finally:
        if pi.hProcess:
            # A dying window may reject input before the process finishes flushing logs.
            if kernel32.WaitForSingleObject(pi.hProcess, 2000 if monitor else 0) == 0x102:
                if monitor:
                    monitor[0]["terminatedByHarness"] = True
                kernel32.TerminateProcess(pi.hProcess, 99)
                kernel32.WaitForSingleObject(pi.hProcess, 3000)
            if monitor:
                code = wt.DWORD()
                if kernel32.GetExitCodeProcess(ctypes.c_void_p(pi.hProcess), ctypes.byref(code)):
                    monitor[0]["exitCode"] = f"0x{code.value:08X}"
            kernel32.CloseHandle(pi.hProcess)
            kernel32.CloseHandle(pi.hThread)
        user32.CloseDesktop(desktop)


_message_monitor = ContextVar("message_monitor", default=None)


@contextmanager
def monitor_messages(result, timeout_ms):
    # Each worker may run more than one case. Never share their timing records.
    result.update(maxMessageMs=0, slowMessages=[], sendFailures=[])
    token = _message_monitor.set((result, timeout_ms))
    try:
        yield
    finally:
        _message_monitor.reset(token)


def send(hwnd, msg, wp, lp):
    result, timeout = _message_monitor.get() or (None, 1500)
    if result is not None:
        # The game may have exited between polls. Never send cleanup input to a recycled HWND.
        owner = wt.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value != result["pid"]:
            raise ProcessLookupError("game window closed")
    start = time.monotonic()
    ctypes.set_last_error(0)
    sent = user32.SendMessageTimeoutW(hwnd, msg, wp, lp, 2, timeout, None)
    error = ctypes.get_last_error() if not sent else 0
    elapsed = round((time.monotonic() - start) * 1000, 2)
    if result is not None:
        result["maxMessageMs"] = max(result["maxMessageMs"], elapsed)
        if not sent or elapsed >= 1500:
            result["slowMessages" if sent else "sendFailures"].append(
                dict(unixMs=round(time.time()*1000), message=hex(msg), elapsedMs=elapsed, winError=error))
    if not sent:
        raise RuntimeError(f"SendMessageTimeoutW msg={msg:#x} elapsed={elapsed}ms error={error}")


class Driver:
    def __init__(self, hwnd, trace, deadline):
        self.hwnd, self.trace, self.deadline = hwnd, trace, deadline

    def wait(self, expected):
        end = min(self.deadline, time.monotonic()+4)
        last = ''
        while time.monotonic() < end:
            lines = self.trace.read_text(encoding="utf-8").splitlines()
            if lines:
                last = lines[-1]
                if last.startswith(expected):
                    print(last)
                    return last.split()
            time.sleep(.025)
        raise AssertionError(f"expected {expected}, got {last}")

    def tp(self):
        lines = self.trace.read_text().splitlines()
        if lines:
            for token in lines[-1].split():
                if token.startswith("tp="):
                    return int(token[3:])
        return None

    def wait_tp(self, minimum):
        # Original PlayerBase.beforeTeleporting(): teleporting - teleportOffset < 0.
        # Gameplay input is ignored until the teleport counter reaches 0.
        end = min(self.deadline, time.monotonic()+4)
        last = ''
        while time.monotonic() < end:
            lines = self.trace.read_text().splitlines()
            if lines:
                last = lines[-1]
                if last.startswith("game "):
                    tp = next((int(t[3:]) for t in last.split() if t.startswith("tp=")), None)
                    if tp is not None and tp >= minimum:
                        print(last)
                        return last.split()
            time.sleep(.025)
        raise AssertionError(f"expected tp>={minimum}, got {last}")

    def key(self, vk, duration=.065):
        if isinstance(vk, str):
            vk = ord(vk)
        scan = user32.MapVirtualKeyW(vk, 0)
        flags = 1 | (scan << 16) | (int(vk in (VK_UP, VK_DOWN, VK_DELETE)) << 24)
        send(self.hwnd, WM_KEYDOWN, vk, flags)
        time.sleep(duration)
        send(self.hwnd, WM_KEYUP, vk, flags | 0xC0000000)
        time.sleep(.04)

    def point(self, x, y):
        r = wt.RECT()
        user32.GetClientRect(self.hwnd, ctypes.byref(r))
        scale = min(r.right/800, r.bottom/600)
        return round(r.right/2+(x-400)*scale) | (round(r.bottom/2+(y-300)*scale) << 16)

    def drag(self, source, target):
        start = self.point(*source)
        send(self.hwnd, WM_MOUSEMOVE, 0, start)
        send(self.hwnd, WM_LBUTTONDOWN, 1, start)
        time.sleep(.09)
        for i in range(1,5):
            end = self.point(*(a+(b-a)*i/4 for a,b in zip(source,target)))
            send(self.hwnd, WM_MOUSEMOVE, 1, end)
            time.sleep(.045)
        send(self.hwnd, WM_LBUTTONUP, 0, end)
        time.sleep(.09)

    def click(self, x, y, duration=.08, until=None):
        lp = self.point(x,y)
        send(self.hwnd, WM_MOUSEMOVE, 0, lp)
        send(self.hwnd, WM_LBUTTONDOWN, 1, lp)
        if until:
            end=time.monotonic()+duration
            while time.monotonic()<end and not until(self.trace.read_text().splitlines()[-1].split()):
                time.sleep(.03)
        else:
            time.sleep(duration)
        send(self.hwnd, WM_LBUTTONUP, 0, lp)
        time.sleep(.06)


def tutorial_gate(exe, root, timeout):
    # PlayerBase.beforeTeleporting(): while the start-room comm window is open the
    # original keeps teleportOffset in step with teleporting, so the player cannot
    # move, aim or fire; the 80-tick freeze also holds after the window closes.
    with launch(exe, root, timeout, "--state", "game", "--slot", "1", "--room", "2,4") as d:
        d.wait("game 1 idle 2 4")
        require(d.tp() == -80, "start room is not waiting for teleport")
        lp = d.point(400, 150)
        send(d.hwnd, WM_MOUSEMOVE, 0, lp)
        send(d.hwnd, WM_LBUTTONDOWN, 1, lp)
        scan = user32.MapVirtualKeyW(ord("W"), 0)
        flags = 1 | (scan << 16)
        send(d.hwnd, WM_KEYDOWN, ord("W"), flags)
        end = time.monotonic() + 1.0
        while time.monotonic() < end:
            line = d.trace.read_text().splitlines()[-1]
            if line.startswith("game "):
                f = line.split()
                require(int(f[9]) == 0 and float(f[5]) == 400 and float(f[6]) == 300,
                        "fired or moved during the comm window")
                require(d.tp() == -80, "teleport advanced during the comm window")
            time.sleep(.04)
        send(d.hwnd, WM_KEYUP, ord("W"), flags | 0xC0000000)
        send(d.hwnd, WM_LBUTTONUP, 0, lp)
        for key in ("M", "I", "P"):
            d.key(key)
            time.sleep(.12)
            require(d.trace.read_text().splitlines()[-1].startswith("game "), "HUD opened during comm window")
        d.click(286.5, 160.5)  # SKIP
        send(d.hwnd, WM_MOUSEMOVE, 0, lp)
        send(d.hwnd, WM_LBUTTONDOWN, 1, lp)
        saw_negative = False
        try:
            end = time.monotonic() + 5
            while time.monotonic() < end:
                line = d.trace.read_text().splitlines()[-1]
                tp = d.tp()
                if line.startswith("game ") and tp is not None:
                    f = line.split()
                    if tp < 0:
                        saw_negative = True
                        require(int(f[9]) == 0, "fired while beforeTeleporting")
                    elif tp >= 20:
                        require(int(f[9]) > 0, "did not fire after materializing")
                        break
                time.sleep(.03)
            else:
                raise AssertionError("teleport never completed")
        finally:
            send(d.hwnd, WM_LBUTTONUP, 0, lp)
        require(saw_negative, "pre-teleport phase was not observed")
    print("PASS tutorial teleport gate")


def run(exe, root, timeout):
    slots = [root / f'profile{i}.sav' for i in range(5)]
    for i, path in enumerate(slots):
        path.write_text(f"version=1\nname=A{i}\nepisode=0\nroomX=2\nroomY=4\nlevel={i+5}\n"
                        f"credits={105+i}\nweapon0Unlocked=1\nweapon2Ammo=3\ncustom=keep{i}\n")
    with launch(exe, root, timeout, "--verify-rooms") as d:
        report = (root/"rooms.log").read_text().strip()
        print(report)
        require(report.startswith("rooms=465 types=20 ") and report.endswith("failures=0"), "room simulation failed")
        d.wait("title")
        for key,screen in [("C","credits"),("H","help"),("S","story")]:
            d.key(key)
            d.wait(screen)
            d.key(VK_ESCAPE)
            d.wait("title")
        d.click(400,245)
        d.wait("slots 1 idle")
        d.key(VK_UP)
        d.wait("slots 5 idle")
        d.key(VK_DOWN)
        for i,path in enumerate(slots):
            label = f"slots {i+1} "
            before = [s.read_bytes() for s in slots]
            if i:
                d.key(VK_DOWN)
            d.key(VK_F2)
            d.wait(label+f"edit A{i}|")
            d.key(VK_BACK)
            d.key("B")
            d.key(str(i))
            d.wait(label+f"edit AB{i}|")
            if i%2:
                d.key(VK_RETURN)
            else:
                d.click(295,365)
            d.wait(label+"idle")
            before[i] = before[i].replace(f"name=A{i}".encode(), f"name=AB{i}".encode())
            require([s.read_bytes() for s in slots] == before, "rename changed progress or another slot")
            d.key(VK_DELETE)
            d.wait(label+"confirm")
            if i%2:
                d.key(VK_ESCAPE)
            else:
                d.click(505,365)
            d.wait(label+"idle")
            require(path.read_bytes()==before[i], "cancel deleted save")
        d.key(VK_N)
        d.key("X")
        d.key(VK_ESCAPE)
        d.wait("slots 5 idle")
        require(slots[4].read_bytes()==before[4], "cancel committed rename")
        d.click(330,403)
        d.wait("missions 5 idle unlock=0")
        d.click(215.05,288.5)
        d.wait("game 5 idle 2 4")
        d.click(286.5,160.5)  # SKIP the start-room comm window
        d.wait_tp(-79)
        d.click(686,595)
        d.wait("map 5")
        d.key(VK_ESCAPE)
        d.click(732,595)
        d.wait("inventory 5")
        d.key("I")
        d.click(778,595)
        d.wait("paused 5")
        d.key(VK_ESCAPE)
        d.wait("game 5")
        d.wait_tp(0)
        d.key("A",.8)
        state = d.wait("game 5 idle 2 4")
        require(int(state[5])<336, "pit still blocks walking (original falls into it)")
        # GameObjectBase.falling / MainScene.finishDeath: the pit kills the robot and
        # the 250 tick death sequence respawns it at the level start (no Game Over).
        deadline = min(d.deadline, time.monotonic()+8)
        while time.monotonic() < deadline:
            state = d.trace.read_text().splitlines()[-1].split()
            if state[:7] == ["game","5","idle","2","4","400","300"]:
                break
            time.sleep(.05)
        require(state[:7] == ["game","5","idle","2","4","400","300"], "pit death did not respawn at start")
        d.key("P")
        d.wait("paused 5")
        time.sleep(0.4)
        d.click(400.5,303.5)
        d.wait("slots 5 idle")
        require("credits=109" in slots[4].read_text(), "load lost credits")
        d.key(VK_DELETE)
        d.wait("slots 5 confirm")
        d.key(VK_Y)
        d.wait("slots 5 idle")
        require(not slots[4].exists(), "keyboard deletion failed")
        d.key(VK_DOWN)
        d.key(VK_DELETE)
        d.wait("slots 1 confirm")
        d.click(295,365)
        d.wait("slots 1 idle")
        require(not slots[0].exists(), "mouse deletion failed")
        require([s.read_bytes() for s in slots[1:4]]==before[1:4], "other slots changed")
        d.key(VK_F2)
        d.wait("slots 1 edit PROFILE 1|")
        d.key("Z")
        d.key(VK_RETURN)
        d.wait("slots 1 idle")
        require("name=PROFILE 1Z" in slots[0].read_text(), "empty slot rename failed")
        d.key("1")
        d.wait("game 1 idle 2 4")
        d.click(286.5,160.5)
        d.wait_tp(0)
        d.key("W",1.47)
        d.wait("game 1 idle 2 3")
    require(not slots[4].exists(), "deleted slot recreated on exit")
    # Start with strong shields: the room guards are active during the 80-tick
    # pre-teleport freeze and would otherwise kill a level 1 player.
    slots[4].write_text("version=1\nname=CRATE\nepisode=0\nroomX=3\nroomY=-2\nlevel=30\nshield=1\n")
    with launch(exe,root,timeout,"--state","game","--slot","5") as d:
        d.wait("game 5 idle 3 -2")
        d.wait_tp(0)
        d.key("W",1.1)
        state = d.wait("game 5 idle 3 -2")
        require(184<=int(state[6])<=193, "crate failed to block player")
        d.click(400,90,5,lambda f: f[0]!="game" or int(f[7])<8)
        state = d.wait("game 5 idle 3 -2")
        require(int(state[7])<8, "crate did not break")
        d.key("W",.38)
        state = d.wait("game 5 idle 3 -2")
        require(int(state[6])<180, "destroyed crate still blocks")
        frames = [line.split() for line in d.trace.read_text().splitlines() if line.startswith('game ')]
        require(any(int(f[9]) and int(f[10]) for f in frames), "no bullets and effects")
    # PlayerBase.kill / MainScene.finishDeath: there is no Game Over screen in the
    # original; after the 250 tick death sequence the robot respawns at the level start.
    slots[4].write_text("name=RETRY\nepisode=0\nroomX=3\nroomY=-2\nshield=0.01\n")
    with launch(exe,root,timeout,"--state","game","--slot","5") as d:
        d.wait("game 5 idle 3 -2")
        deadline = min(d.deadline, time.monotonic()+10)
        state = []
        while time.monotonic() < deadline:
            state = d.trace.read_text().splitlines()[-1].split()
            require(state[0] != "failed", "death opened a Game Over screen")
            if state[:7] == ["game","5","idle","2","4","400","300"]:
                break
            time.sleep(.05)
        require(state[:7] == ["game","5","idle","2","4","400","300"], "death did not respawn at level start")
        d.key("P")
        d.wait("paused 5")
        # PauseMenu MAIN MENU button (measured centre 400.5,303.5); there is no S shortcut in the original.
        time.sleep(0.4)
        d.click(400.5,303.5)
        d.wait("slots 5 idle")
    with launch(exe,root,timeout,"--state","game") as d:
        d.wait("game 1 idle 2 3")
    require("name=PROFILE 1Z" in slots[0].read_text(), "restart lost name")
    # Cover the remaining slots and verify the command line cannot silently clear them.
    with launch(exe,root,timeout,"--reset-save","--slot","2") as d:
        d.wait("slots 2 confirm")
        d.key("N")
        d.wait("slots 2 idle")
        require(all(path.exists() for path in slots),"reset bypassed confirmation")
        for i in range(1,4):
            previous = {p:p.read_bytes() for p in slots if p.exists() and p!=slots[i]}
            if i > 1:
                d.key(VK_DOWN)
            d.key(VK_DELETE)
            d.wait(f"slots {i+1} confirm")
            d.key(VK_RETURN)
            d.wait(f"slots {i+1} idle")
            require(not slots[i].exists(), "confirmation failed")
            require(all(p.read_bytes()==data for p,data in previous.items()), "unrelated slot modified")


def fight(d,seconds):
    deadline=time.monotonic()+seconds
    start=d.point(400,150)
    send(d.hwnd,WM_MOUSEMOVE,0,start)
    send(d.hwnd,WM_LBUTTONDOWN,1,start)
    try:
        while time.monotonic()<deadline:
            lines=d.trace.read_text().splitlines()
            if not lines: continue
            line=lines[-1]
            if not line.startswith('game '): break
            if 'target=' in line:
                x,y=map(int,line.split('target=')[1].split()[0].split(','))
                send(d.hwnd,WM_MOUSEMOVE,1,d.point(x,y))
            time.sleep(.025)
    finally:
        send(d.hwnd,WM_LBUTTONUP,0,start)
    print(d.trace.read_text().splitlines()[-1])


def read_profile(save):
    values, items = {}, {}
    for line in save.read_text().splitlines():
        key, value = line.split("=",1)
        if key == "item":
            slot, *details = map(int,value.split())
            items[slot] = details
        elif key in ("clear","taken","goal","open"):
            values.setdefault(key,[]).append(value)
        else:
            values[key] = value
    return values,items


def shop_and_inventory(exe,root,timeout):
    save = root/"profile0.sav"
    def enter_shop(d):
        d.click(286.5,160.5)  # SKIP the start-room comm window
        d.wait_tp(0)
        d.key("W",.69)
        d.key("D",1.15)
        d.wait("shop 1 idle")
    # Check the localized warning and the original English slot errors in the same run.
    save.unlink(missing_ok=True)
    with launch(exe,root,timeout,"--state","game","--lang","zh") as d:
        enter_shop(d)
        data,items = read_profile(save)
        require(len(items)==23 and items[0][0]==items[1][0]==1,"starting loadout or stock")
        d.drag((414,184),(414,388))
        require("现金不足" in d.wait("shop 1 idle drag=-1"),"missing Chinese funds warning")
        require(read_profile(save)==(data,items),"unpaid purchase")
    save.write_text("version=2\nname=TRADER\nepisode=0\nroomX=2\nroomY=4\nlevel=6\ncredits=10150\n"
                    "stockTicks=6000\nitem=0 1 0 0 0 0\nitem=1 1 0 0 0 0\nitem=8 15 0 0 0 0\n"
                    "item=36 4 0 0 0 0\nitem=37 17 5 0 0 0\nitem=38 7 0 0 0 0\nitem=39 2 0 2 15 0\n")
    # Original Shop layout (measured from the SWF): ITEMS FOR SALE 7x3 grid from (394,164),
    # bag 7x4 grid from (394,368), cell step 42, gun slots (200,347),(256,347),(131,436),(327,436),
    # upgrade slots (131,507),(173,507),(285,507),(327,507).
    stock1,stock2,stock3,stock4,emptyStock = (414,184),(456,184),(498,184),(540,184),(414,226)
    gun1,gun3,gun4,unit = (200,347),(131,436),(327,436),(131,507)
    bag1,bag2,bag3 = (414,388),(456,388),(498,388)
    with launch(exe,root,timeout,"--state","game","--lang","en") as d:
        enter_shop(d)
        before = read_profile(save)
        for source,target,error in [(emptyStock,bag1,""),(bag1,gun3,"LEVEL 30"),
                                    (stock2,gun3,"WEAPONS ONLY"),(stock3,unit,"UPGRADES ONLY"),
                                    (stock1,(394,296),""),(emptyStock,stock1,"")]:
            d.drag(source,target)
            time.sleep(.25)
            state = d.trace.read_text().splitlines()[-1]
            require(error in state and read_profile(save)==before,"invalid trade mutated state")
        d.drag(stock1,bag2); time.sleep(.2)
        d.drag(bag2,gun3); time.sleep(.2)
        d.drag(stock2,unit); time.sleep(.2)
        d.drag(stock3,gun4); time.sleep(.2)
        d.drag(stock4,bag2); time.sleep(.3)
        data,items = read_profile(save)
        # Shop prices are item value x7: 200+300+500+450 (with plugin) -> 10150 exactly spent.
        require(data["credits"]=="0" and [items[i][0] for i in range(5)]==[1,1,4,7,17],"four guns or balance")
        require(not any(i>=36 for i in items),"purchase duplicated stock")
        d.drag(bag2,bag3)
        d.drag(bag3,gun1)
        require(read_profile(save)[1][0]==[2,0,2,15,0],"plugin lost on swap")
        d.drag(bag3,emptyStock)
        data,items = read_profile(save)
        require(data["credits"]=="100" and 10 not in items,"sale")
        d.click(400.5,568.5)
        d.wait("game 1 idle")
        d.key("I")
        d.wait("inventory 1")
        d.drag(gun4,bag3)
        d.drag(bag3,gun4)
        require(read_profile(save)[1]==items,"unequip and re-equip")
        d.key(VK_ESCAPE)
        d.key("A",.36)
        d.key("D",.6)
        d.wait("shop 1")
        require(read_profile(save)[1]==items,"shop refilled early")
    with launch(exe,root,timeout,"--state","inventory") as d:
        d.wait("inventory 1")
        data,saved = read_profile(save)
        require(saved==items and data["credits"]=="100","restart changed inventory")
        d.key("I")
        d.click(286.5,160.5)  # SKIP the start-room comm window
        d.wait_tp(0)
        d.click(400,80,.7)
        states = [line.split() for line in d.trace.read_text().splitlines() if line.startswith("game ")]
        require(max(int(f[9]) for f in states)>=4,"equipped weapons did not fire")
    save.write_text(save.read_text().replace("roomY=4","roomY=3")+"clear=2 3\n")
    with launch(exe,root,timeout,"--state","game") as d:
        d.wait("game 1 idle 2 3")
        d.key("M")
        d.wait("map 1")
        d.click(379.5,474.5)
        d.wait("game 1 idle 2 4")
        enter_shop(d)
        require(read_profile(save)[1]==items,"teleport changed inventory")
    print("PASS shop, equipment, swaps, prices, persistence, map teleport")


def pickups(exe,root,timeout):
    save=root/"profile0.sav"
    # Leave the pickups away from the player through several Draw calls.
    # Collecting a shield before the first draw would miss the -1 icon regression.
    save.write_text("version=3\nname=ICONS\nepisode=0\nroomX=2\nroomY=4\nlevel=6\nshield=.5\n"
                    "drop=2 4 492 350 -1 25 0 0 0\ndrop=2 4 544 350 0 250 0 0 0\n"
                    "drop=2 4 596 350 21 0 0 0 0\n")
    with launch(exe,root,timeout,"--state","game") as d:
        d.wait("game 1 idle 2 4")
        capture = root / "backbuffer.png"
        capture.unlink(missing_ok=True)
        d.key(0x77)  # F8
        require(capture.exists() and capture.stat().st_size > 1024, "drop frame missing")
        require("drops=3 " in d.trace.read_text().splitlines()[-1], "missing shield, cash or item")
    print("PASS shield, cash and last item icon rendered together")
    save.write_text("version=2\nname=LOOT\nepisode=0\nroomX=2\nroomY=4\nlevel=6\nshield=.5\n"
                    "drop=2 4 400 300 0 52 0 0 0\ndrop=2 4 400 300 -1 0 0 0 0\n"
                    "drop=2 4 400 300 4 0 8 0 0\ndrop=2 4 556 300 17 5 0 0 0\n")
    with launch(exe,root,timeout,"--state","game") as d:
        d.wait("game 1 idle 2 4")
        d.click(286.5,160.5)  # SKIP the start-room comm window
        d.wait_tp(-79)
        d.key("I")
        data,items=read_profile(save)
        require(data["credits"]=="52" and abs(float(data["shield"])-.55)<.001,"resource pickup")
        require(items[8]==[4,0,8,0,0],"weapon pickup")
    with launch(exe,root,timeout,"--state","game") as d:
        d.click(286.5,160.5)  # SKIP the start-room comm window
        d.wait_tp(0)
        d.key("D",.92)
        data,items=read_profile(save)
        require(items[9][0]==17 and data["credits"]=="52" and "drop" not in data,"ground item persistence")
    save.write_text("version=2\nname=FULL\nepisode=8\nroomX=-3\nroomY=5\nlevel=30\n"
                    "clear=-3 5\ngoal=-4 -3\ngoal=-2 6\ngoal=5 2\n"
                    + "".join(f"item={i} 1 0 0 0 0\n" for i in range(8,36)))
    with launch(exe,root,timeout,"--state","game") as d:
        d.wait("game 1 idle -3 5")
        d.key("I")
        d.wait("inventory 1")
        before,items=read_profile(save)
        require("taken" not in before and before["completed"]=="0","full bag consumed chest")
        d.drag((414,390),(138,436))
        d.key("I")
        d.wait("complete 1 idle episode=8 goals=4")
        after,items=read_profile(save)
        require(items[8][0] in (9,12,15) and len(after["taken"])==1,"reward lost")
    print("PASS pickups, unclaimed loot, full backpack and mission chest")


def missions(exe,root,timeout):
    save = root/"profile0.sav"
    # Start each scenario in the actual last objective room. Seed only the preceding objectives.
    fixtures = [(5,-5,[]),(-3,1,[]),(-1,-8,[(-2,-3),(3,-6),(2,5)]),(0,-5,[]),
                (7,-1,[(4,-6),(-5,1)]),(6,-5,[]),(-10,12,[]),(6,2,[(-5,2),(1,10),(1,0)]),
                (-3,5,[(-4,-3),(-2,6),(5,2)]),(-3,-7,[])]
    for ep,(x,y,goals) in enumerate(fixtures):
        level = 30 if ep in (0,1,3,4) else 250
        save.write_text(f"version=2\nname=VICTORY\nepisode={ep}\nroomX={x}\nroomY={y}\nlevel={level}\n"
                        "credits=5000\nkeys=3\nopen=3 4\n"
                        + "".join(f"goal={a} {b}\n" for a,b in goals)
                        + "".join(f"item={i} 12 0 2 20 0\n" for i in range(4)))
        with launch(exe,root,timeout,"--state","game") as d:
            initial=d.wait(f"game 1 idle {x} {y}")
            require(int(initial[8])>0,"missing objective guards")
            fight(d,24)
            d.wait(f"complete 1 idle episode={ep} goals={len(goals)+1}")
            data,items = read_profile(save)
            require(data["completed"]=="1" and len(data["goal"])==len(goals)+1,"mission progress")
            if ep==8:
                require(data.get("taken") and any(it[0] in (9,12,15) and it[2].bit_count()>=2
                        for slot,it in items.items() if slot>=8),"rare weapon reward")
            if ep==9:
                require(data["score"]=="14" and "wave=10" in d.trace.read_text(),"missing reinforcement")
            if ep==0:
                continue
            if ep==9:
                d.key(VK_ESCAPE)
                d.wait("slots 1")
                d.click(400,211.125)
                d.wait("missions 1 idle unlock=10")
                d.key(VK_ESCAPE)
                d.wait("slots 1")
                d.key("1")
                d.wait("complete 1")
            d.key(VK_RETURN)
            d.wait("game 1 idle")
            after,kept = read_profile(save)
            require(int(after["episode"])==(ep+1)%10 and after["completed"]=="0","mission advance")
            require(after["keys"]=="0" and not {"open","goal","taken"}.intersection(after),"map leaked")
            require(items==kept and data["credits"]==after["credits"],"equipment lost on transition")
        if ep==0:
            with launch(exe,root,timeout,"--state","game") as d:
                d.wait("complete 1 idle episode=0")
                d.click(288,390)
                d.wait("game 1 idle 2 3")
                require(read_profile(save)[0]["episode"]=="1","next mission button")
            with launch(exe,root,timeout,"--state","game") as d:
                d.wait("game 1 idle 2 3")
                require(read_profile(save)[1]==items,"restart lost equipment")
    print("PASS ten mission endings and campaign replay")


if __name__ == "__main__":
    if len(sys.argv)!=4:
        raise SystemExit("usage: run_hidden_interaction.py timeout_seconds log_file exe")
    log = Path(sys.argv[2])
    with tempfile.TemporaryDirectory(prefix="robokill-test-") as tmp:
        os.environ["LOCALAPPDATA"] = tmp
        root = Path(tmp)/"xx12"/"Robokill"
        root.mkdir(parents=True)
        with log.open("w",buffering=1,encoding="utf-8") as stream:
            from contextlib import redirect_stdout
            with redirect_stdout(stream):
                for test in (tutorial_gate,run,shop_and_inventory,pickups,missions):
                    test(Path(sys.argv[3]).resolve(), root, int(sys.argv[1]))
                print("PASS")
    print("PASS",log)
