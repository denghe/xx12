import ctypes
import ctypes.wintypes as w
import os
import sys
import time

u = ctypes.WinDLL("user32", use_last_error=True)
k = ctypes.WinDLL("kernel32", use_last_error=True)
u.CreateDesktopW.restype = w.HANDLE
u.CloseDesktop.argtypes = [w.HANDLE]
k.WaitForSingleObject.argtypes = [w.HANDLE, w.DWORD]
k.CloseHandle.argtypes = [w.HANDLE]
k.TerminateProcess.argtypes = [w.HANDLE, w.UINT]

class SI(ctypes.Structure):
    _fields_ = [("cb", w.DWORD), ("reserved", w.LPWSTR), ("desktop", w.LPWSTR), ("title", w.LPWSTR),
                ("x", w.DWORD), ("y", w.DWORD), ("xs", w.DWORD), ("ys", w.DWORD),
                ("xc", w.DWORD), ("yc", w.DWORD), ("fill", w.DWORD), ("flags", w.DWORD),
                ("show", w.WORD), ("reserved2", w.WORD), ("reserved3", ctypes.c_void_p),
                ("stdin", w.HANDLE), ("stdout", w.HANDLE), ("stderr", w.HANDLE)]

class PI(ctypes.Structure):
    _fields_ = [("process", w.HANDLE), ("thread", w.HANDLE), ("pid", w.DWORD), ("tid", w.DWORD)]

exe = os.path.abspath(sys.argv[1])
log = os.path.splitext(exe)[0] + ".exe.log"
try:
    os.remove(log)
except FileNotFoundError:
    pass
name = "smc_log_probe_" + str(os.getpid())
desktop = u.CreateDesktopW(name, None, None, 0, 0x01FF, None)
if not desktop:
    raise ctypes.WinError(ctypes.get_last_error())
si = SI()
si.cb = ctypes.sizeof(si)
si.desktop = "WinSta0\\" + name
pi = PI()
command = ctypes.create_unicode_buffer('"' + exe + '"')
try:
    if not k.CreateProcessW(None, command, None, None, False, 0, None, os.path.dirname(exe),
                            ctypes.byref(si), ctypes.byref(pi)):
        raise ctypes.WinError(ctypes.get_last_error())
    enum_cb = ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
    def windows():
        result = []
        @enum_cb
        def visit(hwnd, _):
            owner = w.DWORD()
            u.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
            if owner.value == pi.pid:
                cls = ctypes.create_unicode_buffer(128)
                title = ctypes.create_unicode_buffer(256)
                u.GetClassNameW(hwnd, cls, len(cls))
                u.GetWindowTextW(hwnd, title, len(title))
                result.append((hwnd, cls.value, title.value))
            return True
        u.EnumDesktopWindows(desktop, visit, 0)
        return result
    deadline = time.time() + 8
    while time.time() < deadline:
        found = windows()
        dialog = next((row for row in found if row[1] == "#32770"), None)
        if dialog:
            u.SendMessageW(dialog[0], 0x0111, 1, 0)  # WM_COMMAND / IDOK
            break
        if k.WaitForSingleObject(pi.process, 0) != 0x102:
            raise RuntimeError("process exited before startup dialog")
        time.sleep(.05)
    else:
        raise RuntimeError("startup dialog not found")
    time.sleep(2)
    for hwnd, cls, _ in windows():
        if cls != "#32770":
            u.PostMessageW(hwnd, 0x0010, 0, 0)  # WM_CLOSE
    if k.WaitForSingleObject(pi.process, 5000) != 0:
        k.TerminateProcess(pi.process, 99)
        raise RuntimeError("process did not close")
    print("log_exists_after_clean_shutdown=", os.path.exists(log))
    if os.path.exists(log):
        print("log_size=", os.path.getsize(log))
finally:
    if pi.process:
        k.CloseHandle(pi.process)
    if pi.thread:
        k.CloseHandle(pi.thread)
    u.CloseDesktop(desktop)
