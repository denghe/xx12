import math, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from pathlib import Path
from math import sin, cos, pi

tools=Path(__file__).resolve().parent
folder=tools/'renders'
src=Image.open(tools/'concepts'/'miners-13-18.png').crop((730,20,1434,388)).convert('RGB')
ref=np.array(src,dtype=np.float32)
S=3
W,H=704,368
X=264
Y=186
K=.30
N=24
pitch=pi/5
def clip(t): return np.clip(t,0.,1.)
def gauss(t): return np.exp(-t*t)
def vec(a): return a[...,None]
def rgb(x): return np.asarray(x,dtype='f')
def mix(a,b,t): return a+(b-a)*vec(t)
def sample(x,y):
    i=x.astype('i'); j=y.astype('i')
    return mix(mix(ref[j,i],ref[j,i+1],x-i),mix(ref[j+1,i],ref[j+1,i+1],x-i),y-j)

# Trace the fixed chassis through the outer edge of the thrust bearing.
path=[(13,150),(14,137),(18,128),(24,121),(40,121),(44,118),(64,118),(68,113),(77,112),(81,96),(65,96),(54,100),(56,95),(68,86),(73,84),(92,80),(109,65),(114,63),(191,63),(195,67),(195,70),(205,71),(215,76),(223,87),(224,90),(239,92),(243,82),(251,75),(258,73),(265,73),(271,76),(272,62),(275,52),(280,48),(293,46)]
path+=[(290+35.5*cos(t),185+139*sin(t)) for t in np.linspace(-pi/2,pi/2,180)]
path+=[(280,322),(275,316),(273,302),(262,302),(254,299),(249,294),(243,281),(232,282),(228,291),(222,297),(213,302),(199,304),(195,308),(191,309),(115,309),(108,306),(98,295),(70,287),(57,278),(56,273),(75,274),(71,256),(66,254),(45,256),(41,253),(25,253),(19,248),(14,238),(13,230),(13,215),(16,205),(21,197),(25,194),(41,194),(45,191),(57,191),(58,181),(43,182),(24,182),(18,176),(14,166)]
mask=Image.new('L',(W*S,H*S)); ImageDraw.Draw(mask).polygon([(round(x*S),round(y*S)) for x,y in path],fill=255)
mask=mask.resize((W,H),Image.Resampling.LANCZOS)
body=src.convert('RGBA'); body.putalpha(mask)
bg=Image.new('RGB',(W,H),(4,9,22))
fixed=np.array(mask)
img=np.array(src)
cut=Image.new('L',(W*S,H*S));draw=ImageDraw.Draw(cut)
for shape in [[(198,79),(207,80),(212,83),(217,89),(205,88),(205,85)],[(252,92),(256,86),(260,86),(265,88),(261,93)],[(199,286),(207,287),(212,282),(221,282),(216,289),(208,293),(202,293)],[(251,280),(262,279),(269,290),(259,288)],[(69,100),(79,99),(76,110),(67,111)],[(68,258),(75,259),(77,271)]]:
    draw.polygon([(x*S,y*S) for x,y in shape],fill=255)
body.putalpha(Image.fromarray(fixed-np.minimum(fixed,np.asarray(cut.resize((W,H),Image.Resampling.LANCZOS)))))

def clear():
    global canvas,depth
    depth=np.full((H*S,(W-X)*S),-1e4,dtype='f'); canvas=np.zeros((*depth.shape,3),dtype='f')

def box(l,t,r,b):
    i=max(0,int((l-X)*S)); j=max(0,int(t*S)); k=min((W-X)*S,int((r-X)*S)+1); m=min(H*S,int(b*S)+1)
    return (slice(j,m),slice(i,k)),X+(np.arange(i,k,dtype='f')[None,:]+.5)/S,(np.arange(j,m,dtype='f')[:,None]+.5)/S

def put(sl,z,color,valid):
    v=valid & (z>depth[sl]); np.copyto(depth[sl],z,where=v); np.copyto(canvas[sl],color,where=vec(v),casting='unsafe')

def cylinder(a,b,r,phase,mode):
    sl,x,y=box(a-.12*r-1,Y-r-1,b+K*r+1,Y+r+1)
    s=(y-Y)/r; c=np.sqrt(clip(1-s*s)); z=c*r; u=x-z*K; t=(u-a)/(b-a)
    th=np.arcsin(np.clip(s,-1,1)); rot=th-phase
    valid=(abs(s)<=1)&(u<b)&(u>=a)
    # Flat back plate visible outside the previous ring.
    rad=np.sqrt(((x-a)/np.where(x<a,.12,K))**2+(y-Y)**2)/r
    cap=rad<=1
    col=rgb([18,14,22])+vec(gauss((rad-.984)*105))*rgb([108,93,102])+vec(gauss((rad-.9)*32))*rgb([31,20,21])
    put(sl,(x-a)/K,col,cap)
    if mode=='fire':
        # Heat seen through cutouts between successive rotors.
        lum=gauss(s*1.55)*clip((1-t)*3.1)*clip((t+.04)*3.8)
        u1=rot*5+.65*np.sin(rot*10+6*t)+3*t
        veins=gauss(np.sin(u1+np.sin(9*t))*11)+.65*gauss(np.cos(15*rot-4*t+np.cos(t*11))*13)
        hot=lum*(.77+.16*np.cos(10*rot-6*t)+.43*veins+.10*np.sin(40*rot+9*t))
        col=rgb([34,6,9])+vec(clip(hot*3))*rgb([224,20,0])+vec(clip((hot-.24)*1.67))*rgb([10,141,0])+vec(clip((hot-.69)*2.2))*rgb([8,95,66])
        col+=vec(gauss((t-.36)*30)*lum)*rgb([48,30,7]); col*=vec(1-.5*gauss((t-.94)*16))
    else:
        # Rolled steel, inset screw holes, shaded seats and rounded bevels.
        p=rot/pitch; d=(p+.5)%1-.5; ds=(p%1)-.5
        n=1.3*np.sin(75*u+130*rot)+1.9*np.sin(21*u+50*rot)+1.6*np.cos(5*u+95*rot)+1.7*np.sin(17*u+270*rot)
        g=.58*gauss((s+.42)*4.9)+.31*gauss((s+.20)*10)+.5*gauss((s+.84)*12)+.13*gauss((s-.54)*8)
        col=rgb([33,27,34])+vec(g)*rgb([141,124,146])+vec(n)+vec(clip(-s))*rgb([5,5,18])+vec(clip(s))*rgb([12,4,0])
        col+=vec(gauss((s+.41)*24))*rgb([56,47,44])
        col*=vec(1-.36*clip((t-.34)*6)-.34*gauss((t-.79)*16))
        col+=vec(gauss((t-.009)*115))*rgb([196,171,169])+vec(gauss((t-.337)*143))*rgb([80,69,69])+vec(gauss((t-.958)*70))*rgb([65,51,60])
        col*=vec(1-.69*gauss((t-.365)*71)-.63*gauss((t-.83)*80))
        col+=vec(gauss((t-.987)*79))*rgb([164,111,81])+vec(clip(s)**7)*rgb([48,30,12])
        col+=vec(gauss((t-.94)*8)*gauss(s*2))*rgb([65,19,2])
        dx=(t-.19)/.095; dy=ds/.108; h=np.sqrt(dx*dx+dy*dy)
        col=mix(col,rgb([12,9,14])+vec(gauss((dy-.58)*3)*gauss(dx*1.7))*rgb([76,62,59]),clip((1.04-h)*12))
        col+=vec(gauss((h-1.04)*10)*clip(.51+.46*dy-g*.28))*rgb([193,169,162])+vec(gauss(h*3))*rgb([82,66,64])
        shadow=clip((t-.26)*9)*clip((.51-abs(d-.035))*9)
        col*=vec(1-.71*shadow)
    put(sl,z,col,valid)

def tri(verts,tex,shade,edges,glint,tip=False):
    (x0,y0,z0),(x1,y1,z1),(x2,y2,z2)=verts
    den=(y1-y2)*(x0-x2)+(x2-x1)*(y0-y2)
    if abs(den)<.001:return
    sl,x,y=box(min(x0,x1,x2)-1,min(y0,y1,y2)-1,max(x0,x1,x2)+1,max(y0,y1,y2)+1)
    l=((y1-y2)*(x-x2)+(x2-x1)*(y-y2))/den
    m=((y2-y0)*(x-x2)+(x0-x2)*(y-y2))/den
    n=1-l-m; z=l*z0+m*z1+n*z2
    valid=(l>=-1e-5)&(m>=-1e-5)&(n>=-1e-5)&(z>depth[sl])
    if not np.any(valid):return
    l=l[valid];m=m[valid];n=n[valid]
    (a,b),(c,d),(e,f)=tex
    col=sample(l*a+m*c+n*e,l*b+m*d+n*f)*shade
    for w,edge in zip((l,m,n),edges):
        if edge:
            width=.028 if tip else .026
            col+=vec(gauss(w/width)*edge)*glint
            if not tip: col-=vec(gauss((w-.043)/.021)*edge)*rgb([22,19,16])
    depth[sl][valid]=z[valid];canvas[sl][valid]=col

def pt(u,r,t,w=0):
    z=r*cos(t)-w*sin(t)
    return (u+K*z,Y+r*sin(t)+w*cos(t),z)

def tooth(a,r,t,idx):
    q=r/139
    def p(x,rad,w):return pt(a+q*x,rad*q,t,q*w)
    # Trapezoidal carbide insert, raised centre ridge and two raked side faces.
    A=p(31,128,-33); B=p(31,128,33); C=p(76,117,33); D=p(76,117,-33)
    E=p(39,155,-30); F=p(39,155,30); G=p(42,160,0); T=p(121,129,0)
    def face(points,uv,ang,edges,base=1):
        v=sin(t+ang); c=cos(t+ang)
        L=.52+.38*c-.29*v+.38*math.exp(-((v+.5)*4)**2)+.10*math.exp(-((v-.72)*7)**2)
        shade=rgb([1+.22*max(v,0),1-.08*v,1-.21*v])*max(.26,L)*base
        glint=rgb([142,136,132])*(.67+1.05*max(0,-v)+.32*cos(2*t)) if v<.4 else rgb([185,110,56])
        tri(points,uv,shade,edges,glint)
    face([A,B,F],[(360,139),(362,202),(370,191)],0,(.65,0,.6),.66)
    face([A,F,E],[(360,139),(370,191),(369,143)],0,(1,.4,0),.66)
    face([A,E,D],[(355,289),(363,246),(412,268)],-1.35,(0,.23,.4),.80)
    face([E,T,D],[(364,246),(428,263),(354,291)],-1.35,(.75,0,.75),.98)
    face([B,C,F],[(354,291),(412,268),(364,246)],1.35,(0,.5,.3),.92)
    face([F,C,T],[(364,246),(354,291),(428,263)],1.35,(.82,1,0),1.06)
    face([D,T,C],[(363,201),(436,174),(393,203)],0,(.4,0,.4),.4)
    face([A,D,C],[(363,201),(436,174),(393,203)],0,(0,0,.2),.28)
    face([C,B,A],[(393,203),(436,174),(363,201)],0,(0,0,.2),.28)
    face([E,F,G],[(373,142),(374,189),(388,166)],0,(0,0,.8),.92)
    face([E,G,T],[(374,142),(384,169),(438,172)],-.29,(.18,1,.65),.97)
    face([G,F,T],[(384,169),(375,190),(438,172)],.29,(1,.18,.65),.94)

def frame(k):
    phase=pitch*(2*k/N-.15)
    clear()
    cylinder(369,428,88,phase,'fire');cylinder(474,520,61,phase,'fire');cylinder(552,591,39,phase,'fire')
    for a,b,r in [(341,381,109),(464,485,78),(546,561,53)]:
        cylinder(a,b,r,phase,'steel')
    for a,b,r,offset in [(286,349,139,0),(423,469,99,.065),(516,550,73,.11)]:
        cylinder(a,b,r,phase+offset,'steel')
        for i in range(10):
            angle=phase+offset+i*pitch
            tooth(a,r,angle,i)
    for i in range(5):
        t=phase+i*2*pitch; v=sin(t+pitch); L=.8-.45*v+.28*cos(t+pitch)
        tri([pt(582,39,t),pt(582,39,t+2*pitch),(691,Y+1,0)],[(596,161),(608,185),(681,186)],rgb([1.16,.95,.9])*max(.46,L),(1,1,.5),rgb([145,121,65])*(1-.65*v),True)
    rgba=np.empty((*depth.shape,4),dtype='uint8'); rgba[:,:,:3]=np.clip(canvas,0,255);rgba[:,:,3]=255*(depth>-1000)
    head=Image.fromarray(rgba).resize((W-X,H),Image.Resampling.LANCZOS)
    out=Image.new('RGBA',(W,H));out.paste(head,(X,0));out.alpha_composite(body)
    return out

if __name__=='__main__':
    folder.mkdir(exist_ok=True)
    if len(sys.argv)==1:
        im=Image.new('RGB',(W*2,H*2),(4,9,22))
        for i,k in enumerate([0,3,6,9]):
            f=frame(k);im.paste(f,(i%2*W,i//2*H),f)
        im.save(folder/'m14-test.png')
    else:
        sheet=Image.new('RGBA',(4*W,6*H));preview=[]
        for k in range(N):
            f=frame(k);sheet.paste(f,(k%4*W,k//4*H))
            p=bg.copy();p.paste(f,mask=f);preview.append(p)
        sheet.save(folder/'miner-14-spin.png')
        pal=preview[0].quantize(colors=256)
        frames=[p.quantize(palette=pal,dither=Image.Dither.NONE) for p in preview]
        frames[0].save(folder/'miner-14-spin.gif',save_all=True,append_images=frames[1:],duration=20,loop=0,optimize=False,disposal=1)
