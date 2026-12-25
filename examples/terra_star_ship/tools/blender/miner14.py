"""Regenerate both 14 parts and their default assembly in background Blender."""
import sys
from pathlib import Path
from math import tau, pi, sin, cos

sys.path.insert(0, str(Path(__file__).resolve().parent))
import shipkit as kit
from shipkit import material, group, drum, plate, prism, pipe, mesh, array
from finishes import finish, glazing


def metals(rotor=False):
    steel = material('01 / Titanium',(.32,.31,.36),.79,.32)
    silver = material('02 / Machined edge',(.58,.61,.71),.9,.22)
    gun = material('03 / Gunmetal',(.082,.072,.099),.8,.34)
    black = material('04 / Carbon seals',(.012,.013,.021),.32,.41)
    yellow = material('05 / Safety yellow',(.99,.41,.012),.48,.27)
    bronze = material('06 / Brass',(.56,.226,.038),.84,.28)
    for m in (steel,silver,gun,yellow,bronze):
        finish(m, turned=rotor or m in (silver,bronze), symmetry=5 if rotor else 1,
               paint=not rotor and m in (steel,gun,yellow), chipped=not rotor and m in (steel,yellow))
    amber = material('10 / Amber lamps',(1,.17,.002),.25,.25,3.5)
    plasma = material('11 / Furnace',(1,.045,.002),.22,.32,3)
    coal = material('12 / Hot alloy',(.37,.009,.001),.68,.32,.6)
    core = material('13 / Arc',(1,.48,.025),.1,.22,6)
    return steel, silver, gun, black, yellow, bronze, amber, plasma, coal, core


def body():
    kit.begin('Body', '14')
    steel, silver, gun, black, yellow, bronze, amber, plasma, coal, core = metals()
    def bolt(x, y, z):
        kit.bolt(x, y, z, black, silver, gun)
    group('01 | Armored hull')
    plate('Pressure vessel',164,0,236,144,42,93,gun,32,9)
    plate('Belly armor',153,0,193,122,-44,16,steel,27,5)
    plate('Drive block',240,0,109,110,39,80,black,18,5)
    plate('Reactor cowl',126,0,152,119,53,27,steel,22,4)
    plate('Deck gasket',130,0,154,112,58,9,black,18,2)
    prism('Port armor',[(53,73),(85,73),(110,46),(157,46),(168,29),(168,-34),(148,-54),(73,-54),(53,-35)],32,63,steel,4)
    plate('Hazard panel',111,-11,101,82,68,11,gun,9,2)
    for i,points in enumerate([[(62,-22),(62,2),(84,29),(104,29)],[(66,-50),(87,-50),(151,29),(130,29)],[(111,-50),(132,-50),(160,-15),(160,10)]]):
        prism('Safety stripe '+str(i+1),points,67.7,68.9,yellow,.36)
    plate('Upper warning bezel',116,49,72,21,68,9,black,7,2)
    plate('Upper warning trim',116,49,65,16,69,5,bronze,5,1)
    plate('Hazard lamp',116,49,56,8,70,4,amber,3,1)
    outline=[(119,14),(148,43),(221,43),(241,23),(241,-24),(197,-24),(170,-55),(126,-55),(115,-44),(115,9)]
    prism('Bridge seal',outline,42,73,black,4)
    prism('Bridge',[(x+2,y+1) for x,y in outline],71,82,steel,3)
    plate('Cockpit rim',183,13,101,41,86,10,silver,12,2)
    plate('Cockpit recess',183,12,95,35,88,10,black,10,2)
    glass = material('Amber laminated glass',(.98,.43,.04),.03,.105,.07)
    glazing(glass,.94,.34)
    backing = material('Cockpit backlight',(.74,.037,.001),.45,.28,1.5)
    for j in (-1,0,1):
        plate('Window seal',183+j*26,11,25,23,89,5,bronze,4,1)
        plate('Window recess',183+j*26,11,23,19,89.4,3,black,3,.8)
        plate('Instrument well',183+j*26,11,20,15,90,1,backing,3,.5)
        for y in (7,10,13):
            plate('Instrument light',183+j*26,y,17,1.35,90.45,.6,core if y==13 else amber,.4,.16)
        # Single glass skin over the recessed displays, with a bevelled perimeter.
        rim = [(-11,-5),(-8,-8.5),(8,-8.5),(11,-5),(11,5),(8,8.5),(-8,8.5),(-11,5)]
        verts = [(x*k,y*k,z) for k,z in [(1,0),(.82,2.5)] for x,y in rim]
        faces = [(i,(i+1)%8,(i+1)%8+8,i+8) for i in range(8)] + [tuple(range(8,16))]
        mesh('Amber canopy',verts,faces,glass,.35,(183+j*26,11,90.6))
    prism('Chin shield',[(129,-4),(244,-4),(244,-25),(195,-25),(169,-49),(138,-49),(129,-40)],77,92,steel,2.4)
    for x,y,z,dx,dy,w in [(149,-33,92,26,14,1.4),(152,-35,92,12,7,1),
                          (169,-16,92,-8,-12,.9),(205,-19,92,14,6,1.4),
                          (84,-33,68.9,13,6,1.75),(69,4,68.9,14,7,1.1)]:
        kit.gouge(x,y,z,dx,dy,w,gun,silver)
    for x,y,z in [(136,-12,92),(143,-40,92),(236,-14,92),(193,-15,92),(68,-43,69),(70,18,69),(114,-42,69),(151,36,82),(215,36,82)]:
        bolt(x,y,z)
    for side in (-1,1):
        pipe('Coolant return',[(172,side*51,44),(212,side*54,45),(226,side*48,46),(228,side*17,42)],5,bronze)
        plate('Heel buffer',77,side*61,50,26,41,70,steel,7,3)
        plate('Gearbox collar',265,side*24,18,32,58,45,yellow,5,2)
        plate('Vent',265,side*24,7,21,59,4,black,3,1)

    group('02 | Twin thrusters')
    for s in (-1,1):
        for x1,x2,r,m in [(18,74,29,gun),(22,35,31,steel),(36,42,30,black),(44,50,32,gun),(51,58,28,bronze),(14,22,30,gun),(12,16,27,bronze),(11,13,24,coal),(10,12,20,plasma),(9,11,14,amber),(8,10,8,core)]:
            drum('Ion nozzle',x1,x2,r,m,.8,s*37,0)
        plate('Igniter',54,s*15,9,25,42,22,bronze,4,1)
        plate('Igniter light',54,s*15,5,18,43,6,plasma,2,.8)

    group('03 | Hydraulic outriggers')
    for s in (-1,1):
        def sideplate(name,points,low,high,mat,b):
            return prism(name,[(x,s*y) for x,y in points],low,high,mat,b)
        sideplate('Stabilizer',[(48,86),(66,101),(119,111),(117,77),(80,88)],-18,12,steel,3)
        sideplate('Shoulder',[(66,65),(77,94),(108,122),(189,122),(199,114),(185,104),(116,104),(100,93),(100,61)],-35,36,steel,3.4)
        sideplate('Recess',[(77,72),(85,94),(110,116),(188,116),(182,111),(112,111),(93,91),(87,72)],36,37,gun,.45)
        for x1,x2,r,m in [(95,213,14,gun),(109,138,24,yellow),(128,145,25,gun),(140,151,24,silver),(150,158,22,black),(154,203,19,yellow),(202,210,19,gun),(208,215,16,silver),(271,292,25,yellow)]:
            drum('Piston',x1,x2,r,m,1.3,83*s,10)
        drum('Polished piston rod',213,266,12.4,silver,.8,83*s,10)
        drum('Hydraulic coupling',257,272,19,bronze,1.2,83*s,10)
        drum('Ram end',263,279,24,yellow,1.4,83*s,10)
        for x in (116,135,154,173):
            vent=plate('Side grille',x,122*s,11,39,1,4,black,3,1)
            vent.rotation_euler.x=-s*pi/2
            vent.rotation_euler.y=.34
        for x in (122,179):
            bolt(x,s*83,34 if x==122 else 29)
        pipe('Pressure line',[(177,93*s,-1),(196,112*s,-1),(214,109*s,-1),(237,79*s,-1),(259,106*s,-1),(282,97*s,-1)],4.5,gun)
        pipe('Feed hose',[(108,70*s,6),(154,65*s,6),(214,63*s,5),(254,73*s,6)],4,bronze)
        bolt(112,113*s,37)
        bolt(176,113*s,37)

    group('04 | Fixed bearing')
    for a,b,r,m in [(261,306,68,gun),(273,281,110,black),(280,294,133,steel),(293,301,134,gun),(300,305,130,silver),(304,kit.JOINT,kit.RADIUS,black)]:
        drum('Thrust bearing',a,b,r,m,1.8)

    kit.save_part()


def drill():
    kit.begin('Drill', '14', symmetry=5, phase=-.065)
    steel, silver, gun, black, yellow, bronze, amber, plasma, coal, core = metals(rotor=True)
    carbide = material('07 / Tungsten carbide',(.54,.445,.39),.74,.32)
    flank = material('08 / Honed flank',(.31,.226,.19),.8,.35)
    edge = material('09 / Cutting edge',(.8,.75,.67),.84,.21)
    # Teeth share their own local mesh and repeat around each crown.
    for m in (carbide, flank, edge):
        finish(m, turned=True)
    # Five identical heated segments ensure that the texture closes at 72 degrees.
    fire = material('14 / Magma channels',(.6,.04,.001),.44,.34)
    nt=fire.node_tree
    tex=nt.nodes.new('ShaderNodeTexCoord')
    tex.location=(-1100,0)
    split=nt.nodes.new('ShaderNodeSeparateXYZ')
    split.location=(-900,0)
    nt.links.new(tex.outputs['Object'],split.inputs[0])
    def op(kind,a,b=0,x=-700,y=0):
        node=nt.nodes.new('ShaderNodeMath')
        node.operation=kind
        node.location=(x,y)
        for i,in_value in enumerate((a,b)):
            if isinstance(in_value,(float,int)):
                node.inputs[i].default_value=in_value
            else:
                nt.links.new(in_value,node.inputs[i])
        return node.outputs[0]
    phi=op('ARCTAN2',split.outputs[1],split.outputs[2])
    wave=op('MULTIPLY',phi,15,-510)
    bend=op('MULTIPLY',split.outputs[0],14,-510,195)
    wave=op('ADD',wave,bend,-320)
    wave=op('SINE',wave,0,-140)
    grad=nt.nodes.new('ShaderNodeValToRGB')
    grad.location=(60,100)
    grad.color_ramp.elements[0].color=(.037,.0001,0,1)
    grad.color_ramp.elements[1].color=(1,.4,.018,1)
    grad.color_ramp.elements.new(.78).color=(1,.047,.001,1)
    nt.links.new(wave,grad.inputs[0])
    shader=nt.nodes.get('Principled BSDF')
    shader.location=(390,100)
    nt.nodes.get('Material Output').location=(730,100)
    nt.links.new(grad.outputs[0],shader.inputs['Emission Color'])
    shader.inputs['Emission Strength'].default_value=3.8

    def crown(index,start,q,phase):
        group('05.'+str(index)+' | Rotor crown')
        for a,b,r,m in [(0,75,kit.RADIUS,gun),(1,8,137,steel),(8,32,138,gun),(31,34,138,silver),(34,67,134,gun),(66,73,129,steel),(72,84,115,black),(82,88,109,steel)]:
            drum('Rotor '+str(index),start+a*q,start+b*q,r*q,m,1.35*q)
        for rad,h,d,m,n in [(9.3,138,1.8,steel,32),(8,139,1.9,black,32),(4,140,1.7,gun,6)]:
            x=start+19*q
            o=drum('Rotor socket',x-d*q,x+d*q,rad*q,m,.45*q,n=n)
            o.rotation_euler.y=-pi/2
            array(o,h*q,phase+pi/10)
        # Local Y spans the cutter; X points out of the bow, Z faces radially outwards.
        verts=[(0,-34,-10),(0,34,-10),(42,34,-16),(42,-34,-16),
               (7,-30,19),(7,30,19),(10,0,27),(89,0,-3)]
        faces=[(0,4,6,5,1),(0,3,7,4),(1,5,7,2),(3,2,7),(0,1,2,3),(4,7,6),(6,7,5)]
        cutter=mesh('Carbide tooth '+str(index),[tuple(t*q for t in v) for v in verts],faces,carbide,1.65*q,(start+31*q,0,0))
        cutter.data.materials.append(flank)
        cutter.data.materials.append(edge)
        for p in cutter.data.polygons[:5]:
            p.material_index=1
        cutter.modifiers[0].material=2
        array(cutter,133*q,phase)


    crown(1,kit.JOINT,1,0)
    crown(2,433,.708,.06)
    crown(3,520,.515,.115)
    group('06 | Thermal spindle')
    for a,b,r in [(390,443,87),(487,527,60),(560,591,37)]:
        drum('Induction core',a,b,r,fire,1)
        for x in (a+5,b-4):
            drum('Ceramic shield',x-3,x+3,r+2,coal,.8)
        ribs=plate('Heat sink',(a+b)/2,0,b-a-5,r*.17,2,5,coal,4,1)
        array(ribs,r+.1,.13)
        for x in (a+(b-a)*.38,a+(b-a)*.59):
            drum('Induction coil',x-.65,x+.65,r+.8,plasma,.16)
    drum('Tip ferrule',571,589,41,gun,1,r2=39)
    crystal = material('Thermal crystal',(.19,.004,.002),.68,.28)
    finish(crystal,turned=True,symmetry=5)
    nt = crystal.node_tree
    shader = nt.nodes['Principled BSDF']
    nt.links.new(shader.inputs['Base Color'].links[0].from_socket,shader.inputs['Emission Color'])
    shader.inputs['Emission Strength'].default_value=1.9
    drum('Crystal',583,692,39,crystal,.35,r2=.6,n=5)
    for i in range(5):
        p=tau*i/5
        pipe('Hot cutting rib',[(583,39*cos(p),39*sin(p)),(638,20*cos(p),20*sin(p)),(691,.6*cos(p),.6*sin(p))],1.34,plasma)
        # Inset glowing fractures on each flat facet of the five-sided tip.
        for path in [[(590,0),(601,.42),(611,.08),(614,.25),(632,-.6),(646,-.38)],
                     [(626,-.34),(636,.29),(645,.15),(659,.83),(675,.14)]]:
            points=[]
            for x,u in path:
                r=39-(x-583)*38.4/109
                c=p+pi/5
                d=r*cos(pi/5)+.24
                v=r*sin(pi/5)*u
                points.append((x,d*cos(c)-v*sin(c),d*sin(c)+v*cos(c)))
            pipe('Ember vein',points,.53,plasma)
    kit.save_part()


if __name__ == '__main__':
    body()
    drill()
    kit.assemble('14','14')
