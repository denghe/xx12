import struct, zlib, sys, re, json
from swf_sprite_tags import load_body, read_rect, read_matrix, read_cxform, iter_tags, BitReader
d=load_body(r'C:\Codes\xx12\examples\stickmantd3_ds\stickmantd3.swf')
_,p=read_rect(d,0); p+=4
# exports
exports={}
for code,body,_,_ in iter_tags(d,p,len(d)):
    if code==56:
        n=struct.unpack_from('<H',body,0)[0]; q=2
        for _ in range(n):
            cid=struct.unpack_from('<H',body,q)[0]; q+=2
            e=body.index(0,q); exports[cid]=body[q:e].decode('utf-8','replace'); q=e+1
    if code==0: break
frame=1; depth={}; out={}; snaps={}
for code,body,off,ln in iter_tags(d,p,len(d)):
    if code==1: snaps[frame]=dict(depth); frame+=1; continue
    if code==43:
        nm=body.split(b'\0')[0].decode('utf-8','replace'); out.setdefault(frame,[]).append(('LABEL',nm)); continue
    if code==12: out.setdefault(frame,[]).append(('ACTION',ln)); continue
    if code==26:
        flags=body[0]; dp=struct.unpack_from('<H',body,1)[0]; q=3; cid=None; mat=None; nm=None
        if flags&2: cid=struct.unpack_from('<H',body,q)[0]; q+=2
        if flags&4:
            mat,q=read_matrix(body,q)
        if flags&8:
            _,q=read_cxform(body,q)
        if flags&0x10: q+=2
        if flags&0x20:
            e=body.index(0,q); nm=body[q:e].decode('utf-8','replace'); q=e+1
        if cid is not None: depth[dp]=(cid,nm,mat)
        elif flags&1:
            if dp in depth:
                old=depth[dp]
                depth[dp]=(old[0], nm if nm is not None else old[1], mat if mat is not None else old[2])
    elif code==70:
        flags=body[0]; dp=struct.unpack_from('<H',body,2)[0]; q=4; cid=None; mat=None; nm=None
        # PlaceObject3: flags UI8, flags2 UI8, depth UI16
        if flags&2: cid=struct.unpack_from('<H',body,q)[0]; q+=2
        if flags&4:
            mat,q=read_matrix(body,q)
        if flags&8: _,q=read_cxform(body,q)
        if flags&0x10: q+=2
        if flags&0x20:
            e=body.index(0,q); nm=body[q:e].decode('utf-8','replace'); q=e+1
        if cid is not None: depth[dp]=(cid,nm,mat)
    elif code==28:
        dp=struct.unpack_from('<H',body,0)[0]; depth.pop(dp,None)
    if code==0: break
for f in range(1,11):
    print('=== FRAME',f,'===')
    for x in out.get(f,[]): print(' ',x)
    if f>=2:
        for dp,(cid,nm,mat) in sorted(snaps.get(f,{}).items()):
            print(f'  d{dp}: cid={cid} exp={exports.get(cid,"")} nm={nm} mat={mat}')
