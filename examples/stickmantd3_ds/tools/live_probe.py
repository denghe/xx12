"""Run stickmantd3.swf on a hidden desktop with an injected AS2 probe (frame 2 DoAction).
Usage: python live_probe.py <outdir> <probe.as> [--frames N]
The probe can call send(name, info), shot(name) and dumpTree().
"""
import ctypes as c
from ctypes import wintypes as w
from contextlib import contextmanager
from pathlib import Path
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import parse_qs
import argparse, os, struct, subprocess, time, shutil
from PIL import Image

HERE = Path(__file__).resolve().parent
PROJ = HERE.parent
ROOT = PROJ.parent.parent
FLASH = Path(r'C:\Soft\flashplayer_32_sa_32.0.0.465.exe')
JAVA = Path(r'C:\Soft\tools\jre\jdk-21.0.13.1+2-jre\bin\java.exe')
FFDEC = Path(r'C:\Soft\tools\ffdec\ffdec-cli.jar')

user, kernel = c.windll.user32, c.windll.kernel32
user.CreateDesktopW.restype = w.HANDLE

class Startup(c.Structure):
    _fields_ = [('cb', w.DWORD), ('reserved', w.LPWSTR), ('desktop', w.LPWSTR),
                ('title', w.LPWSTR), ('settings', w.DWORD * 8), ('show', w.WORD),
                ('size', w.WORD), ('data', c.c_void_p), ('handles', w.HANDLE * 3)]
class Process(c.Structure):
    _fields_ = [('process', w.HANDLE), ('thread', w.HANDLE), ('pid', w.DWORD), ('tid', w.DWORD)]

def wsize(hwnd):
    rc = w.RECT(); user.GetClientRect(hwnd, c.byref(rc)); return rc.right, rc.bottom

@contextmanager
def player(movie):
    name = f'stm_{os.getpid()}_{time.monotonic_ns()}'
    desk = w.HANDLE(user.CreateDesktopW(name, None, None, 0, 0x1ff, None))
    if not desk: raise c.WinError()
    si = Startup(cb=c.sizeof(Startup), desktop='WinSta0\\' + name)
    pi = Process(); windows = []
    @c.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
    def enum(hwnd, _):
        pid = w.DWORD(); user.GetWindowThreadProcessId(hwnd, c.byref(pid))
        if pid.value == pi.pid and user.IsWindowVisible(hwnd) and wsize(hwnd)[0] >= 300:
            windows.append(hwnd)
        return True
    try:
        cmd = c.create_unicode_buffer(subprocess.list2cmdline([str(FLASH), str(movie)]))
        if not kernel.CreateProcessW(None, cmd, None, None, False, 0, None, None, c.byref(si), c.byref(pi)):
            raise c.WinError()
        deadline = time.monotonic() + 6
        while not windows:
            if time.monotonic() > deadline: raise TimeoutError('no projector window')
            time.sleep(.02); user.EnumDesktopWindows(desk, enum, 0)
        yield windows[0]
    finally:
        if pi.process:
            if windows: user.PostMessageW(windows[0], 0x10, 0, 0)
            handle = w.HANDLE(pi.process)
            if kernel.WaitForSingleObject(handle, 1200) == 258:
                kernel.TerminateProcess(handle, 1); kernel.WaitForSingleObject(handle, 2000)
            kernel.CloseHandle(handle); kernel.CloseHandle(w.HANDLE(pi.thread))
        user.CloseDesktop(desk)

class Receiver(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        blob = self.server.movie
        print('GET', self.path, len(blob), file=self.server.log, flush=True)
        self.send_response(200); self.send_header('Content-Type','application/x-shockwave-flash')
        self.send_header('Content-Length',str(len(blob))); self.end_headers(); self.wfile.write(blob)
    def do_POST(self):
        n = int(self.headers.get('Content-Length', 0))
        name = self.path[1:]
        if not name.replace('_','').replace('-','').isalnum() or n > 16000000:
            return self.send_error(400)
        raw = self.rfile.read(n).decode('utf-8', 'replace')
        p = parse_qs(raw)
        info = p.get('info',[''])[0]
        print(name, info[:300], file=self.server.log, flush=True)
        if 'pixels' in p:
            dims = int(p['w'][0]), int(p['h'][0])
            data = bytearray()
            for pair in p['pixels'][0].split(','):
                count, color = map(int, pair.split(':'))
                data.extend(struct.pack('>I', color & 0xffffffff) * count)
            im = Image.frombytes('RGBA', dims, bytes(data), 'raw', 'ARGB')
            im.save(self.server.out / (name + '.png'))
        self.send_response(200); self.end_headers(); self.wfile.write(b'ok=1')
        if name == 'done': self.server.done = True

BASE_PROBE = r'''
function send(name,info,im){
    var v=new LoadVars();
    v.info=info;
    if(im!=undefined){
        v.w=im.width; v.h=im.height;
        var a=[]; var last=0; var count=0;
        for(var y=0;y<im.height;y++) for(var x=0;x<im.width;x++){
            var p=im.getPixel32(x,y);
            if(p!=last){ if(count>0)a.push(count+":"+last); count=0; last=p; }
            count++;
        }
        a.push(count+":"+last); v.pixels=a.join(",");
    }
    v.sendAndLoad("URL"+name,new LoadVars(),"POST");
}
function shot(name){ var im=new flash.display.BitmapData(650,400,false,0); im.draw(_root); send(name, "f="+_root._currentframe+" gf="+gframe+" path="+_root._target, im); im.dispose(); }
function tree(mc, pre, depth, lim){
    if(depth<0 || mc==undefined) return;
    var s=pre+mc._target+" x="+mc._x+" y="+mc._y+" fr="+mc._currentframe+" a="+mc._alpha+" vis="+mc._visible;
    if(mc._width!=undefined) s+=" w="+Math.round(mc._width)+" h="+Math.round(mc._height);
    send("tree_"+gframe+"_"+depth, s);
    if(depth>0){
        for(var k in mc){ if(typeof mc[k]=="movieclip" && mc[k]!=mc){ tree(mc[k], pre+" ", depth-1, lim); } }
    }
}
var gframe=0;
function probe(){}
setInterval(function(){ gframe++; probe(); }, 33);
'''

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('out')
    ap.add_argument('probe')
    ap.add_argument('--timeout', type=float, default=60)
    args = ap.parse_args()
    out = Path(args.out).resolve(); out.mkdir(parents=True, exist_ok=True)
    swf = PROJ / 'stickmantd3.swf'
    code = (HERE / 'live' / args.probe).read_text(encoding='utf-8')
    patch = out / 'patch' / 'frame_1'; patch.mkdir(parents=True, exist_ok=True)
    orig = (HERE / 'export' / 'scripts' / 'scripts' / 'frame_1' / 'DoAction_4.as').read_text(encoding='utf-8')
    movie = out / 'probe.swf'
    with HTTPServer(('127.0.0.1', 0), Receiver) as server, (out / 'frames.log').open('w', encoding='utf-8') as log:
        url = f'http://127.0.0.1:{server.server_port}/'
        (patch / 'DoAction_4.as').write_text(orig + '\n' + (BASE_PROBE + code).replace('URL', url), encoding='utf-8')
        subprocess.run([str(JAVA), '-Xmx2g', '-jar', str(FFDEC), '-importScript', str(swf), str(movie), str(patch.parent)], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
        server.movie = movie.read_bytes(); server.out=out; server.log=log; server.done=False
        print('probe bytes', len(server.movie), 'orig', swf.stat().st_size, flush=True)
        with player(url + 'probe.swf'):
            deadline = time.monotonic() + args.timeout
            while not server.done:
                if time.monotonic() > deadline:
                    print('TIMEOUT'); break
                server.timeout = 0.25
                server.handle_request()

if __name__ == '__main__':
    main()
