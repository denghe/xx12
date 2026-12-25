"""Generate a numbered 2-D rocket-exhaust concept board for art direction."""
from math import sin, cos, pi, tau
from pathlib import Path
import random

from PIL import Image, ImageDraw, ImageFont, ImageFilter

ROOT = Path(__file__).resolve().parent
OUT = ROOT / 'renders' / 'exhaust'
CELL_W, CELL_H = 420, 220
COLS, ROWS = 4, 4
S = 3


def font(size):
    return ImageFont.truetype('C:/Windows/Fonts/msyhbd.ttc', size*S)


def glow_layer(size, shape, color, blur, opacity=255):
    layer = Image.new('RGBA', size)
    d = ImageDraw.Draw(layer)
    shape(d, color+(opacity,))
    return layer.filter(ImageFilter.GaussianBlur(blur*S))


def flame(kind, intensity, seed):
    rng = random.Random(seed)
    w,h=CELL_W*S, CELL_H*S
    im=Image.new('RGBA',(w,h))
    base_x=360*S
    cy=112*S
    # Each cell is a side-view flame with its throat at the right.
    length=(105+intensity*27)*S
    width=(42+intensity*8)*S
    if kind==0: # compact booster
        length*=.82; width*=1.15
        palette=[(255,54,5),(255,116,5),(255,211,45),(255,250,176)]
    elif kind==1: # forked launch flame
        length*=1.1; width*=1.28
        palette=[(205,22,3),(255,64,3),(255,151,8),(255,237,87)]
    elif kind==2: # long afterburner
        length*=1.45; width*=.72
        palette=[(185,13,3),(255,45,2),(255,111,5),(255,223,78)]
    else: # massive overburn
        length*=1.3; width*=1.6
        palette=[(170,10,2),(242,37,2),(255,96,2),(255,185,18)]

    def poly(draw, points, fill): draw.polygon(points,fill=fill)
    # broad atmospheric glow; the flame is wide at the nozzle and tapers to a
    # ragged point as it travels left. The previous board accidentally used
    # the reverse taper, which produced a flat rectangular tail.
    for scale,color,alpha in [(1.55,palette[0],70),(1.25,palette[1],105),(1.0,palette[2],150)]:
        def outer(d,c,scale=scale,color=color):
            pts=[]
            for i in range(31):
                u=i/30
                x=base_x-length*u
                wob=sin(u*10+seed)*width*.12*(1-u)+sin(u*27+seed*2)*width*.04
                radius=width*scale*(.18+.82*(1-u)**.62)*(1+.12*sin(u*9+seed))
                radius*=.68+.32*sin(pi*(1-u))
                pts.append((x,cy+wob-radius))
            for i in range(30,-1,-1):
                u=i/30
                x=base_x-length*u
                wob=sin(u*10+seed)*width*.12*(1-u)+sin(u*27+seed*2)*width*.04
                radius=width*scale*(.18+.82*(1-u)**.62)*(1+.12*sin(u*9+seed))
                radius*=.68+.32*sin(pi*(1-u))
                pts.append((x,cy+wob+radius))
            d.polygon(pts,fill=color+(alpha,))
        im=Image.alpha_composite(im,glow_layer((w,h),outer,color,16 if scale>1.2 else 7))

    # opaque flame body with torn tongues
    body=Image.new('RGBA',(w,h)); d=ImageDraw.Draw(body)
    pts=[]
    for i in range(36):
        u=i/35; x=base_x-length*u
        wob=sin(u*11+seed)*width*.08*(1-u)+sin(u*33+seed)*width*.035
        r=width*(.16+.84*(1-u)**.62)*(1+.14*sin(u*13+seed))
        r*=.68+.32*sin(pi*(1-u))
        if kind==1 and i%7==0: r*=1.28
        pts.append((x,cy+wob-r))
    for i in range(35,-1,-1):
        u=i/35; x=base_x-length*u
        wob=sin(u*11+seed)*width*.08*(1-u)+sin(u*33+seed)*width*.035
        r=width*(.16+.84*(1-u)**.62)*(1+.14*sin(u*13+seed))
        r*=.68+.32*sin(pi*(1-u))
        if kind==1 and i%7==0: r*=1.28
        pts.append((x,cy+wob+r))
    d.polygon(pts,fill=palette[0]+(225,))
    # separate orange lobes make the outside read as flame instead of a solid ray
    for j in range(5 if kind!=3 else 8):
        u=(j+.35)/6
        x=base_x-length*u
        y=cy+(j%3-1)*width*.31+sin(seed+j)*width*.18
        rx=(15+intensity*5)*S*(1+.6*u)
        ry=(8+intensity*5)*S*(1+.2*u)
        d.ellipse((x-rx,y-ry,x+rx,y+ry),fill=palette[1]+(180,))
    im=Image.alpha_composite(im,body)

    # layered hot core: white near the nozzle, yellow through the flame body
    core=Image.new('RGBA',(w,h)); d=ImageDraw.Draw(core)
    core_r=width*(.21+.08*intensity/4)
    d.polygon([(base_x,cy-core_r*.62),(base_x-length*.26,cy-core_r*.78),
               (base_x-length*.65,cy-core_r*.42),(base_x-length*.94,cy-core_r*.12),
               (base_x-length,cy),(base_x-length*.94,cy+core_r*.12),
               (base_x-length*.65,cy+core_r*.42),(base_x-length*.26,cy+core_r*.78),
               (base_x,cy+core_r*.62)],fill=palette[3]+(235,))
    core=core.filter(ImageFilter.GaussianBlur(1.2*S))
    im=Image.alpha_composite(im,core)
    # random sharp tongues and sparks
    d=ImageDraw.Draw(im)
    for j in range(10+intensity*3):
        u=rng.random()*.92+.03
        x=base_x-length*u
        y=cy+(rng.random()-.5)*width*1.4*u
        tip=x-length*(.04+rng.random()*.12)
        d.polygon([(x,y-3*S),(x,y+3*S),(tip,y+rng.uniform(-8,8)*S)],fill=palette[2]+(150,))
    return im


def main():
    OUT.mkdir(parents=True,exist_ok=True)
    board=Image.new('RGB',(CELL_W*COLS,CELL_H*ROWS),'#070b15')
    labels=['短粗爆燃','分叉升空','细长加力','巨型全开']
    for row in range(ROWS):
        for col in range(COLS):
            i=row*COLS+col
            cell=Image.new('RGBA',(CELL_W*S,CELL_H*S),(7,11,21,255))
            d=ImageDraw.Draw(cell)
            # small nozzle reference at right
            d.rectangle((360*S,96*S,389*S,128*S),fill=(100,108,120,255))
            d.rectangle((359*S,101*S,364*S,123*S),fill=(245,113,30,255))
            fire=flame(row,col+1,100+i)
            cell=Image.alpha_composite(cell,fire)
            cell=cell.resize((CELL_W,CELL_H),Image.Resampling.LANCZOS)
            d=ImageDraw.Draw(cell)
            d.rectangle((12,10,164,43),fill='#111c2f')
            d.text((20,14),f'{i+1:02d}  {labels[row]}  x{col+1}',font=font(15),fill='#ffe1a0')
            board.paste(cell,(col*CELL_W,row*CELL_H))
    board.save(OUT/'rocket-exhaust-board.png')


if __name__=='__main__': main()
