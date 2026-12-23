"""Bake the display list and original art. FFDec 26.6 XML and exports; see README."""
from translate import here, work, files, scripts, q
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
from io import BytesIO
from xml.etree import ElementTree as ET
import re, struct, subprocess, collections, resvg_py

# Low-density HUD name/portrait shapes re-exported at zoom 95 in work/hi95.
hud_hires=set(map(int,(
    '52,442,443,444,445,446,447,448,449,450,451,452,453,454,455,456,457,458,459,460,461,462,463,464,465,466,467,468,469,470,471,472,473,474,475,476,477,478,479,480,481,482,483,484,485,486,487,488,489,490,491,492,493,494,495,496,497,498,500,502,504,506,507,508,509,510,511,512,513,514,515,517,518,519,520,521,522,523,524,525,526,527,528,623,690,691,1358,1360,1361,1364,1365,1366,1368,1370,1372,1374,1376,1378,1380,1382,1753,1755,1756,1757,1758,1759,1760,1761,1762,1763,1765,1766,1767,1768,1769,1770,1771,1772,1773,1774,1775,1776,1777,1778,1780,1781,1782,1783,1784,1785,1786,1787,1788,1789,1790,1791,1792,1793,1794,1795,1796,1797,1798,1799,1800,1801,1802,1803,1804,1805,1806,1807,1808,1809,1810,1811,1812,1814,1836,1838'
).split(',')))

out=here/'assets'
(out/'audio').mkdir(parents=True,exist_ok=True)
tags=ET.parse(work/'hit.xml').getroot().find('tags')
ids={}
for i,p in enumerate(files,1):
    s=re.sub(r'DefineSprite_(\d+)_\w+/',r'DefineSprite_\1/',p.relative_to(scripts).as_posix())
    ids[s]=i
used=set()
def action(path):
    n=ids.get(path+'.as',0)
    if n: used.add(n)
    return n

def transform(node):
    m=node.find('matrix')
    if m is None: m=node.find('placeMatrix')
    c=node.find('colorTransform')
    a=[]
    if m is not None:
        a=[m.get(k,'1' if k.startswith('scale') else '0') for k in ('scaleX','rotateSkew0','rotateSkew1','scaleY')]
        a.extend(float(m.get('translate'+k))/20 for k in 'XY')
    b=[]
    if c is not None:
        for op,d in [('MultTerm',256),('AddTerm',0)]:
            b.extend(c.get(k+op,d) for k in ('red','green','blue','alpha'))
    return [int(bool(a)),*a,int(bool(b)),*b]

def encode(src,dest):
    subprocess.run(['ffmpeg','-nostdin','-v','error','-y','-i',src,'-c:a','libopus','-b:a','24k','-vbr','off',out/'audio'/f'{dest}.opus'],check=True)

def line(*args): print(*args,file=scene)
def timeline(id,count,tags):
    line('sprite',id,count)
    frame=1; num=0; stream=bytearray(); active={}
    for t in tags:
        k=t.get('type'); depth=t.get('depth'); cid=t.get('characterId','0')
        base=(f'DefineSprite_{id}/' if id else '')+f'frame_{frame}/'
        if k=='ShowFrameTag': frame+=1;num=0
        elif k=='FrameLabelTag': line('label',frame,q(t.get('name').lower()))
        elif k=='DoActionTag':
            num+=1
            n=action(base+'DoAction'+('' if num==1 else '_'+str(num)))
            assert n,base
            line('action',frame,n)
        elif k=='PlaceObject2Tag':
            path=base+f'PlaceObject2_{cid}_{depth}/CLIPACTIONRECORD onClipEvent'
            enter=action(path+'(enterFrame)'); load=action(path+'(load)')
            if cid!='0': active[depth]=int(cid)
            if active[depth] in morph: morph[active[depth]].add(int(t.get('ratio',0)))
            line('place',frame,depth,cid,int(t.get('placeFlagMove')=='true'),t.get('clipDepth',0),t.get('ratio',-1),enter,load,q(t.get('name','').lower()),*transform(t))
        elif k=='RemoveObject2Tag': line('remove',frame,depth)
        elif k=='StartSoundTag':
            c=t.find('soundInfo'); env=c.find('.//item')
            left,right=(int(env.get(k)) for k in ('leftLevel','rightLevel')) if env is not None else (32768,32768)
            args=frame,t.get('soundId'),c.get('loopCount',1),c.get('outPoint',0),left
            if left==right: line('play',*args)
            else: line('stereo',*args,right)
        elif k=='SoundStreamBlockTag':
            if not stream: line('stream',frame,id+3000)
            stream.extend(bytes.fromhex(t.get('streamSoundData'))[4:])
    assert frame==count+1
    if stream:
        mp3=work/f'{id}.mp3';mp3.write_bytes(stream);encode(mp3,id+3000)

morph={int(t.get('characterId')):{0} for t in tags if t.get('type')=='DefineMorphShapeTag'}
with (out/'scene.txt').open('w',encoding='utf8',newline='\n') as scene:
    timeline(0,6,tags)
    for t in tags:
        k=t.get('type')
        if k=='DefineSpriteTag': timeline(int(t.get('spriteId')),int(t.get('frameCount')),t.find('subTags'))
        if k=='ExportAssetsTag':
            for i,name in zip(t[0],t[1]):line('link',i.text,q(name.text.lower()))
        if k=='DefineButton2Tag':
            id=t.get('buttonId');prefix=f'DefineButton2_{id}/BUTTONCONDACTION on'
            line('button',id,*(action(prefix+'('+e+')') for e in ('press','rollOver','rollOut')))
            for c in t.find('characters'):
                line('state',c.get('characterId'),*(int(c.get('buttonState'+s)=='true') for s in ('Up','Over','Down','HitTest')),*transform(c))
        if k=='DefineEditTextTag':
            line('field',t.get('characterID'),q(t.get('variableName').lower()),*(int(t[0].get(i))/20 for i in ('Xmin','Ymin','Xmax','Ymax')))
assert len(used)==len(files),[f for i,f in enumerate(files,1) if i not in used]

def save(id,ratio,x,y,w,h,scale,data):
    art.write(struct.pack('<ii5fI',id,ratio,x,y,w,h,scale,len(data)))
    art.write(data)

def tween(svg,t):
    # FFDec SVG animation paths use matching source/destination control points.
    num=r'-?\d+(?:\.\d+)?(?:[eE][+-]?\d+)?'
    for node in svg.iter():
        for a in list(node):
            if not a.tag.endswith('}animate'):continue
            name=a.get('attributeName');v,w=a.get('values').split(';')[:2]
            if v!=w and v.startswith('#'):
                v='#'+''.join('%02x'%round(x*(1-t)+y*t) for x,y in zip(bytes.fromhex(v[1:]),bytes.fromhex(w[1:])))
            elif v!=w:
                end=iter(re.findall(num,w))
                v=re.sub(num,lambda m:str(float(m[0])*(1-t)+float(next(end))*t),v)
            node.set(name,v);node.remove(a)

with (out/'art.bin').open('wb') as art:
    pngs={int(p.stem.split('_')[0]):p for p in (work/'hi/shapes').glob('*.png') if p.stem.split('_')[0].isdigit()}
    hi95={int(p.stem.split('_')[0]):p for p in (work/'hi95/shapes').glob('*.png') if p.stem.split('_')[0].isdigit()}
    for t in tags:
        k=t.get('type')
        if k.startswith('DefineShape') or k=='DefineTextTag':
            id=int(t.get('shapeId') or t.get('characterID'))
            x,y,r,b=(int(t[0].get(i))/20 for i in ('Xmin','Ymin','Xmax','Ymax'))
            scale=21
            if k=='DefineTextTag': data=resvg_py.svg_to_bytes(svg_path=str(work/f'svg/texts/{id}.svg'),zoom=21)
            elif id in hud_hires and id in hi95: data=hi95[id].read_bytes(); scale=95
            else: data=pngs[id].read_bytes()
            save(id,0,x,y,r-x,b-y,scale,data)
    for id,ratios in morph.items():
        for ratio in sorted(ratios):
            s=ET.parse(work/f'svg/morphshapes/{id}.svg').getroot()
            x,y=map(float,s[0].get('transform')[:-1].split(',')[-2:]);w,h=[float(s.get(i)[:-2]) for i in ('width','height')]
            tween(s,ratio/65535)
            data=resvg_py.svg_to_bytes(svg_string=ET.tostring(s,encoding='unicode'),zoom=21)
            save(id,ratio,-x,-y,w,h,21,data)
    # SWF declares device fonts without outlines. Use installed bold Arial for the digit fields.
    # Samples at 12x logical resolution so the 4K renderer has source pixels to spare.
    for id,size,color in [(1616,51,'red'),(1751,20,'yellow')]:
        k=12
        font=ImageFont.truetype('arialbd.ttf',size*k)
        for d in range(10):
            w=round(font.getlength(str(d)));im=Image.new('RGBA',(w,size*3*k//2));ImageDraw.Draw(im).text((0,0),str(d),fill=color,font=font)
            buf=BytesIO();im.save(buf,format='PNG');save(5000+id,d,0,0,w/k,size*1.5,k,buf.getvalue())
for src in sorted((work/'sounds').glob('*')):
    id=int(src.stem.split('_')[0]);
    if id>0: encode(src,id)
print(len(used),'actions;',len(pngs),'shapes;',sum(map(len,morph.values())),'morph frames;',len(list((out/'audio').glob('*.opus'))),'sounds')
