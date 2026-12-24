"""Strip overlay PlaceObject tags from a DefineSprite to get clean unit artwork."""
import struct, zlib, sys

def read_rect(data,pos):
    nb=data[pos]>>3
    n=(5+nb*4+7)//8
    return pos+n

def iter_tags(data,pos,end):
    while pos<end:
        start=pos
        v=struct.unpack_from('<H',data,pos)[0]; pos+=2
        code=v>>6; ln=v&0x3f
        if ln==0x3f:
            ln=struct.unpack_from('<I',data,pos)[0]; pos+=4
        body_start=pos; pos+=ln
        yield code,v,body_start,pos

def parse_header(raw):
    data=zlib.decompress(raw[8:]) if raw[:3]==b'CWS' else raw[8:]
    pos=read_rect(data,0)
    pos+=4
    return data,pos

def main():
    src,dst,sid_s,keep_s=sys.argv[1:5]
    sid=int(sid_s); keep=set(int(x) for x in keep_s.split(','))
    raw=open(src,'rb').read()
    data,pos0=parse_header(raw)
    out=bytearray(data)
    for code,v,bs,be in iter_tags(data,pos0,len(data)):
        if code!=39: continue
        spid,_=struct.unpack_from('<HH',data,bs,)
        if spid!=sid: continue
        # nested tags: body starts bs+4
        for c2,v2,b2,e2 in list(iter_tags(data,bs+4,be)):
            if c2 in (2,70,26):
                depth=struct.unpack_from('<H',data,b2)[0]
                if depth not in keep:
                    struct.pack_into('<H',out,b2-2,(1023<<6)|(v2&0x3f))
                    if (v2&0x3f)==0x3f:
                        pass
        break
    body=bytes(out)
    newraw=b'FWS'+raw[3:4]+struct.pack('<I',len(body)+8)+body
    open(dst,'wb').write(newraw)
    print('written',dst,len(newraw))

main()
