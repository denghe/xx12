"""Run an offline symbol bake or a scripted Adobe projector comparison on Win32."""
import ctypes as c
from ctypes import wintypes as w
from contextlib import contextmanager
from pathlib import Path
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import parse_qs
import argparse, os, struct, subprocess, time
from PIL import Image

HERE = Path(__file__).resolve().parents[1]
user, kernel = c.windll.user32, c.windll.kernel32
user.CreateDesktopW.restype = w.HANDLE


class Startup(c.Structure):
    _fields_ = [('cb', w.DWORD), ('reserved', w.LPWSTR), ('desktop', w.LPWSTR),
                ('title', w.LPWSTR), ('settings', w.DWORD * 8), ('show', w.WORD),
                ('size', w.WORD), ('data', c.c_void_p), ('handles', w.HANDLE * 3)]


class Process(c.Structure):
    _fields_ = [('process', w.HANDLE), ('thread', w.HANDLE), ('pid', w.DWORD), ('tid', w.DWORD)]


def size(hwnd):
    rc = w.RECT()
    user.GetClientRect(hwnd, c.byref(rc))
    return rc.right, rc.bottom


@contextmanager
def player(exe, movie):
    name = f'tank_{os.getpid()}_{time.monotonic_ns()}'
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
        if pid.value == pi.pid and user.IsWindowVisible(hwnd) and size(hwnd)[0] >= 320:
            windows.append(hwnd)
        return True

    try:
        cmd = c.create_unicode_buffer(subprocess.list2cmdline([str(exe), movie]))
        if not kernel.CreateProcessW(None, cmd, None, None, False, 0, None, None,
                                     c.byref(si), c.byref(pi)):
            raise c.WinError()
        deadline = time.monotonic() + 5
        while not windows:
            if time.monotonic() > deadline:
                raise TimeoutError('no projector window')
            time.sleep(.02)
            user.EnumDesktopWindows(desk, enum, 0)
        yield windows[0]
    finally:
        if pi.process:
            if windows:
                user.PostMessageW(windows[0], 0x10, 0, 0)
            handle = w.HANDLE(pi.process)
            if kernel.WaitForSingleObject(handle, 1000) == 258:
                kernel.TerminateProcess(handle, 1)
                kernel.WaitForSingleObject(handle, 2000)
            kernel.CloseHandle(handle)
            kernel.CloseHandle(w.HANDLE(pi.thread))
        user.CloseDesktop(desk)


class Receiver(BaseHTTPRequestHandler):
    def do_GET(self):
        blob = self.server.movie
        self.send_response(200)
        self.send_header('Content-Type','application/x-shockwave-flash')
        self.send_header('Content-Length',str(len(blob)))
        self.end_headers()
        self.wfile.write(blob)

    def do_POST(self):
        n = int(self.headers['Content-Length'])
        name = self.path[1:]
        if not name.replace('_','').isalnum() or n > 4000000:
            return self.send_error(400)
        p = parse_qs(self.rfile.read(n).decode())
        if name=='states':
            for row in p['info'][0].split(';'):
                print('state',row,file=self.server.log,flush=True)
        else:
            print(name,p['info'][0],file=self.server.log,flush=True)
        if 'pixels' in p:
            dims = int(p['w'][0]), int(p['h'][0])
            assert 0 < dims[0] <= 512 and 0 < dims[1] <= 512
            data = bytearray()
            for pair in p['pixels'][0].split(','):
                count, color = map(int,pair.split(':'))
                if count < 1 or len(data)+4*count > dims[0]*dims[1]*4:
                    return self.send_error(400)
                data.extend(struct.pack('>I',color & 0xffffffff)*count)
            im = Image.frombytes('RGBA',dims,bytes(data),'raw','ARGB')
            im.save(self.server.out / (name+'.png'))
        self.send_response(200)
        self.end_headers()
        self.wfile.write(b'ok=1')
        if name == 'done':
            self.server.done = True


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('mode',choices=['art','play','hover','down'])
    parser.add_argument('out',type=Path)
    parser.add_argument('--player',default=r'D:\Softs\flashplayer.exe')
    parser.add_argument('--java',default='java')
    parser.add_argument('--ffdec',default='ffdec.jar')
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    with HTTPServer(('127.0.0.1',0),Receiver) as server, (out/'frames.log').open('w') as log:
        url = f'http://127.0.0.1:{server.server_port}/'
        code = (HERE/'tools/probe.as').read_text().replace('URL',url)
        movie = HERE/'tank.swf'
        cli = [args.java,'-Djava.awt.headless=true','-jar',args.ffdec]
        if args.mode in ('hover','down'):
            # Select the real DefineButton2 state without moving the OS cursor.
            import xml.etree.ElementTree as ET
            xml = out/'buttons.xml'
            subprocess.run(cli+['-swf2xml',movie,xml],check=True)
            tree = ET.parse(xml)
            flag = 'buttonStateOver' if args.mode=='hover' else 'buttonStateDown'
            for record in tree.iterfind('.//item[@type="BUTTONRECORD"]'):
                record.set('buttonStateUp',record.get(flag))
            tree.write(xml,encoding='UTF-8',xml_declaration=True)
            movie = out/'buttons.swf'
            subprocess.run(cli+['-xml2swf',xml,movie],check=True)
            code += '''function probe(){
                var f=main.g_systimer;
                if(f==1)gotoAndStop(4);
                if(f==12)shot("menu");
                if(f==13)gotoAndStop(10);
                if(f==15)shot("back");
                if(f==20)send("done",f);
            }'''
        else:
            code += (HERE/'tools'/(args.mode+'.as')).read_text()
        patch = out/'patch/frame_2'
        patch.mkdir(parents=True,exist_ok=True)
        (patch/'DoAction.as').write_text(code)
        subprocess.run(cli+['-importScript',movie,out/'probe.swf',patch.parent],check=True)
        server.movie = (out/'probe.swf').read_bytes()
        server.out, server.log, server.done, server.timeout = out, log, False, .5
        with player(args.player,url+'probe.swf'):
            deadline = time.monotonic()+150
            while not server.done:
                if time.monotonic()>deadline:
                    raise TimeoutError('Incomplete projector capture')
                server.handle_request()
