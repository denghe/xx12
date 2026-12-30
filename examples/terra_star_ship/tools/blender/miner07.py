"""Build the ceramic scout hull and tapered helical bit as standalone parts."""
import sys
from math import cos, sin, log, tau, pi
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import shipkit as kit
from shipkit import material, group, drum, plate, prism, mesh, array


from finishes import finish, glazing


def body():
    kit.begin('Body', '07')
    ivory = material('Porcelain armor', (.62,.54,.48), .41,.365)
    pearl = material('Ceramic edges', (.79,.72,.64), .46,.32)
    grey = material('Panel returns', (.34,.32,.37), .6,.35)
    dark = material('Midnight alloy', (.053,.054,.083), .78,.33)
    seal = material('Carbon', (.009,.011,.019), .25,.42)
    red = material('Vermilion', (.46,.009,.004), .43,.32)
    silver = material('Nickel', (.57,.59,.7), .88,.21)
    brass = material('Brass', (.92,.44,.074), .83,.28)
    gold = material('Plated edge', (1,.64,.16), .86,.22)
    for m in (ivory,pearl,red,grey,brass,gold,dark,silver):
        finish(m,paint=m in (ivory,pearl,red,brass),chipped=m in (ivory,pearl,red,grey),
               turned=m in (brass,gold,silver))
    amber = material('Position light', (.7,.009,.001), .75,.22,1.1)
    hot = material('Filament', (1,.21,.001), .8,.24,3.7)
    blue = material('Ion chamber', (.002,.057,.92), .75,.19,1.35)
    cyan = material('Ion core', (.001,.43,1), .77,.16,3.5)
    group('01 | Drive')
    plate('Engine block', 114,0,149,137,37,78,dark,24,7)
    plate('Exhaust shroud', 70,0,60,140,36,70,grey,17,5)
    for x1,x2,r,m in [(29,100,42,dark),(41,49,46,seal),(33,38,42,silver),
                      (16,33,40,grey),(13,21,41,dark),(12,16,39,silver),
                      (10,13,36,seal),(8,12,32,blue),(6,10,23,cyan)]:
        drum('Single ion drive',x1,x2,r,m,.85)
    group('02 | Composite shell')
    plate('Pressure hull',165,0,185,168,46,96,dark,29,9)
    plate('Keel',165,0,163,145,-42,18,ivory,28,5)
    plate('Deck',150,0,171,128,57,39,grey,26,6)
    plate('Fore bulkhead',236,0,37,119,49,102,seal,9,3)
    for s in (-1,1):
        def side(name,outline,lo,hi,mat,b=1):
            return prism(name,[(x,y*s) for x,y in outline],lo,hi,mat,b)

        for y in (43,65):
            drum('Drive strut',196,265,13,dark,1,y*s,15)
            drum('Coupling',227,236,14,silver,1,y*s,15)
        side('Cheek guard',[(61,31),(84,76),(99,82),(117,82),(126,72),(171,72),
                            (182,86),(218,86),(232,65),(232,32),(214,14),(84,14)],13,56,ivory,4)
        side('Shoulder inset',[(64,37),(84,70),(94,79),(103,79),(110,69),(97,49),(85,37)],55,59,pearl,1.6)
        for w,h,z,m in [(68,19,61,seal),(56,13,62,dark),(44,6,63,amber),(35,2.2,63.7,hot)]:
            plate('Running light',174,52*s,w,h,z,6,m,6,.65)
        plate('Fin socket',147,84*s,77,30,34,61,seal,6,3)
        plate('Fin base',151,90*s,62,31,39,56,ivory,6,3)
        fin=[(121,90),(185,90),(134,139),(119,144),(68,144),(67,141)]
        side('Fin spar',fin,-19,22,grey,2.8)
        side('Delta fin',fin,19,32,ivory,2.5)
        side('Red insignia',[(130,110),(146,110),(115,139),(78,139),(85,133),(105,133)],31.8,32.6,red,.26)
        side('Red slash',[(151,110),(160,110),(130,139),(121,139)],31.8,32.6,red,.26)
        side('Wing root seam',[(119,105),(170,105),(169,106),(118,106)],31.9,32.3,grey,.07)
        side('Chipped enamel',[(80,141),(89,141.5),(86,142.5),(81,142.6)],31.8,32.4,dark,.08)
        side('Chipped enamel',[(109,139),(114,137.4),(111,139.7)],32.5,32.76,grey,.04)
        side('Bare metal',[(91,63),(94,61),(93,65),(88,66)],58.8,59.3,grey,.06)
        side('Fastener seam',[(187,66),(193,71),(211,71),(213,72),(192,72),(186,66)],55.9,56.35,dark,.08)
        side('Panel division',[(133,76),(134,76),(124,56),(125,55),(122,55)],55.9,56.35,dark,.06)
        for x,y,z in [(89,49,59),(215,63,56),(165,99,39)]:
            kit.bolt(x,s*y,z,seal,silver,dark)

    group('03 | Sapphire canopy')
    outline=[(86,21),(109,47),(210,47),(239,24),(239,-24),(210,-47),
             (109,-47),(86,-21)]
    prism('Canopy gasket',outline,45,63,seal,3)
    prism('Ceramic fairing',[(x,y*.95) for x,y in outline],61,78,ivory,4)
    for x,w in [(92,14),(104,5)]:
        plate('Cooling slot',x,0,w,34,79,9,seal,3,1)
        plate('Baffle',x-1,0,w*.44,28,79.5,3,dark,2,.5)
    pane=[(119,-13),(135,-25),(205,-25),(226,-10),(226,10),(205,25),(135,25),(119,13)]
    for scale,height,m in [(1.18,80,pearl),(1.11,81,seal),(1.01,82,silver)]:
        prism('Windscreen surround',[(170+(x-170)*scale,y*scale) for x,y in pane],76,height,m,1.2)
    glass = material('Sapphire glass',(.003,.046,.155),.15,.135,.1)
    sky = material('Sky reflection',(.004,.135,.48),.54,.16,.13)
    glazing(glass,.76,.32)
    glazing(sky,.30)
    console = material('Cockpit instruments',(.002,.28,.78),.35,.27,3.6)
    panel = material('Cockpit tub',(.002,.006,.019),.56,.26)
    prism('Recessed tub',pane,81.7,82.3,panel,.18)
    for x in (154,176,198):
        plate('Instrument cluster',x,-4,15,12,83,1,seal,2,.35)
        plate('Instrument display',x,-2,11,2,83.3,.6,console,.5,.2)
        plate('Instrument dial',x-3,-7,3,1.5,83.4,.6,console,.4,.15)
    for i in range(5):
        plate('Rear louver',135+i*3,0,1.6,26,83.6,1.5,dark,.5,.3)
    shade = material('Smoked glass',(.002,.014,.046),.51,.21)
    glint = material('Canopy glint',(.035,.5,1),.5,.19,1)
    for m in (glass,sky):
        tree = m.node_tree
        coord = tree.nodes.new('ShaderNodeTexCoord')
        coord.location = (-960,150)
        split = tree.nodes.new('ShaderNodeSeparateXYZ')
        split.location = (-755,150)
        tree.links.new(coord.outputs['Generated'],split.inputs[0])
        tint = tree.nodes.new('ShaderNodeValToRGB')
        tint.location = (-520,150)
        tint.color_ramp.elements[0].color = (.001,.006,.024,1)
        tint.color_ramp.elements[1].color = (.002,.009,.04,1)
        tint.color_ramp.elements.new(.21).color = (.009,.19,.71,1) if m==sky else (.012,.153,.41,1)
        tint.color_ramp.elements.new(.75).color = (.003,.062,.25,1) if m==sky else (.002,.079,.22,1)
        tree.links.new(split.outputs[0],tint.inputs[0])
        tree.links.new(tint.outputs[0],tree.nodes['Principled BSDF'].inputs['Base Color'])
    verts=[(x,y,82) for x,y in pane]+[(144,5,96),(193,5,96)]
    faces=[(0,1,8),(1,2,9,8),(2,3,9),(3,4,9),(4,5,9),(5,6,8,9),(6,7,8),(7,0,8)]
    visor=mesh('Faceted canopy',[(x-170,y,z-85) for x,y,z in verts],faces,glass,.65,(170,0,85))
    for m in (sky,shade,glint):
        visor.data.materials.append(m)
    for poly,idx in zip(visor.data.polygons,(2,0,2,0,0,1,1,0)):
        poly.material_index=idx
    visor.modifiers[0].material=3
    kit.pipe('Glass highlight',[(141,19,86.6),(148,19,86.6),(169,19,86.6)],.49,glint)
    for x,y,z,dx,dy,w in [(125,-40,78,18,6,1.5),(131,-41,78,7,2,.75),
                          (183,34,78,11,4,1),(150,93,39,-13,-4,1.1),
                          (199,-76,56,14,5,1.4),(129,-124,32.6,-6,-6,1.25)]:
        kit.gouge(x,y,z,dx,dy,w,dark,silver)
    for s in (-1,1):
        prism('Worn frame',[(180,s*40),(187,s*39),(183,s*41),(181,s*41)],77.8,78.25,grey,.08)
        prism('Worn frame',[(101,s*32),(109,s*38),(106,s*34)],77.8,78.23,grey,.08)
        for x in (120,208):
            kit.bolt(x,s*36,78,seal,silver,dark)

    group('04 | Fixed gold collar')
    for a,b,r,m in [(237,278,80,dark),(245,251,95,seal),(249,254,98,gold),
                    (253,284,97,brass),(282,286,98,gold),(285,294,98,dark),
                    (290,302,120,brass),(301,305,121,gold),(304,kit.JOINT,kit.RADIUS,seal)]:
        drum('Thrust bearing',a,b,r,m,1.35)
    for r,h,d,m in [(10.4,97,2,seal),(8.8,99,2,brass),(7.8,101,2,gold)]:
        stud=drum('Collar stud',267-d,267+d,r,m,1.4,n=48)
        stud.rotation_euler.y=-pi/2
        array(stud,h,count=10)
    kit.save_part()


def drill():
    kit.begin('Drill', '07', symmetry=4, phase=-.4)
    group('05 | Spiral cutter')
    dark = material('Black chrome',(.019,.018,.035),.89,.32)
    steel = material('Blued titanium',(.061,.062,.112),.9,.315)
    edge = material('Ground edge',(.67,.61,.65),.85,.23)
    polish = material('Honed lip',(.93,.87,.83),.9,.18)
    for m in (dark,steel,edge):
        finish(m,turned=True,symmetry=4)
    drum('Mount',kit.JOINT,314,kit.RADIUS,dark,.65)
    # Each ring sweeps one quarter-turn of the bit profile. Angular pitch
    # tightens as the radius falls, keeping the edge angle near constant.
    # The cutter is deliberately broad at the collar: its side silhouette is
    # close to an equilateral triangle while the four helical lips remain
    # visible in the three-quarter render.
    profile=[(0,.745,0),(.08,.79,1),(.32,.896,1),(.56,.96,1),(.73,.987,1),
             (.83,.999,2),(.855,1,3),(.87,.993,2),(.89,.963,0),(.955,.78,0)]
    rings=320
    verts=[]
    faces=[]
    indices=[]
    width=len(profile)*4
    for i in range(rings+1):
        t=1-(1-i/rings)**1.65
        twist=-5.45*log(1-.865*t)
        for j in range(4):
            for u,r,_ in profile:
                angle=twist+(u+j)*pi/2
                radius=205*(1-t)*r+.38
                verts.append((3.5+378.5*t,-sin(angle)*radius,cos(angle)*radius))
        if i:
            for k in range(width):
                a=(i-1)*width+k
                b=(i-1)*width+(k+1)%width
                faces.append((a,b,b+width,a+width))
                indices.append(profile[k%len(profile)][2])
    faces.extend([tuple(reversed(range(width))),tuple(range(rings*width,(rings+1)*width))])
    spiral=mesh('Four-start auger',verts,faces,dark,smooth=range(len(indices)))
    for m in (steel,edge,polish):
        spiral.data.materials.append(m)
    for polygon,material_index in zip(spiral.data.polygons,indices):
        polygon.material_index=material_index
    kit.save_part()


if __name__ == '__main__':
    body()
    drill()
    kit.assemble('07','07')
