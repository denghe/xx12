"""Run Adobe's standalone projector on a hidden desktop; sample 3840x2160 via tiled BitmapData."""
from pathlib import Path
import argparse, re, struct, subprocess, sys, threading, time, zlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs
from PIL import Image

HERE = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(HERE.parent/'super-mario-crossover_gpt63'))
from flag_hidden_test import launch, kernel, user

# 16:9 viewport: the 640x480 stage sits centered at 4.5 pixels per stage pixel.
WIDTH,HEIGHT = 3840,2160
TILE_W,TILE_H = 1920,1080
TILES = 4
MARGIN_X = (WIDTH - 640 * HEIGHT // 480) // 2
STAGE_W = 640 * HEIGHT // 480

def decode_tile(text):
    rows=text.split(';')
    if len(rows)!=TILE_H: raise ValueError(f'row count {len(rows)}')
    pack=struct.Struct('>I').pack
    buf=bytearray()
    for row in rows:
        width=0
        for pair in row.split(','):
            count,color=pair.split(':')
            count=int(count); color=int(color)
            if count<1 or width+count>TILE_W: raise ValueError('bad run')
            width+=count
            buf.extend(pack(0xff000000|color)*count)
        if width!=TILE_W: raise ValueError(f'row width {width}')
    return Image.frombytes('RGBA',(TILE_W,TILE_H),bytes(buf),'raw','ARGB')

class Capture:
    def __init__(self,out,log):
        self.out=out; self.log=log
        self.lock=threading.Lock()
        self.tiles={}; self.frames={}
        self.done=False; self.count=0; self.error=None

    def put_tile(self,frame,tile,part,parts,chunk,info):
        with self.lock:
            entry=self.tiles.setdefault((frame,tile),{'parts':{},'total':parts})
            if entry['total']!=parts: raise ValueError('part count changed')
            entry['parts'][part]=chunk
            if info: entry['info']=info
            if len(entry['parts'])<parts: return
            text=';'.join(entry['parts'][k] for k in range(parts))
            frame_info=entry.get('info','')
            del self.tiles[(frame,tile)]
        image=decode_tile(text)
        with self.lock:
            state=self.frames.setdefault(frame,{'tiles':{},'info':''})
            if frame_info: state['info']=frame_info
            state['tiles'][tile]=image
            if len(state['tiles'])<TILES: return
            tiles=[state['tiles'][k] for k in range(TILES)]
            info=state['info']
            del self.frames[frame]
        canvas=Image.new('RGBA',(WIDTH,HEIGHT))
        for ti,image in enumerate(tiles):
            canvas.paste(image,((ti%2)*TILE_W,(ti//2)*TILE_H))
        try:
            root_frame=int(info.split(',')[0])
        except ValueError:
            root_frame=-1
        if root_frame!=3:
            # Menus, ads, credits and endings are 640 wide. Match the native
            # layout: keep them centered and extend the edge columns sideways.
            left=canvas.crop((MARGIN_X,0,MARGIN_X+1,HEIGHT)).resize((MARGIN_X,HEIGHT),Image.Resampling.NEAREST)
            right=canvas.crop((MARGIN_X+STAGE_W-1,0,MARGIN_X+STAGE_W,HEIGHT)).resize((WIDTH-MARGIN_X-STAGE_W,HEIGHT),Image.Resampling.NEAREST)
            canvas.paste(left,(0,0))
            canvas.paste(right,(MARGIN_X+STAGE_W,0))
        canvas.save(self.out/(frame+'.png'))
        with self.lock:
            self.log.write(frame+' '+info+'\n'); self.log.flush()
            self.count+=1
            print(frame,info,file=sys.stderr,flush=True)

    def report(self,name,info):
        with self.lock:
            if name=='done': self.done=True
            elif name.startswith('f'):
                self.log.write(name+' '+info+'\n'); self.log.flush()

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
        name=self.path[1:]
        n=int(self.headers['Content-Length'])
        if n>4000000 or name not in ('tile','report'): return self.send_error(400)
        fields=parse_qs(self.rfile.read(n).decode())
        try:
            if name=='tile':
                frame=fields['frame'][0]
                if not re.fullmatch(r'f\d+',frame): return self.send_error(400)
                tile=int(fields['tile'][0]); part=int(fields['part'][0]); parts=int(fields['parts'][0])
                if not (0<=tile<TILES and 0<=part<parts<=64): return self.send_error(400)
                self.reply()
                self.server.capture.put_tile(frame,tile,part,parts,fields.get('chunk',[''])[0],fields.get('info',[''])[0])
            else:
                rname=fields['name'][0]
                if not re.fullmatch(r'f\d+|done',rname): return self.send_error(400)
                self.reply()
                self.server.capture.report(rname,fields['info'][0])
        except Exception as error:
            self.server.capture.error=error
            raise

def container(out,probe,url,java,ffdec):
    patch=out/'patch/frame_1'
    patch.mkdir(parents=True,exist_ok=True)
    (patch/'DoAction.as').write_text('stop();\n_quality="MEDIUM";\n'+probe.replace('PROBE_URL',url))
    temp=out/'compiled.swf'
    subprocess.run([java,'-Djava.awt.headless=true','-jar',ffdec,'-importScript',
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
    parser.add_argument('--timeout',type=float,default=3600)
    args=parser.parse_args()
    out=args.output.resolve(); out.mkdir(parents=True,exist_ok=True)
    code=(HERE/'tools/probe.as').read_text()
    if args.waves:
        code=code.split('function record()')[0]+(HERE/'tools/waves.as').read_text()
    expected=12 if args.waves else 28
    class Server(ThreadingHTTPServer):
        daemon_threads=True
    with Server(('127.0.0.1',0),Receiver) as server, (out/'state.txt').open('w') as log:
        url=f'http://127.0.0.1:{server.server_port}/'
        server.probe=container(out,code,url,args.java,args.ffdec)
        server.capture=Capture(out,log)
        server.timeout=.5
        desktop,pi=launch(args.player,out,0,False,[url+'probe.swf'])
        try:
            deadline=time.monotonic()+args.timeout
            while time.monotonic()<deadline:
                if server.capture.error: raise server.capture.error
                if server.capture.done and server.capture.count==expected: break
                server.handle_request()
            if not server.capture.done or server.capture.count!=expected:
                raise RuntimeError(f'incomplete projector run: {server.capture.count}/{expected}')
        finally:
            if kernel.WaitForSingleObject(pi.process,0)==258:
                kernel.TerminateProcess(pi.process,0)
                kernel.WaitForSingleObject(pi.process,3000)
            kernel.CloseHandle(pi.process)
            user.CloseDesktop(desktop)
            print(f'{server.capture.count} frames captured',file=sys.stderr,flush=True)
