"""Terra Star part authoring: 100 design units per Blender unit, joint at x=310."""
from pathlib import Path
from math import atan, cos, sin, tau, pi

import bpy
from mathutils import Vector

HERE = Path(__file__).resolve().parent
if not bpy.app.background:
    raise RuntimeError('Run in background mode to protect open scenes')

JOINT = 310
MOUNT = 'TS1'
RADIUS = 122
PARTS = HERE / 'parts'


def reset(name):
    global scene, container
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    container = scene.collection
    scene.name = name
    scene.render.engine = 'CYCLES'
    scene.cycles.samples = 32
    scene.cycles.max_bounces = 4
    scene.cycles.use_denoising = True
    scene.cycles.device = 'GPU'
    scene.cycles.denoising_use_gpu = True
    scene.render.use_persistent_data = True
    scene.render.film_transparent = True
    scene.render.image_settings.file_format = 'PNG'
    scene.render.image_settings.color_mode = 'RGBA'
    scene.render.resolution_x, scene.render.resolution_y = 704, 368
    scene.render.resolution_percentage = 100
    scene.render.fps = 50
    scene.frame_start, scene.frame_end = 1, 24
    scene.view_settings.view_transform = 'AgX'
    scene.view_settings.look = 'AgX - Medium High Contrast'
    scene.world = bpy.data.worlds.new('Space | reflected sky')
    scene.world.color = (.11,.14,.22)


def group(name):
    global collection
    collection = bpy.data.collections.new(name)
    container.children.link(collection)


def begin(kind, number, symmetry=1, phase=0):
    global parent, container
    reset(kind + number)
    group(scene.name)
    container = collection
    container['mount'] = MOUNT
    container['radius'] = RADIUS * .01
    parent = obj(kind + number + ' | Mount')
    parent.empty_display_size = .18
    if kind == 'Drill':
        parent = obj('DRILL | X rotation', parent=parent)
        parent.empty_display_size = .3
        for frame, angle in ((1, phase), (25, phase + tau / symmetry)):
            parent.rotation_euler.x = angle
            parent.keyframe_insert(data_path='rotation_euler', index=0, frame=frame)
        action = parent.animation_data.action
        action.name = f'Drill{number} | {360 / symmetry:g} degrees'
        curve = action.fcurve_ensure_for_datablock(parent, 'rotation_euler', index=0)
        for key in curve.keyframe_points:
            key.interpolation = 'LINEAR'
        curve.modifiers.new('CYCLES')


def save_part():
    PARTS.mkdir(exist_ok=True)
    viewport()
    bpy.ops.wm.save_as_mainfile(filepath=str(PARTS / (container.name.lower()+'.blend')), compress=True)


def append_part(kind, number):
    name = kind + number
    path = PARTS / (name.lower() + '.blend')
    with bpy.data.libraries.load(str(path), link=False) as (src, dst):
        if name not in src.collections:
            raise ValueError(f'{path} requires collection {name}')
        dst.collections = [name]
    part = dst.collections[0]
    if part.get('mount') != MOUNT or part.get('radius') != RADIUS * .01:
        raise ValueError(f'{name}: incompatible mount')
    scene.collection.children.link(part)
    scene.frame_set(1)
    roots = [o for o in part.all_objects if o.parent is None]
    if len(roots) != 1 or not roots[0].matrix_world.is_identity:
        raise ValueError(f'{name}: expected one root at the joint with identity transform')
    # Rotation around X preserves the distance of each vertex to the mating plane.
    sign = -1 if kind == 'Body' else 1
    nearest = min(sign * (o.matrix_world @ Vector(v)).x for o in part.all_objects
                  if o.type in {'MESH', 'CURVE'} for v in o.bound_box)
    if abs(nearest) > .0001:
        raise ValueError(f'{name}: check axial clearance at x=0 ({nearest:g})')


def assemble(body, drill):
    if not all(len(n) == 2 and n.isdecimal() for n in (body, drill)):
        raise ValueError('Use two-digit part numbers, e.g. 07 14')
    name = 'miner' + body + ('' if body == drill else '-' + drill)
    reset(name)
    append_part('Body', body)
    append_part('Drill', drill)
    studio()
    if drill == '07':
        # Fit the full spin in 704x368, with a transparent border even at 1/16 mip.
        # Ship::Draw compensates for this uniform scale about the frame center.
        scene.camera.data.ortho_scale /= .8
    viewport(camera=True)
    scene.render.filepath = f'//frames/{name}_'
    bpy.ops.wm.save_as_mainfile(filepath=str(HERE / (name + '.blend')), compress=True)


def obj(name, data=None, parent=None):
    o = bpy.data.objects.new(name, data)
    collection.objects.link(o)
    o.parent = parent
    return o


def material(name, color, metal=.7, rough=.32, glow=0):
    m = bpy.data.materials.new(name)
    m.diffuse_color = (*color,1)
    if m.node_tree is None:
        m.use_nodes = True
    tree = m.node_tree
    p = tree.nodes.get('Principled BSDF')
    p.inputs['Base Color'].default_value = (*color,1)
    p.inputs['Metallic'].default_value = metal
    p.inputs['Roughness'].default_value = rough
    if glow:
        p.inputs['Emission Color'].default_value = (*color,1)
        p.inputs['Emission Strength'].default_value = glow
    return m


def xyz(x,y=0,z=0):
    return ((x-JOINT)*.01,y*.01,z*.01)


def mesh(name, verts, faces, mat, bevel=0, position=(JOINT,0,0), smooth=()):
    data = bpy.data.meshes.new(name)
    data.from_pydata([tuple(c*.01 for c in v) for v in verts],[],faces)
    assert not data.validate(),name
    data.update()
    data.materials.append(mat)
    for i in smooth:
        data.polygons[i].use_smooth = True
    o = obj(name,data,parent)
    o.location = xyz(*position)
    if bevel:
        b = o.modifiers.new('Machined bevel','BEVEL')
        b.width = bevel*.01
        b.segments = 3
        b.limit_method = 'ANGLE'
        b.angle_limit = .42
        b.harden_normals = True
        if 'bevel_finish' in mat:
            data.materials.append(mat['bevel_finish'])
            b.material = 1
        w = o.modifiers.new('Panel normals','WEIGHTED_NORMAL')
        w.keep_sharp = True
    return o


def prism(name, poly, bottom, top, mat, bevel=1):
    if sum(x*yn-y*xn for (x,y),(xn,yn) in zip(poly,poly[1:]+poly[:1])) < 0:
        poly = poly[::-1]
    n = len(poly)
    cx,cy = (sum(a)/n for a in zip(*poly))
    z = (top+bottom)/2
    v = [(x-cx,y-cy,h-z) for h in (bottom,top) for x,y in poly]
    f = [tuple(reversed(range(n))),tuple(range(n,2*n))]
    f += [(i,(i+1)%n,(i+1)%n+n,i+n) for i in range(n)]
    return mesh(name,v,f,mat,bevel,(cx,cy,z))


def plate(name,x,y,w,h,z,thick,mat,cut=3,bevel=1):
    a,b,c,d = x-w/2,x+w/2,y-h/2,y+h/2
    k = min(cut,w*.4,h*.4)
    return prism(name,[(a+k,c),(b-k,c),(b,c+k),(b,d-k),(b-k,d),(a+k,d),(a,d-k),(a,c+k)],z-thick,z,mat,bevel)


def gouge(x, y, z, dx, dy, width, primer, metal):
    """Tapered scrape with a narrow exposed lip on a flat panel."""
    length = (dx*dx+dy*dy)**.5
    def point(t, offset):
        return x+t*dx-offset*dy*width/length, y+t*dy+offset*dx*width/length
    prism('Scrape', [point(0,0),point(.38,-.45),point(.54,-.27),point(1,0),
                     point(.44,.64),point(.36,.32)], z-.04,z+.08,primer,0)
    prism('Exposed lip', [point(.12,.17),point(.43,.41),point(.86,.06),point(.4,.92)],
          z+.04,z+.13,metal,0)


def drum(name,x1,x2,r,mat,bevel=1,y=0,z=0,r2=None,n=80):
    h = (x2-x1)/2
    v = [(x,rad*cos(i*tau/n),rad*sin(i*tau/n)) for x,rad in [(-h,r),(h,r2 or r)] for i in range(n)]
    f = [(i,(i+1)%n,(i+1)%n+n,i+n) for i in range(n)]
    f += [tuple(reversed(range(n))),tuple(range(n,2*n))]
    return mesh(name,v,f,mat,bevel,((x1+x2)/2,y,z),range(n) if n>=24 else ())


def bolt(x,y,z,black,silver,gun):
    # A small oxidized washer with an uneven oil stain underneath. Keep the
    # radius below the clearance of the screw heads on the narrow side rails.
    oil = bpy.data.materials.get('Oil residue') or material('Oil residue',(.049,.024,.012),.48,.25)
    rust = bpy.data.materials.get('Oxide') or material('Oxide',(.24,.068,.015),.54,.5)
    phase = x*.37+y*.67
    outline = []
    for i in range(20):
        t = tau*i/20
        r = 4.25+.38*sin(5*t+phase)+.49*cos(3*t+phase)
        outline.append((x+r*cos(t),y+r*sin(t)))
    prism('Oil stain',outline,z-.42,z+.10,oil,0)
    for i in (1,4,9,14):
        t = phase+i*2.4
        def spot(r,a):
            return x+r*cos(a),y+r*sin(a)
        prism('Oxide fleck',[spot(3.1,t),spot(4.45,t+.2),spot(3.6,t+.72)],z+.06,z+.15,rust,0)
    for r,h,m,n in [(3.3,0,black,24),(2.35,.9,silver,6),(1.1,1.1,gun,6)]:
        o = drum('Fastener',x-.7,x+.7,r,m,.22,y,z+h,n=n)
        o.rotation_euler.y = -pi/2


def pipe(name,coords,r,mat):
    c = bpy.data.curves.new(name,'CURVE')
    c.materials.append(mat)
    c.dimensions='3D'
    c.bevel_depth=r*.01
    c.bevel_resolution=3
    c.use_fill_caps=True
    spline=c.splines.new('BEZIER')
    spline.bezier_points.add(len(coords)-1)
    for p,co in zip(spline.bezier_points,coords):
        p.co=xyz(*co)
        p.handle_left_type=p.handle_right_type='AUTO'
    return obj(name,c,parent)


def radial(o, angle, radius=0):
    o.rotation_euler.x=angle
    o.location.y=-sin(angle)*radius*.01
    o.location.z=cos(angle)*radius*.01


def array(o,radius,offset=0,count=10):
    for j in range(count):
        copy=o if not j else o.copy()
        if j:
            collection.objects.link(copy)
        radial(copy,offset+tau*j/count,radius)


def studio():
    group('07 | Studio')
    def aim(o,location,target=(.4,0,0)):
        o.location=location
        o.rotation_euler=(Vector(target)-o.location).to_track_quat('-Z','Y').to_euler()


    cam=obj('Sprite camera',bpy.data.cameras.new('Orthographic'))
    cam.data.type='ORTHO'
    cam.data.ortho_scale=7.09
    cam.location=(-2.6,0,12)
    cam.rotation_euler=(0,-atan(.25),0)
    scene.camera=cam
    for name,loc,power,color,w,h in [
        ('Softbox',(-2,4,5),395,(.95,.93,1),5,1.6),
        ('Cold rim',(-1,3,-2),1050,(.29,.52,1),6,.6),
        ('Ice strip',(2,4,.7),255,(.45,.69,1),4,.22),
        ('Amber bounce',(2,-4,1),260,(1,.47,.19),5,.7),
        ('Copper rim',(-.5,-3,-2),435,(1,.38,.135),5,.4),
        ('Blade strip',(5,1,3),320,(1,.87,.78),3,.67),
        ('Backfill',(-5,-1,2),110,(.62,.69,1),2,3),
        ('Rod reflection',(-1,.4,5),48,(1,.94,.81),4,.21)]:
        light=bpy.data.lights.new(name,'AREA')
        light.energy,light.color=power,color
        light.shape='RECTANGLE'
        light.size,light.size_y=w,h
        aim(obj(name,light),Vector(loc)+Vector((.4,0,0)))


def viewport(camera=False):
    scene.frame_set(1)
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type=='VIEW_3D':
                space=area.spaces.active
                if camera:
                    space.region_3d.view_perspective='CAMERA'
                else:
                    space.region_3d.view_distance=7
                    space.region_3d.view_location=(-1.55 if scene.name.startswith('Body') else 1.91,0,0)
                    space.region_3d.view_rotation=(1,0,0,0)
                    space.region_3d.view_perspective='ORTHO'
                space.overlay.show_overlays=False
                space.shading.color_type='MATERIAL'
                space.shading.show_cavity=True
                space.shading.cavity_type='BOTH'
                space.shading.light='STUDIO'

