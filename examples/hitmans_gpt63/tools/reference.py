"""Run Adobe's standalone projector on a hidden desktop; collect BitmapData, not the screen."""
from pathlib import Path
import argparse, re, struct, subprocess, sys, time, zlib
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import parse_qs
from PIL import Image

HERE = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(HERE.parent/'super-mario-crossover_gpt63'))
from flag_hidden_test import launch, kernel, user

class Receiver(BaseHTTPRequestHandler):
    def reply(self,data=b'ok=1'):
        self.send_response(200)
        self.send_header('Content-Type','application/x-shockwave-flash' if self.command=='GET' else 'text/plain')
        self.send_header('Content-Length',str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if self.path=='/original.swf': self.reply((HERE/'hitmans.swf').read_bytes())
        elif self.path=='/probe.swf': self.reply(self.server.probe)
        else: self.send_error(404)

    def do_POST(self):
        name = self.path[1:]
        n = int(self.headers['Content-Length'])
        if n>8000000 or not re.fullmatch(r'f\d+|done',name): return self.send_error(400)
        fields = parse_qs(self.rfile.read(n).decode())
        if name=='done': self.server.done=True
        else:
            buf=bytearray()
            for pair in fields['pixels'][0].split(','):
                count,color=map(int,pair.split(':'))
                if count<1 or len(buf)+count*4>640*480*4: return self.send_error(400)
                buf.extend(struct.pack('>I',color&0xffffffff)*count)
            Image.frombytes('RGBA',(640,480),bytes(buf),'raw','ARGB').save(out/(name+'.png'))
            print(name,fields['info'][0],file=self.server.log,flush=True)
            self.server.frames+=1
        self.reply()

def container(url):
    patch=out/'patch/frame_1'
    patch.mkdir(parents=True,exist_ok=True)
    code=(HERE/'tools/probe.as').read_text().replace('PROBE_URL',url)
    if args.waves:
        code=code.split('function record()')[0]+(HERE/'tools/waves.as').read_text()
    (patch/'DoAction.as').write_text('stop();\n_quality="MEDIUM";\n'+code)
    temp=out/'compiled.swf'
    subprocess.run([args.java,'-Djava.awt.headless=true','-jar',args.ffdec,'-importScript',
                    HERE/'hitmans.swf',temp,patch.parent],check=True)
    # Retain just the stage header and compiled probe action in the outer movie.
    data=zlib.decompress(temp.read_bytes()[8:])
    i=4+((data[0]>>3)*4+12)//8
    body=data[:i-2]+b'\1\0'
    while i<len(data):
        start=i
        tag=struct.unpack_from('<H',data,i)[0]; i+=2
        length=tag&63
        if length==63:
            length=struct.unpack_from('<I',data,i)[0]; i+=4
        i+=length
        if tag>>6==12:
            body+=data[start:i]+b'\x40\0\0\0'
            return b'FWS\x08'+struct.pack('<I',len(body)+8)+body
    raise ValueError('no probe action')

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('output',type=Path)
    parser.add_argument('--java',default='java')
    parser.add_argument('--waves',action='store_true')
    parser.add_argument('--ffdec',default='ffdec.jar')
    parser.add_argument('--player',default=r'D:\Softs\flashplayer.exe')
    args=parser.parse_args()
    out=args.output.resolve(); out.mkdir(parents=True,exist_ok=True)
    with HTTPServer(('127.0.0.1',0),Receiver) as server, (out/'state.txt').open('w') as server.log:
        url=f'http://127.0.0.1:{server.server_port}/'
        server.probe=container(url)
        server.done=False; server.frames=0; server.timeout=.5
        desktop,pi=launch(args.player,out,0,False,[url+'probe.swf'])
        try:
            deadline=time.monotonic()+200
            while not server.done and time.monotonic()<deadline: server.handle_request()
            if not server.done or server.frames!=(12 if args.waves else 28): raise RuntimeError('incomplete projector run')
        finally:
            if kernel.WaitForSingleObject(pi.process,0)==258:
                kernel.TerminateProcess(pi.process,0)
                kernel.WaitForSingleObject(pi.process,3000)
            kernel.CloseHandle(pi.process)
            user.CloseDesktop(desktop)
