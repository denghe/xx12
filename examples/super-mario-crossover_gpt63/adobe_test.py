"""Launch Adobe's standalone player and record the SWF display list on hidden desktops."""
from flag_hidden_test import HERE,BUILD,HEROES,launch,user,kernel
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from urllib.parse import urlsplit
import argparse, threading, time, zlib, json, hashlib
from PIL import Image

WORK = BUILD/"smc_adobe"
class Receiver(BaseHTTPRequestHandler):
    def log_message(self,*args):
        pass
    def respond(self,data=b"OK"):
        self.send_response(200)
        self.send_header("Content-Type","application/x-shockwave-flash" if self.command=="GET" else "text/plain")
        self.send_header("Content-Length",str(len(data)))
        self.end_headers()
        self.wfile.write(data)
    def do_GET(self):
        path=urlsplit(self.path).path
        if path=="/original.swf":self.respond(self.server.movie)
        elif path=="/Probe.swf":self.respond(self.server.probe)
        else:self.send_error(404)
    def do_POST(self):
        if self.path.startswith("/xxx"):
            self.rfile.read(int(self.headers.get("Content-Length","0")))
            return self.respond(bytes.fromhex("46575309120000000800003c010040000000"))
        route = urlsplit(self.path).path.split("/")
        if len(route)!=4 or tuple(route[1:3]) not in self.server.jobs:
            return self.send_error(404)
        _,i,mode,tag=route
        folder=self.server.jobs[i,mode]
        n=int(self.headers.get("Content-Length","0"))
        if n>16000000:return self.send_error(413)
        data=self.rfile.read(n)
        if tag=="frames":
            while data:
                size=int.from_bytes(data[:2],"big")
                note=data[2:2+size].decode()
                length=int.from_bytes(data[2+size:6+size],"big")
                assert length>0
                f=int(note.split()[0])
                (folder/f"{f}.argb").write_bytes(data[6+size:6+size+length])
                with (folder/"frames.log").open("a") as log:print(note,file=log)
                data=data[6+size+length:]
        else:
            print(folder.name,tag,data[:160],flush=True)
            with (folder/"run.log").open("a") as log:print(tag,data,file=log)
            if tag in ("error","done"):self.server.finished.add((i,mode))
        self.respond()

def capture(out,cases,limit=22,power=1):
    if power not in (1,2,3): raise ValueError("invalid flag pState")
    out=out.resolve()
    out.mkdir(parents=True)
    server=ThreadingHTTPServer(("127.0.0.1",0),Receiver)
    server.finished=set()
    server.jobs={}
    server.probe=(WORK/"Probe.swf").read_bytes()
    url=f"http://127.0.0.1:{server.server_port}/"
    source=(HERE/"super-mario-crossover.swf").read_bytes()
    body=zlib.decompress(source[8:])
    tracker=b"http://core.mochibot.com/my/core.swf"
    assert body.count(tracker)==1
    server.movie=source[:8]+zlib.compress(body.replace(tracker,url.encode().ljust(len(tracker),b"x")))
    metadata = dict(original=hashlib.sha256(source).hexdigest(),tracker="loopback",
                    probe=hashlib.sha256(server.probe).hexdigest(),flagPower=power,
                    player=hashlib.sha256((WORK/"projector.exe").read_bytes()).hexdigest())
    (out/"source.json").write_text(json.dumps(metadata,indent=2))
    threading.Thread(target=server.serve_forever,daemon=True).start()
    procs=[]
    try:
        for index,mode in cases:
            folder=out/(HEROES[index]+"_"+mode)
            folder.mkdir()
            server.jobs[str(index),mode]=folder
            procs.append(launch(WORK/"projector.exe",folder,index,False,[url+f"Probe.swf?hero={index}&mode={mode}&power={power}"]))
        deadline=time.monotonic()+limit
        while len(server.finished)<len(cases) and time.monotonic()<deadline:
            if all(kernel.WaitForSingleObject(pi.process,0)==0 for _,pi in procs):break
            time.sleep(.05)
    finally:
        time.sleep(.4)
        for desktop,pi in procs:
            if kernel.WaitForSingleObject(pi.process,0)==258:
                kernel.TerminateProcess(pi.process,99)
                kernel.WaitForSingleObject(pi.process,3000)
            kernel.CloseHandle(pi.process)
            user.CloseDesktop(desktop)
        server.shutdown()
        server.server_close()
    for root in server.jobs.values():
        frames=sorted(root.glob("*.argb"))
        print(root.name,len(frames))
        for path in frames:
            data=zlib.decompress(path.read_bytes())
            im=Image.frombytes("RGBA",(512,480),data[:512*480*4],"raw","ARGB")
            im.convert("RGB").save(path.with_suffix(".png"),compress_level=1)
            if path.stem!="-1":
                pic=Image.frombytes("RGBA",(160,112),data[512*480*4:],"raw","ARGB")
                pic.convert("RGB").save(root/("actor_"+path.stem+".png"))
        if not frames or "done " not in (root/"run.log").read_text():
            raise RuntimeError("failed capture "+root.name)
    if len(server.finished)<len(cases):raise RuntimeError("incomplete capture")

if __name__=="__main__":
    from action_matrix_test import MODES
    parser=argparse.ArgumentParser()
    parser.add_argument("output")
    parser.add_argument("heroes",help="Hero indices, for example 012345")
    parser.add_argument("modes",nargs="+",choices=MODES+("boss",))
    parser.add_argument("--power",type=int,choices=(1,2,3),default=1,help="Starting flag or pipe pState")
    args=parser.parse_args()
    capture(WORK/args.output,[(int(i),mode) for i in args.heroes for mode in args.modes],power=args.power)
