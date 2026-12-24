"""Silent playtest of an AS3 SWF: hidden Win32 desktop + in-player capture.

The projector runs on a private desktop (nothing appears on the user's screen) and
loads tools/capshell/wrapper.swf from this local server. The wrapper draws the movie
into a BitmapData inside Flash and POSTs RLE pixels back, so no DWM composition and
no screen scraping is involved.

Commands for the running player are queued by writing them into <out>/cmd.txt:
    click 350 300     move 350 300     key 13     cap name     quit
One line per command; the file is consumed on the player's next frame.
"""
import ctypes as c
from ctypes import wintypes as w
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse, parse_qs
import argparse, os, struct, subprocess, sys, threading, time, zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
user, kernel = c.windll.user32, c.windll.kernel32
user.CreateDesktopW.restype = w.HANDLE


class Startup(c.Structure):
    _fields_ = [('cb', w.DWORD), ('reserved', w.LPWSTR), ('desktop', w.LPWSTR),
                ('title', w.LPWSTR), ('settings', w.DWORD * 8), ('show', w.WORD),
                ('size', w.WORD), ('data', c.c_void_p), ('handles', w.HANDLE * 3)]


class Process(c.Structure):
    _fields_ = [('process', w.HANDLE), ('thread', w.HANDLE), ('pid', w.DWORD), ('tid', w.DWORD)]


def client_size(hwnd):
    rc = w.RECT()
    user.GetClientRect(hwnd, c.byref(rc))
    return rc.right, rc.bottom


@contextmanager
def player(exe, url):
    name = f'kr_{os.getpid()}_{time.monotonic_ns()}'
    desk = w.HANDLE(user.CreateDesktopW(name, None, None, 0, 0x1ff, None))
    if not desk:
        raise c.WinError()
    si = Startup(cb=c.sizeof(Startup), desktop='WinSta0\\' + name)
    pi = Process()
    windows = []

    @c.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
    def enum(hwnd, _):
        pid = w.DWORD()
        user.GetWindowThreadProcessId(hwnd, c.byref(pid))
        if pid.value == pi.pid and user.IsWindowVisible(hwnd) and client_size(hwnd)[0] >= 320:
            windows.append(hwnd)
        return True

    try:
        cmd = c.create_unicode_buffer(subprocess.list2cmdline([str(exe), url]))
        if not kernel.CreateProcessW(None, cmd, None, None, False, 0, None, None,
                                     c.byref(si), c.byref(pi)):
            raise c.WinError()
        deadline = time.monotonic() + 15
        while not windows:
            if time.monotonic() > deadline:
                raise TimeoutError('no projector window')
            time.sleep(.02)
            user.EnumDesktopWindows(desk, enum, 0)
        print(f'window {windows[0]} client {client_size(windows[0])}', flush=True)
        yield windows[0]
    finally:
        if pi.process:
            if windows:
                user.PostMessageW(windows[0], 0x10, 0, 0)
            handle = w.HANDLE(pi.process)
            if kernel.WaitForSingleObject(handle, 1500) == 258:
                kernel.TerminateProcess(handle, 1)
                kernel.WaitForSingleObject(handle, 3000)
            kernel.CloseHandle(handle)
            kernel.CloseHandle(w.HANDLE(pi.thread))
        user.CloseDesktop(desk)


def write_png(path, width, height, rows):
    raw = b''.join(b'\x00' + r for r in rows)

    def chunk(tag, data):
        return (struct.pack('>I', len(data)) + tag + data
                + struct.pack('>I', zlib.crc32(tag + data) & 0xffffffff))

    png = (b'\x89PNG\r\n\x1a\n'
           + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 6, 0, 0, 0))
           + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))
    path.write_bytes(png)


class Handler(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.0'

    def log_message(self, *a):
        pass

    def do_GET(self):
        u = urlparse(self.path)
        srv = self.server
        if u.path != '/cmd':
            print('get', u.path, flush=True)
        if u.path == '/wrapper.swf':
            self.serve(srv.wrapper, 'application/x-shockwave-flash')
        elif u.path == '/game.swf':
            self.serve(srv.game, 'application/x-shockwave-flash')
        elif u.path == '/cmd':
            q = parse_qs(u.query)
            frame = q.get('f', ['0'])[0]
            srv.frame = frame
            srv.polls += 1
            if srv.polls % 60 == 1:
                print(f'poll #{srv.polls} frame={frame}', flush=True)
            body = b''
            try:
                if srv.cmd.exists():
                    body = srv.cmd.read_bytes()
                    srv.cmd.unlink()
            except OSError:
                body = b''
            self.respond(200, body, 'text/plain')
        else:
            self.respond(404, b'')

    def do_POST(self):
        srv = self.server
        n = int(self.headers.get('Content-Length') or 0)
        if self.path == '/log':
            msg = self.rfile.read(n).decode('utf-8', 'replace')
            logdir = srv.out / 'xlog'
            logdir.mkdir(exist_ok=True)
            srv.logseq = getattr(srv, 'logseq', 0) + 1
            (logdir / f'{srv.logseq:05d}.txt').write_text(msg, encoding='utf-8')
            print('log', msg, flush=True)
            return self.respond(200, b'ok')
        if self.path.startswith('/shot/') and 8 < n < 40_000_000:
            blob = self.rfile.read(n)
            name = self.path[6:]
            if not name.replace('_', '').isalnum():
                return self.respond(400, b'')
            width, height, frame, pairs = struct.unpack('>HHiI', blob[:12])
            px = bytearray()
            pos = 12
            last = None
            for _ in range(pairs):
                count, color = struct.unpack('>II', blob[pos:pos + 8])
                pos += 8
                if last is None or last != color:
                    last = color
                    row = struct.pack('>BBBB', (color >> 16) & 255, (color >> 8) & 255,
                                      color & 255, (color >> 24) & 255) * count
                    px.extend(row)
                else:
                    px.extend(row)
            rows = [bytes(px[i:i + width * 4]) for i in range(0, width * height * 4, width * 4)]
            write_png(srv.out / f'{name}.png', width, height, rows)
            srv.shots += 1
            srv.last = time.monotonic()
            print(f'shot {name} frame={frame}', flush=True)
            if name == 'done':
                srv.done = True
        return self.respond(200, b'ok')

    def serve(self, path, kind):
        data = path.read_bytes()
        self.send_response(200)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def respond(self, code, body, kind='text/plain'):
        self.send_response(code)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def drive(steps, cmd, gap=0.4):
    """Feed the scripted plan into cmd.txt; the movie consumes it on its next frame."""
    for step in steps.split(';'):
        step = step.strip()
        if not step:
            continue
        if step[0] == 'w':
            time.sleep(float(step[1:]))
            continue
        cmd.write_text(step.replace('|', ' ') + '\n')
        time.sleep(gap)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('out', type=Path)
    ap.add_argument('--player', default=r'C:\Soft\flashplayer_32_sa_32.0.0.465.exe')
    ap.add_argument('--game', default=str(HERE.parents[1] / 'kingdom-rush-12141.swf'))
    ap.add_argument('--port', type=int, default=8712)
    ap.add_argument('--timeout', type=float, default=600)
    ap.add_argument('--idle', type=float, default=240)
    ap.add_argument('--direct', action='store_true', help='load the game SWF itself instead of wrapper.swf')
    ap.add_argument('--steps', default='', help='semicolon list: w<sec> waits; anything else is queued as a command')
    ap.add_argument('--gap', type=float, default=0.4, help='seconds between queued commands')
    a = ap.parse_args()
    out = a.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    cmd = out / 'cmd.txt'
    if cmd.exists():
        cmd.unlink()

    srv = ThreadingHTTPServer(('127.0.0.1', a.port), Handler)
    srv.wrapper, srv.game, srv.out, srv.cmd = HERE / 'wrapper.swf', Path(a.game), out, cmd
    srv.done, srv.shots, srv.frame, srv.polls = False, 0, '0', 0
    srv.last = time.monotonic()
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    print(f'serving on {a.port} -> {out}', flush=True)
    try:
        url = f'http://127.0.0.1:{a.port}/' + ('game.swf' if a.direct else 'wrapper.swf')
        if a.steps:
            threading.Thread(target=drive, args=(a.steps, cmd, a.gap), daemon=True).start()
        with player(a.player, url) as hwnd:
            start = time.monotonic()
            while True:
                time.sleep(.5)
                now = time.monotonic()
                if srv.done:
                    print('player reported done', flush=True)
                    break
                if now - start > a.timeout:
                    print('timeout', flush=True)
                    break
                if now - srv.last > a.idle:
                    print('idle without captures', flush=True)
                    break
    finally:
        srv.shutdown()
        print(f'shots={srv.shots}', flush=True)


if __name__ == '__main__':
    main()
