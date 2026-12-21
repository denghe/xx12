#!/usr/bin/env python3
"""Run a GUI executable on an isolated hidden Win32 desktop (no focus steal, no visible window).

Usage: python run_hidden.py <timeout_seconds> <out_log_file> <command line...>
"""
import ctypes, ctypes.wintypes as wt, sys, os

def main():
    timeout = int(sys.argv[1])
    log_path = sys.argv[2]
    cmd = sys.argv[3:]
    user32 = ctypes.WinDLL('user32', use_last_error=True)
    kernel32 = ctypes.WinDLL('kernel32', use_last_error=True)
    DESKTOP_ALL = 0x01FF
    dname = f"zk_hidden_{os.getpid()}"
    hdesk = user32.CreateDesktopW(dname, None, None, 0, DESKTOP_ALL, None)
    if not hdesk:
        raise OSError('CreateDesktopW failed: %d' % ctypes.get_last_error())

    class STARTUPINFOW(ctypes.Structure):
        _fields_ = [('cb', wt.DWORD), ('lpReserved', wt.LPWSTR), ('lpDesktop', wt.LPWSTR), ('lpTitle', wt.LPWSTR),
                    ('dwX', wt.DWORD), ('dwY', wt.DWORD), ('dwXSize', wt.DWORD), ('dwYSize', wt.DWORD),
                    ('dwXCountChars', wt.DWORD), ('dwYCountChars', wt.DWORD), ('dwFillAttribute', wt.DWORD),
                    ('dwFlags', wt.DWORD), ('wShowWindow', wt.WORD), ('cbReserved2', wt.WORD),
                    ('lpReserved2', ctypes.c_void_p), ('hStdInput', wt.HANDLE), ('hStdOutput', wt.HANDLE), ('hStdError', wt.HANDLE)]
    class PROCESS_INFORMATION(ctypes.Structure):
        _fields_ = [('hProcess', wt.HANDLE), ('hThread', wt.HANDLE), ('dwProcessId', wt.DWORD), ('dwThreadId', wt.DWORD)]

    si = STARTUPINFOW()
    si.cb = ctypes.sizeof(si)
    si.lpDesktop = f"WinSta0\\{dname}"
    pi = PROCESS_INFORMATION()

    def quote(a):
        return '"' + a.replace('"', '\\"') + '"'
    full = 'cmd.exe /c "' + ' '.join(quote(a) for a in cmd) + f' > {quote(log_path)} 2>&1"'
    buf = ctypes.create_unicode_buffer(full)
    CREATE_NO_WINDOW = 0x08000000
    ok = kernel32.CreateProcessW(None, buf, None, None, False, CREATE_NO_WINDOW, None, None, ctypes.byref(si), ctypes.byref(pi))
    if not ok:
        err = ctypes.get_last_error()
        user32.CloseDesktop(hdesk)
        raise OSError('CreateProcessW failed: %d' % err)
    WAIT_TIMEOUT = 0x102
    res = kernel32.WaitForSingleObject(pi.hProcess, timeout * 1000)
    code = None
    if res == WAIT_TIMEOUT:
        kernel32.TerminateProcess(pi.hProcess, 99)
        code = 'TIMEOUT'
    else:
        ec = wt.DWORD()
        kernel32.GetExitCodeProcess(pi.hProcess, ctypes.byref(ec))
        code = ec.value
    kernel32.CloseHandle(pi.hProcess)
    kernel32.CloseHandle(pi.hThread)
    user32.CloseDesktop(hdesk)
    print('exit', code)

if __name__ == '__main__':
    main()
