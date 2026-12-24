import struct, zlib, sys, json, os
p = sys.argv[1] if len(sys.argv)>1 else r'C:\Codes\xx12\examples\stickmantd3_ds\stickmantd3.swf'
b = open(p,'rb').read()
sig = b[:3]
body = zlib.decompress(b[8:]) if sig==b'CWS' else b[8:]
pos=0
# RECT
nbits = body[0]>>3
total_bits = 5 + 4*nbits
rect_bytes = (total_bits+7)//8
pos = rect_bytes
fps_frac, fps_int = body[pos], body[pos+1]; pos+=2
fps = fps_int + fps_frac/256
frame_count = struct.unpack_from('<H', body, pos)[0]; pos+=2
print('sig',sig,'version',b[3],'uncompressed',len(b)-8+8,'fps',fps,'frames',frame_count,'rectbytes',rect_bytes)
print('rect bits', nbits)
# parse rect values
bits=''.join(f'{x:08b}' for x in body[:rect_bytes])
idx=5
vals=[]
for i in range(4):
    v=int(bits[idx:idx+nbits],2); idx+=nbits
    if v & (1<<(nbits-1)): v -= 1<<nbits
    vals.append(v)
print('rect twips', vals, 'px', [v/20 for v in vals])
tags=[]
frame=1
labels={}
actions=[]
while pos < len(body):
    off=pos
    hdr=struct.unpack_from('<H', body, pos)[0]; pos+=2
    tag=hdr>>6; ln=hdr&0x3f
    if ln==0x3f:
        ln=struct.unpack_from('<I', body, pos)[0]; pos+=4
    data=body[pos:pos+ln]; pos+=ln
    tags.append((frame,off,tag,ln,data))
    if tag==1: frame+=1
    elif tag==43:
        name=data.split(b'\0')[0].decode('utf-8','replace')
        labels[frame]=name
        print('LABEL',frame,name)
    elif tag==12:
        actions.append((frame,off,ln,data))
    elif tag==0: break
print('end pos', pos, 'frames', frame-1, 'tags', len(tags))
print('labels', labels)
for f,o,l,d in actions:
    print('ACTION frame',f,'off',hex(o),'len',l)
