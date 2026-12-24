import struct, sys, os
sys.path.insert(0, os.path.dirname(__file__))
from swf_sprite_tags import load_body, read_rect, iter_tags

class BR:
    def __init__(self,d,bit=0): self.d=d; self.b=bit*8
    def u(self,n):
        v=0
        for _ in range(n):
            v=(v<<1)|((self.d[self.b//8]>>(7-self.b%8))&1); self.b+=1
        return v
    def s(self,n):
        v=self.u(n)
        if n and (v&(1<<(n-1))): v-=1<<n
        return v

def read_matrix_exact(d,bit):
    br=BR(d,bit//8); br.b=bit
    sx=sy=1.0; rot0=rot1=0.0
    if br.u(1):
        n=br.u(5); sx=br.s(n)/65536.0; sy=br.s(n)/65536.0
    if br.u(1):
        n=br.u(5); rot0=br.s(n)/65536.0; rot1=br.s(n)/65536.0
    n=br.u(5); tx=br.s(n)/20.0; ty=br.s(n)/20.0
    return (round(sx,4),round(sy,4),round(rot0,4),round(rot1,4),round(tx,2),round(ty,2)), br.b

def read_cxform_exact(d,bit):
    br=BR(d); br.b=bit; add=br.u(1); mult=br.u(1); n=br.u(4)
    vals=[]
    if mult: vals += [('m',br.u(n)) for _ in range(4)]
    if add: vals += [('a',br.s(n)) for _ in range(4)]
    return vals, br.b

def read_string_bits(d,bit):
    br=BR(d); br.b=bit; out=bytearray()
    while True:
        c=br.u(8); out.append(c)
        if c==0: break
    return out[:-1].decode('utf-8','replace'), br.b

def dump_sprite(d,sid,verbose=True):
    p=13
    for code,body,_,_ in iter_tags(d,p,len(d)):
        if code==39 and struct.unpack_from('<H',body,0)[0]==sid:
            return dump_body(sid,body[4:],verbose)
        if code==0: break
    raise KeyError(sid)

def dump_body(sid,body,verbose=True,collect=None):
    frame=0; depth={}; ev=[]; lastframe=0
    for code,b,off,ln in iter_tags(body,0,len(body)):
        if code==0: break
        if code==1:
            if verbose:
                for dp,(cid,nm,mat,cx) in sorted(depth.items()): print(f'  f{frame+1} d{dp} cid={cid} nm={nm} mat={mat}')
            frame+=1; continue
        if code==43:
            nm=b.split(b'\0')[0].decode('utf-8','replace'); ev.append(('label',frame,nm)); continue
        if code==12:
            ev.append(('action',frame,len(b),b[:24].hex())); continue
        if code in (26,70):
            if code==26:
                flags=b[0]; dp=struct.unpack_from('<H',b,1)[0]; bit=24
            else:
                flags=b[0]; dp=struct.unpack_from('<H',b,2)[0]; bit=32
            cid=None; mat=None; cx=None; nm=None; ratio=None
            if flags&2: cid=struct.unpack_from('<H',b,bit//8)[0]; bit+=16
            if flags&4: mat,bit=read_matrix_exact(b,bit)
            if flags&8: cx,bit=read_cxform_exact(b,bit)
            if flags&0x10: ratio=struct.unpack_from('<H',b,bit//8)[0]; bit+=16
            if flags&0x20:
                bit=(bit+7)//8*8
                nm,bit=read_string_bits(b,bit)
            if cid is not None: depth[dp]=[cid,nm,mat,cx]
            elif dp in depth:
                if mat is not None: depth[dp][2]=mat
                if nm is not None: depth[dp][1]=nm
                if cx is not None: depth[dp][3]=cx
            if verbose: print(f'  f{frame+1} PLACE d{dp} cid={cid} nm={nm} mat={mat} cx={cx} flags={hex(flags)}')
        elif code==28:
            dp=struct.unpack_from('<H',b,0)[0]
            if verbose: print(f'  f{frame+1} REMOVE d{dp}')
            depth.pop(dp,None)
    if collect is not None:
        collect.append({'sid':sid,'frames':frame,'events':ev,'final_depth':{k:v for k,v in depth.items()}})
    else:
        print('sprite',sid,'frames',frame,'events:')
        for e in ev: print(' ',e)
    return frame,ev

if __name__=='__main__':
    swf=sys.argv[1]; d=load_body(swf)
    for a in sys.argv[2:]:
        sid=int(a); print('================ SPRITE',sid)
        dump_sprite(d,sid,True)
