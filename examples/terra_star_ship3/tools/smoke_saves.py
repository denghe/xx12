"""Run the actual Windows game on a private desktop with disposable save directories."""
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import time


class StartupInfo(c.Structure):
    _fields_ = [('cb', w.DWORD), ('reserved', w.LPWSTR), ('desktop', w.LPWSTR), ('title', w.LPWSTR),
                ('geometry', w.DWORD * 8), ('show', w.WORD), ('reserved2', w.WORD), ('reserved3', c.c_void_p),
                ('stdin', w.HANDLE), ('stdout', w.HANDLE), ('stderr', w.HANDLE)]


class ProcessInfo(c.Structure):
    _fields_ = [('process', w.HANDLE), ('thread', w.HANDLE), ('pid', w.DWORD), ('tid', w.DWORD)]


user = c.WinDLL('user32', use_last_error=True)
kernel = c.WinDLL('kernel32', use_last_error=True)
user.CreateDesktopW.restype = w.HANDLE
user.CloseDesktop.argtypes = [w.HANDLE]
user.WaitForInputIdle.argtypes = [w.HANDLE, w.DWORD]
user.GetWindowThreadProcessId.argtypes = [w.HWND, c.POINTER(w.DWORD)]
user.GetWindowTextW.argtypes = [w.HWND, w.LPWSTR, c.c_int]
user.GetClientRect.argtypes = [w.HWND, c.POINTER(w.RECT)]
user.ShowWindow.argtypes = [w.HWND, c.c_int]
kernel.CloseHandle.argtypes = [w.HANDLE]
kernel.TerminateProcess.argtypes = [w.HANDLE, w.UINT]
kernel.WaitForSingleObject.argtypes = [w.HANDLE, w.DWORD]
kernel.GetExitCodeProcess.argtypes = [w.HANDLE, c.POINTER(w.DWORD)]
user.SetProcessDpiAwarenessContext(c.c_void_p(-4))
enum_proc = c.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
user.EnumDesktopWindows.argtypes = [w.HANDLE, enum_proc, w.LPARAM]
user.PostMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]


def check(ok, message):
    if not ok:
        raise RuntimeError(message)


def run(exe, root, desktop, name):
    processes = []

    def launch(path, seconds=None):
        args = [str(exe), '--world', str(path)]
        if seconds:
            args += ['--seconds', str(seconds)]
        cmd = c.create_unicode_buffer(subprocess.list2cmdline(args))
        si = StartupInfo(c.sizeof(StartupInfo), None, 'WinSta0\\' + name)
        pi = ProcessInfo()
        if not kernel.CreateProcessW(None, cmd, None, None, False, 0, None, str(exe.parent),
                                     c.byref(si), c.byref(pi)):
            raise c.WinError(c.get_last_error())
        kernel.CloseHandle(pi.thread)
        processes.append(pi)
        return pi

    def finish(pi, expected=0):
        check(kernel.WaitForSingleObject(pi.process, 30000) == 0, f'process {pi.pid} timed out')
        code = w.DWORD()
        check(kernel.GetExitCodeProcess(pi.process, c.byref(code)), 'cannot get exit status')
        check(code.value == expected, f'expected exit {expected}, got {code.value:#x}')

    def alive(pi):
        return kernel.WaitForSingleObject(pi.process, 0) == 258

    def window(pi):
        matches = []

        @enum_proc
        def visit(hwnd, _):
            pid = w.DWORD()
            user.GetWindowThreadProcessId(hwnd, c.byref(pid))
            title = c.create_unicode_buffer(512)
            user.GetWindowTextW(hwnd, title, len(title))
            if pid.value == pi.pid and title.value.startswith('Terra Star Ship 3  |'):
                matches.append(hwnd)
            return True

        deadline = time.monotonic() + 20
        while alive(pi) and time.monotonic() < deadline:
            user.EnumDesktopWindows(desktop, visit, 0)
            if matches and user.WaitForInputIdle(pi.process, 5000) == 0:
                return matches[0]
            time.sleep(.05)
        raise RuntimeError('no game window on the private desktop')

    def editor(kind, save):
        path = root / kind / 'map_001.mdb'
        pi = launch(path)
        hwnd = window(pi)
        rect = w.RECT()
        check(user.GetClientRect(hwnd, c.byref(rect)), 'cannot get game size')
        cx, cy = rect.right / 2, rect.bottom / 2
        scale = min(rect.right / 1000, rect.bottom / 720)

        def click(x, y, closing=False):
            point = round(x) | (round(y) << 16)
            # The final button closes the HWND on mouse-down.
            for msg in ((0x200, 0x201) if closing else (0x200, 0x201, 0x202)):
                check(user.PostMessageW(hwnd, msg, int(msg == 0x201), point), 'input failed')
                time.sleep(.06)
            time.sleep(.25)

        time.sleep(1)
        click(cx, cy + (260 if kind == 'map' else 182) * scale)
        time.sleep(.6)
        click(120 * scale, 210 * scale)
        click(214 * scale, 275 * scale)
        time.sleep(.5)
        data = path if kind == 'map' else path.parent / 'planets.mdb'
        check(data.is_file(), 'editor did not open')
        before = data.read_bytes()
        click(cx + 12 * scale, cy + 20 * scale)
        user.PostMessageW(hwnd, 0x10, 0, 0)  # WM_CLOSE: must keep the dirty document alive
        time.sleep(.3)
        check(alive(pi), f'{kind} closed without prompting')
        click(cx + 184 * scale, cy + 53 * scale)  # cancel
        check(alive(pi), f'{kind} cancel closed the window')
        user.PostMessageW(hwnd, 0x10, 0, 0)
        time.sleep(.3)
        click(cx - (184 if save else 0) * scale, cy + 53 * scale, closing=True)
        finish(pi)
        check((data.read_bytes() != before) == save, f'{kind} unexpected database change')
        print(f'PASS {kind} editor: deferred close, cancel, then {"save" if save else "discard"}')

    try:
        path = root / '独占 测试' / 'map_001.mdb'
        first = launch(path, 90)
        window(first)
        finish(launch(path.with_name('map_002.mdb'), .2), 2)
        check(not path.with_name('map_002.mdb').exists(), 'second process touched its map')
        finish(launch(root / 'other' / path.name, .2))
        check(alive(first) and path.is_file(), 'first process did not stay open')
        check(kernel.TerminateProcess(first.process, 99), 'forced shutdown failed')
        finish(first, 99)
        finish(launch(path, .2))
        finish(launch(path, .2))
        minimized = launch(root / 'minimized' / 'map_001.mdb')
        minimized_hwnd = window(minimized)
        user.ShowWindow(minimized_hwnd, 6)  # SW_MINIMIZE
        user.PostMessageW(minimized_hwnd, 0x10, 0, 0)  # WM_CLOSE
        finish(minimized)
        print('PASS minimized window: close restores the update path and exits cleanly')
        blocked = root / 'not_a_directory'
        blocked.write_bytes(b'')
        finish(launch(blocked / path.name, .2), 3)
        print('PASS game processes: same directory rejected, different directories independent, crash and clean restart, invalid root')
        editor('map', True)
        editor('planet', False)
    finally:
        for pi in processes:
            if alive(pi):
                kernel.TerminateProcess(pi.process, 100)
                kernel.WaitForSingleObject(pi.process, 5000)
            kernel.CloseHandle(pi.process)


if __name__ == '__main__':
    name = 'ts3_smoke_' + str(os.getpid())
    desktop = user.CreateDesktopW(name, None, None, 0, 0x1ff, None)
    if not desktop:
        raise c.WinError(c.get_last_error())
    try:
        with tempfile.TemporaryDirectory(prefix='ts3_smoke_') as temp:
            run(Path(sys.argv[1]).resolve(), Path(temp), desktop, name)
    finally:
        user.CloseDesktop(desktop)
