"""Independent, left-facing exhaust sprites and optional ship fitting previews."""
import argparse
import json
from math import tau, pi
from pathlib import Path

import numpy as np
from numpy import exp, sin, cos
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent
OUT = ROOT / 'renders' / 'exhaust'
W, H = 384, 160
PIVOT = (360, 80)
COUNT = 24
MS = 40
STYLES = ['K-exhaust', 'I-afterfire', 'H-burble', 'J-wideopen']
# Positions are in the untrimmed 704x368 ship frame, measured from its top left.
MOUNTS = {'07': [(22,184,1.,0)], '14': [(24,147,.75,0),(24,221,.75,5)]}
Y, X = np.mgrid[:H,:W].astype('f') + .5
X = PIVOT[0] - X
Y -= PIVOT[1]
U = np.maximum(0,X)


def sat(v):
    return np.clip(v,0,1)


def bell(v):
    return exp(-v*v)


def smooth(v):
    a = sat(v)
    return a*a*(3-2*a)


def plume(style, frame):
    t = tau * frame / COUNT
    light = np.zeros((H,W,3),dtype='f')
    def add(power, rgb):
        light[:] += power[...,None] * np.array(rgb,dtype='f')

    def streaks(n,length,spread,color,seed):
        rng = np.random.default_rng(seed)
        for i in range(n):
            life = (frame/COUNT * (1+i%2) + rng.random()) % 1
            direction = (-1 if i%2 else 1) * rng.uniform(.34,1)
            x = length * (.1 + life*.9) * rng.uniform(.65,1)
            y = direction * (14+life*spread) + 4*sin(t+i)
            dx,dy = rng.uniform(3,15),rng.uniform(.44,1.48)
            dot = bell((X-x)/dx) * bell((Y-y-(X-x)*direction*.09)/dy)
            add(dot * (sin(life*np.pi)**1.3)*rng.uniform(.62,2.2),color)

    pulse = 1+.045*sin(3*t)+.035*cos(5*t)
    if style == 'A-ion':
        # Converging blue jet with a train of travelling compression cells.
        d = U/(211*pulse)
        wave = .112*U - 4*t
        y = Y - d*(1.7*sin(3*t-.06*U)+1.2*cos(4*t-.12*U))
        taper = sat(1-d)**.64
        r = 1+(21+4*cos(wave)*smooth(U/48))*taper
        add(bell(y/(31+9*taper))*bell(U/134)*.68,(.013,.23,1))
        add(smooth((r-abs(y))/4+.42)*taper*1.55,(.01,.57,1))
        add(bell((abs(y)-r)/1.55)*taper*1.7,(.09,.74,1))
        add(bell(y/(1+r*.55))*taper*2.7,(.32,.95,1))
        diamond = np.abs((wave/tau+.5)%1-.5)*2+abs(y)/(r*.78+.1)
        add(smooth((1.04-diamond)*5)*taper*2.5,(.75,1,1))
        add(bell(y/5)*bell(U/85)*2.7,(.94,1,1))
        streaks(14,240,14,(.12,.73,1),5)
        hue = (.03,.62,1)
    elif style == 'B-flare':
        # Break the flame front into independently curling tongues, entraining sparks.
        d = U/243
        swirl = 3*sin(.063*U-3*t+.15*Y)+2*sin(.13*U-5*t-.24*Y)
        v = Y - swirl*smooth(U/65) - 4*d*sin(2*t-.031*U)
        field = .48*sin(.047*U-2*t+.16*v)+.24*sin(.136*U-5*t-.3*v)
        field += .18*sin(.195*U-7*t+.47*v)+.1*cos(.29*U-8*t-.88*v)
        edge = 1-d+.32*field*smooth(U/56)-abs(v)/(23+18*smooth(U/55))
        add(bell(Y/45)*bell(U/162)*.66,(1,.07,.008))
        add(smooth((edge+.12)*4)*1.9*sat(1.25-d),(1,.066,.006))
        add(smooth((edge-.045)*6)*1.9,(1,.273,.012))
        add(smooth((edge-.26)*6)*2.3,(1,.64,.055))
        add(smooth((edge-.52)*7)*3.2,(1,.95,.54))
        for s in (-1,1):
            tongue = v-s*(17+sin(.07*U-3*t+s)*6+7*field)
            add(bell(tongue/(1+3*sat(1-d)))*smooth((.86-d+.17*field)*4), (1,.32,.013))
        streaks(36,305,42,(1,.31,.018),17)
        hue = (1,.26,.015)
    elif style == 'C-helix':
        # Two phase-opposed plasma strands wind around a needle of white light.
        d = U/(265*pulse)
        envelope = sat(1-d)**.61
        add(bell(Y/38)*bell(U/192)*.64,(.53,.025,1))
        add(bell(Y/(1+13*envelope))*envelope*1.45,(.38,.16,1))
        add(bell(Y/(1+5*envelope))*envelope*3,(.68,.85,1))
        for s,color in [(-1,(1,.075,.67)),(1,(.14,.46,1))]:
            phase = .064*U-3*t+.000063*U*U
            z = s*cos(phase)
            center = s*(16+15*smooth(U/56))*envelope*sin(phase)
            shade = (.72+.28*z)*envelope
            add(bell((Y-center)/10)*shade*1.48,color)
            add(bell((Y-center)/(1+3*envelope))*shade*3,color)
            add(bell((Y-center)/1.3)*shade*2,(.94,.68,1))
            add(bell((Y-1.28*center)/1.1)*shade*1.7,color)
        streaks(19,284,30,(.68,.32,1),9)
        hue = (.55,.18,1)
    elif style == 'D-boost':
        # Long booster lance with expanding, fading shock rings.
        d = U/(314*(1+.04*sin(2*t)))
        taper = sat(1-d)
        y = Y - .88*sin(.117*U-5*t)*d
        w = (19*exp(-U/72)+6*taper)*(1+.08*sin(.13*U-4*t))+.7
        add(bell(y/36)*bell(U/205)*.38,(.01,.94,.69))
        add(bell(y/(w*1.5))*taper*2.3,(.005,1,.63))
        add(bell(y/(w*.78))*taper**.53*3.2,(.56,1,.81))
        add(bell(y/1.38)*taper**.3*3,(.87,1,1))
        for i in range(4):
            life = (i/4 + frame/COUNT) % 1
            cx = 11+life*255
            r = 17+life*36
            ring = np.sqrt(((X-cx)/.39)**2+Y*Y)
            glow = smooth(life*16)*(1-life)**1.52*(1+.4*sin(t*4+life*6))
            add((bell((ring-r)/6)*.58+bell((ring-r)/1.85)*2.5)*glow,(.12,1,.73))
        streaks(22,336,30,(.13,1,.78),32)
        hue = (.013,1,.66)
    elif style == 'E-rocket':
        # A broad rocket exhaust: white-hot throat, yellow core, orange outer
        # plume, and soft shock diamonds that deform with the turbulent wake.
        d = U/(326*pulse)
        wobble = 3.6*sin(.036*U-2.4*t) + 2.1*sin(.089*U-4.1*t+.6)
        center = wobble*smooth(U/40)
        flare = (31 + 52*smooth(U/38) + 17*sin(.031*U-2*t)**2)
        outer = flare*(.84+.16*sin(.055*U-3*t))
        v = Y-center
        add(bell(v/(outer*1.24))*smooth((1.05-d)*1.8)*1.35,(.98,.035,.003))
        add(bell(v/outer)*smooth((1.08-d)*2.4)*2.2,(1,.14,.004))
        add(bell(v/(outer*.66))*smooth((1.1-d)*2.7)*2.8,(1,.47,.015))
        add(bell(v/(outer*.34))*smooth((1.1-d)*3.5)*4.5,(1,.9,.31))
        add(bell(v/(outer*.14))*smooth((1.1-d)*4.2)*6.2,(1,1,.86))
        # Shock diamonds are integrated into the plume instead of drawn as
        # perfect rings, so they read as pressure cells in hot gas.
        cell = 1.5 + 3.8*smooth(U/34)
        phase = (U/30 - .75*t) * tau
        diamond = abs(v)/(cell + 7*smooth(U/70)) + abs(sin(phase))
        add(smooth((1.12-d)*2.5)*bell((diamond-1.08)/.11)*1.3,(1,.71,.09))
        add(smooth((1.12-d)*2.2)*bell((diamond-.76)/.12)*1.35,(1,.94,.5))
        streaks(46,350,70,(1,.26,.012),41)
        hue = (1,.26,.008)
    elif style == 'F-torch':
        # A flamethrower plume: several thick, independently curling tongues
        # with a dirty red-orange envelope and a yellow-white base.
        d = U/315
        broad = 48 + 34*smooth(U/42)
        field = (sin(.047*U-2.1*t+.12*Y) + .55*sin(.111*U-4.7*t-.18*Y)
                 + .27*cos(.2*U-6.2*t+.3*Y))
        center = 4*field*smooth(U/42)
        v = Y-center
        add(bell(v/(broad*1.34))*smooth((1.12-d)*1.7)*1.7,(.72,.012,.001))
        add(bell(v/broad)*smooth((1.12-d)*2.1)*2.6,(1,.045,.002))
        add(bell(v/(broad*.68))*smooth((1.12-d)*2.8)*3.6,(1,.2,.006))
        add(bell(v/(broad*.35))*smooth((1.12-d)*3.5)*4.8,(1,.67,.045))
        add(bell(v/(broad*.12))*smooth((1.12-d)*4)*6,(1,.96,.57))
        for i in range(9):
            sign = -1 if i%2 else 1
            phase = t*(1.5+i*.19)+i*1.71
            tongue = sign*(24+i*2.9) + 18*sin(.032*U-phase) + 11*sin(.083*U+phase*.7)
            tongue *= smooth((U-18)/54) * (1-.18*d)
            width = 7.5 + 12*smooth(U/70) + 3*sin(.06*U+phase)
            add(bell((Y-tongue)/width)*smooth((1.12-d)*2.1)*(1+.1*i),(1,.12+.03*i,.003))
            add(bell((Y-tongue)/(width*.42))*smooth((1.12-d)*2.7)*(1.1+.08*i),(1,.46+.025*i,.01))
        streaks(78,350,88,(1,.19,.006),73)
        hue = (1,.17,.006)
    elif style == 'K-exhaust':
        # Street-exhaust version: a short, heavy blast made from several
        # overlapping fireballs. The silhouette breaks up quickly instead of
        # becoming a rectangular torch or a laser-like ribbon.
        beat = .5 + .5*sin(3*t + .8*sin(2*t))
        d = U/(145 + 24*beat)
        gate = smooth((1.12-d)*3.1) * (.54 + .46*beat) * exp(-U/180)
        field = (sin(.067*U-3.7*t+.09*Y) + .55*sin(.17*U-6*t-.16*Y)
                 + .24*cos(.31*U-8.5*t+.38*Y))
        center = 3.8*field*smooth(U/22)
        width = (12 + 31*smooth(U/19) + 8*beat) * exp(-U/175) + 2.8
        v = Y-center
        add(bell(v/(width*1.5))*gate*1.3,(.65,.008,.001))
        add(bell(v/(width*1.02))*gate*2.2,(1,.035,.001))
        add(bell(v/(width*.58))*gate*3.4,(1,.22,.004))
        add(bell(v/(width*.25))*gate*5.1,(1,.72,.08))
        add(bell(v/(width*.095))*gate*7.1,(1,1,.76))
        add(bell(v/4.8)*bell(U/30)*(1.4+3.2*beat),(.35,.76,1))
        add(bell(v/2.1)*bell(U/18)*(1.4+5.2*beat),(1,1,1))
        # Separate blobs break the edge into chunky tongues and an occasional
        # backfire pop, with no fixed ring or repeated geometric pattern.
        for i in range(15):
            life=(frame/COUNT*1.45+i*.137+sin(t+i)*.025)%1
            cx=9+life*(120+18*sin(i*2.7))
            cy=(i%5-2)*(7+10*life)+9*sin(t*1.4+i*1.9)
            radius=(4.5+11*life)*(1+.22*sin(t+i))
            blob=bell((X-cx)/radius)*bell((Y-cy)/(radius*.62))
            add(blob*(1-life)**1.55*(1.2+1.8*beat),(1,.075+.025*i,.002))
            add(blob*(1-life)**1.7*(1.2+2*beat),(1,.48+.025*i,.025))
        for i in range(26):
            life=(frame/COUNT*1.8+i*.213)%1
            cx=10+life*128
            cy=(i%7-3)*(7+life*16)+4*sin(t+i)
            add(bell((X-cx)/2.7)*bell((Y-cy)/1.15)*(1-life)**1.8,(1,.3,.012))
        hue = (1,.15,.004)
    elif style == 'H-burble':
        # High-end sports-car overrun: a short, fat pulse with a white-blue
        # throat, orange shell and a soft pressure thump at the tail.
        beat = .5 + .5*sin(4*t + .65*sin(2*t))
        d = U/(184 + 23*beat)
        wobble = 2.8*sin(.072*U-4.4*t) + 1.5*sin(.19*U-7*t)
        v = Y-wobble*smooth(U/26)
        width = 25 + 23*smooth(U/30) + 7*beat
        gate = smooth((1.08-d)*3.2) * (.58+.42*beat)
        add(bell(v/(width*1.42))*gate*1.4,(.74,.012,.001))
        add(bell(v/width)*gate*2.5,(1,.055,.002))
        add(bell(v/(width*.58))*gate*3.8,(1,.32,.009))
        add(bell(v/(width*.25))*gate*5.8,(1,.79,.16))
        add(bell(v/(width*.095))*gate*7.2,(1,1,.82))
        # A dense blue-white shock at the mouth gives the expensive exhaust
        # a hard mechanical kick instead of a soft torch silhouette.
        add(bell(v/5.4)*bell(U/40)*(.8+2.5*beat),(.46,.82,1))
        add(bell(v/2.2)*bell(U/24)*(1+4*beat),(1,1,1))
        for i in range(13):
            life = (frame/COUNT*1.8 + i*.173) % 1
            cx = 10 + life*190
            cy = (i%3-1)*(9+10*life) + 3*sin(t+i)
            spark = bell((X-cx)/3.8)*bell((Y-cy)/1.45)*(1-life)**1.6
            add(spark*2.4,(1,.34,.02))
        hue = (1,.18,.006)
    elif style == 'I-afterfire':
        # Lift-off between shifts: the plume briefly disappears, then spits
        # separate tongues and a fat backfire ball from the tail pipe.
        beat = .5 + .5*sin(3*t-1.0)
        d = U/(205+20*beat)
        center = 4*sin(.08*U-4*t)*smooth(U/24)
        v = Y-center
        gate = smooth((1.06-d)*2.7) * (.18 + .82*smooth((beat-.16)*2.1))
        width = 20+24*smooth(U/33)
        add(bell(v/(width*1.4))*gate*1.25,(.65,.008,.001))
        add(bell(v/width)*gate*2.2,(1,.045,.002))
        add(bell(v/(width*.48))*gate*3.5,(1,.28,.006))
        add(bell(v/(width*.16))*gate*5.2,(1,.88,.24))
        add(bell(v/3.5)*gate*4,(1,1,.9))
        # Uneven afterfire puffs separate from the core, as on a tuned exhaust.
        for i in range(5):
            life = (frame/COUNT + i*.23 + .11*sin(t+i)) % 1
            cx = 42 + life*(128+i*13)
            cy = (-1 if i%2 else 1)*(17+i*4)*sin(life*pi)
            radius = 5 + 12*life
            puff = bell((X-cx)/radius)*bell((Y-cy)/(radius*.72))
            add(puff*(1-life)**1.65*2.8,(1,.09+.035*i,.002))
            add(puff*(1-life)**1.7*2,(1,.54+.05*i,.04))
        for i in range(21):
            life=(frame/COUNT*1.35+i*.27)%1
            cx=18+life*205
            cy=(i%5-2)*(12+life*23)
            add(bell((X-cx)/2.8)*bell((Y-cy)/1.05)*(1-life)**2,(1,.38,.015))
        hue = (1,.16,.004)
    elif style == 'J-wideopen':
        # Full-throttle race plume: very short compared with a rocket, but
        # aggressively wide at the nozzle and split into dirty flame lobes.
        d = U/238
        field = (sin(.05*U-3*t+.13*Y)+.46*sin(.14*U-6*t-.23*Y)
                 +.22*cos(.27*U-8*t+.4*Y))
        v = Y-4*field*smooth(U/34)
        width = 37+32*smooth(U/36)+8*field
        gate=smooth((1.08-d)*2.4)
        add(bell(v/(width*1.3))*gate*1.5,(.77,.01,.001))
        add(bell(v/width)*gate*2.8,(1,.055,.001))
        add(bell(v/(width*.6))*gate*4,(1,.29,.005))
        add(bell(v/(width*.29))*gate*5.5,(1,.78,.17))
        add(bell(v/(width*.11))*gate*6.8,(1,1,.78))
        # Three irregular exhaust lobes keep the silhouette broad and violent.
        for q in (-1,0,1):
            tongue=q*(18+13*smooth(U/36))+11*sin(.055*U-4.1*t+q*1.8)
            tongue*=smooth((U-10)/24)
            tw=8+13*smooth(U/45)
            add(bell((Y-tongue)/tw)*gate*(1.4+.4*abs(q)),(1,.12,.003))
            add(bell((Y-tongue)/(tw*.38))*gate*2,(1,.58,.035))
        for i in range(34):
            life=(frame/COUNT*1.1+i*.191)%1
            cx=8+life*245
            cy=(i%7-3)*9+12*sin(t+i*.7)
            add(bell((X-cx)/3.1)*bell((Y-cy)/1.2)*(1-life)**1.45,(1,.27,.01))
        hue = (1,.19,.005)
    elif style == 'G-heavy':
        # Heavy hybrid: rocket brightness at the base with a wide, dirty
        # flamethrower wake. Intended for the larger twin-nozzle miner.
        d = U/338
        wobble = 4*sin(.031*U-2.2*t)+3*sin(.071*U-4.8*t)
        v = Y-wobble*smooth(U/50)
        width = 42+48*smooth(U/48)+14*sin(.04*U-2*t)**2
        add(bell(v/(width*1.35))*smooth((1.1-d)*1.5)*1.65,(.86,.018,.001))
        add(bell(v/width)*smooth((1.1-d)*2.2)*2.8,(1,.09,.002))
        add(bell(v/(width*.56))*smooth((1.1-d)*2.8)*4,(1,.37,.012))
        add(bell(v/(width*.22))*smooth((1.1-d)*3.4)*5.7,(1,.88,.25))
        add(bell(v/(width*.075))*smooth((1.1-d)*4)*6.5,(1,1,.82))
        for q in (-1,1):
            edge = q*(38+32*smooth(U/65)+12*sin(.05*U-3*t+q))
            add(bell((Y-edge)/(5+9*smooth(U/65)))*smooth((1.08-d)*2.5)*1.5,(1,.12,.004))
        cell = abs(sin(U*.082-2.5*t))
        add(bell((abs(v)/(width*.62)-cell*1.35)/.12)*smooth((1.08-d)*2.5)*1.1,(1,.68,.08))
        streaks(72,355,90,(1,.25,.01),107)
        hue = (1,.22,.006)

    # Keep the hot base in the throat. The softer glow can spill onto its rim.
    light *= (smooth((X+6)/7)*smooth((X+30-abs(Y)*.44)/17))[...,None]
    add(bell(X/10)*bell(Y/23)*3,hue)
    add(bell(X/6)*bell(Y/17)*3,(1,.97,.86))
    rgb = (1-exp(-light))* (smooth((X+24)/12)*smooth((360-X)/24)*smooth((80-abs(Y))/10))[...,None]
    alpha = rgb.max(axis=-1,keepdims=True)
    straight = rgb/np.maximum(alpha,1/255)
    return Image.fromarray((np.concatenate((straight,alpha),axis=-1)*255+.5).astype('uint8'))


def render_fx():
    OUT.mkdir(parents=True,exist_ok=True)
    for style in STYLES:
        sheet = Image.new('RGBA',(4*W,6*H))
        for i in range(COUNT):
            sheet.paste(plume(style,i),(i%4*W,i//4*H))
        sheet.save(OUT/(style+'.png'))
    data = dict(frameSize=[W,H], pivot=PIVOT, columns=4, rows=6, frameMs=MS,
                files=[s+'.png' for s in STYLES], mountFields=['x','y','scale','phaseFrames'],
                shipSize=[704,368], mounts=MOUNTS)
    (OUT/'mounts.json').write_text(json.dumps(data,indent=2)+'\n')


def gif(frames,name):
    palette = frames[0].quantize(256)
    images = [frame.quantize(palette=palette,dither=Image.Dither.NONE) for frame in frames]
    images[0].save(OUT/(name+'.gif'),save_all=True,append_images=images[1:],
                   duration=MS,loop=0,disposal=1,optimize=False)


def tile(sheet,i,w,h):
    x,y = i%4*w,i//4*h
    return sheet.crop((x,y,x+w,y+h))


def preview():
    ships = {n:Image.open(ROOT/'renders'/f'miner{n}-blender.png') for n in MOUNTS}
    fx = [Image.open(OUT/(style+'.png')) for style in STYLES]
    font = ImageFont.truetype('C:/Windows/Fonts/msyhbd.ttc',18)
    labels = ['K   跑车排气','I   换挡爆燃','H   低沉回火','J   全油门']
    colors = ['#ffce66','#ff7958','#ffad58','#ff9a4a']
    boards = []
    singles = [[] for _ in STYLES]
    for frame in range(COUNT):
        board = Image.new('RGB',(1120,4*228),'#060b19')
        draw = ImageDraw.Draw(board)
        for j,sheet in enumerate(fx):
            row = Image.new('RGB',(1080,736),'#060b19')
            for h,n in enumerate(ships):
                ship = tile(ships[n],frame*2%24,704,368)
                scene = Image.new('RGB',(1080,368),'#060b19')
                scene.paste(ship,(356,0),ship)
                for x,y,scale,phase in MOUNTS[n]:
                    flame = tile(sheet,(frame+phase)%COUNT,W,H)
                    if scale!=1:
                        flame = flame.resize((round(W*scale),round(H*scale)),Image.Resampling.LANCZOS)
                    pos = (356+x-round(PIVOT[0]*scale),y-round(PIVOT[1]*scale))
                    scene.paste(flame,pos,flame)
                row.paste(scene,(0,h*368))
                board.paste(scene.resize((555,189),Image.Resampling.LANCZOS),(h*560,j*228+32))
            draw.text((20,j*228+7),labels[j],fill=colors[j],font=font)
            if j:
                draw.line((20,j*228,1100,j*228),fill='#20293e')
            singles[j].append(row.resize((810,552),Image.Resampling.LANCZOS))
        boards.append(board)
    boards[0].save(OUT/'comparison.png')
    gif(boards,'comparison')
    for style,frames in zip(STYLES,singles):
        gif(frames,style)


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--preview',action='store_true',help='Also composite onto 07 and 14 for review')
    args = parser.parse_args()
    render_fx()
    if args.preview:
        preview()
