"""Render a Blender-authored rocket exhaust with a separate particle layer.

This is a standalone effect scene. The camera faces the XY plane, the throat
is on the right, and the effect keeps the same 448x224 / 24-frame contract as
the 2-D exhaust assets. Rebuilding the effect per frame keeps the generated
particles deterministic and makes the .blend easy to edit.
"""
from math import cos, sin, tau
from pathlib import Path
import random
import sys

import bpy
from mathutils import Vector

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
OUT = ROOT / 'renders' / 'exhaust' / 'blender-thrust23-frames'
BLEND = ROOT / 'renders' / 'exhaust' / 'blender-thrust23.blend'
W, H = 448, 224
COUNT = 24
FRAME_MS = 40


def material(name, color, strength=1.0, *, noisy=True):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.use_nodes = True
    tree = m.node_tree
    tree.nodes.clear()
    out = tree.nodes.new('ShaderNodeOutputMaterial')
    emission = tree.nodes.new('ShaderNodeEmission')
    transparent = tree.nodes.new('ShaderNodeBsdfTransparent')
    mix = tree.nodes.new('ShaderNodeMixShader')
    tex = tree.nodes.new('ShaderNodeTexCoord')
    separate = tree.nodes.new('ShaderNodeSeparateXYZ')
    absolute = tree.nodes.new('ShaderNodeMath')
    absolute.operation = 'ABSOLUTE'
    subtract = tree.nodes.new('ShaderNodeMath')
    subtract.operation = 'SUBTRACT'
    subtract.inputs[1].default_value = .5
    absolute2 = tree.nodes.new('ShaderNodeMath')
    absolute2.operation = 'ABSOLUTE'
    multiply = tree.nodes.new('ShaderNodeMath')
    multiply.operation = 'MULTIPLY'
    multiply.inputs[1].default_value = 2.0
    edge = tree.nodes.new('ShaderNodeValToRGB')
    edge.color_ramp.elements[0].position = .0
    edge.color_ramp.elements[0].color = (1, 1, 1, 1)
    edge.color_ramp.elements[1].position = .72
    edge.color_ramp.elements[1].color = (0, 0, 0, 1)
    edge.color_ramp.elements.new(.93).color = (0, 0, 0, 1)
    tree.links.new(tex.outputs['Generated'], separate.inputs[0])
    tree.links.new(separate.outputs['Y'], subtract.inputs[0])
    tree.links.new(subtract.outputs[0], absolute2.inputs[0])
    tree.links.new(absolute2.outputs[0], multiply.inputs[0])
    tree.links.new(multiply.outputs[0], edge.inputs[0])
    if noisy:
        noise = tree.nodes.new('ShaderNodeTexNoise')
        noise.noise_dimensions = '3D'
        noise.inputs['Scale'].default_value = 4.2
        noise.inputs['Detail'].default_value = 5.0
        noise.inputs['Roughness'].default_value = .78
        noise.location = (-420, -260)
        noise_ramp = tree.nodes.new('ShaderNodeValToRGB')
        noise_ramp.color_ramp.elements[0].position = .28
        noise_ramp.color_ramp.elements[0].color = (0, 0, 0, 1)
        noise_ramp.color_ramp.elements[1].position = .57
        noise_ramp.color_ramp.elements[1].color = (1, 1, 1, 1)
        noise_ramp.location = (-180, -260)
        noisy_alpha = tree.nodes.new('ShaderNodeMath')
        noisy_alpha.operation = 'MULTIPLY'
        noisy_alpha.location = (40, -120)
        tree.links.new(tex.outputs['Generated'], noise.inputs['Vector'])
        tree.links.new(noise.outputs['Fac'], noise_ramp.inputs[0])
        tree.links.new(edge.outputs['Color'], noisy_alpha.inputs[0])
        tree.links.new(noise_ramp.outputs['Color'], noisy_alpha.inputs[1])
        tree.links.new(noisy_alpha.outputs[0], mix.inputs[0])
    else:
        mix.inputs[0].default_value = 1.0
    emission.inputs['Color'].default_value = (*color, 1)
    emission.inputs['Strength'].default_value = strength * .42
    tree.links.new(transparent.outputs[0], mix.inputs[1])
    tree.links.new(emission.outputs[0], mix.inputs[2])
    tree.links.new(edge.outputs['Color'], mix.inputs[0])
    tree.links.new(mix.outputs[0], out.inputs['Surface'])
    m.diffuse_color = (*color, 1)
    m.surface_render_method = 'DITHERED'
    m['effect_layer'] = 'rocket thrust 23'
    return m


def scene_setup():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.name = 'Blender Rocket Thrust 23'
    # Blender 5.3.1 exposes the Eevee engine as BLENDER_EEVEE in this build.
    scene.render.engine = 'BLENDER_EEVEE'
    scene.render.resolution_x = W
    scene.render.resolution_y = H
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = 'PNG'
    scene.render.image_settings.color_mode = 'RGBA'
    scene.render.film_transparent = True
    scene.render.fps = 25
    scene.frame_start, scene.frame_end = 1, COUNT
    scene.view_settings.view_transform = 'AgX'
    scene.view_settings.look = 'AgX - Medium High Contrast'
    world = bpy.data.worlds.new('Transparent FX world')
    world.color = (0, 0, 0)
    scene.world = world

    camera_data = bpy.data.cameras.new('FX orthographic camera')
    camera = bpy.data.objects.new('FX orthographic camera', camera_data)
    scene.collection.objects.link(camera)
    camera.location = (0, 0, 10)
    camera.rotation_euler = (0, 0, 0)
    camera_data.type = 'ORTHO'
    camera_data.ortho_scale = 4.9
    camera_data.lens = 50
    scene.camera = camera

    root = bpy.data.collections.new('Rocket thrust 23 | editable effect')
    scene.collection.children.link(root)
    root['frame_size'] = [W, H]
    root['pivot'] = [4.25, 0]
    root['particle_layer'] = 'PARTICLES | cyan debris'
    return scene, root


def mesh_object(name, vertices, faces, mat, collection, z=0):
    data = bpy.data.meshes.new(name)
    data.from_pydata([(x, y, z0 + z) for x, y, z0 in vertices], [], faces)
    data.update()
    data.materials.append(mat)
    obj = bpy.data.objects.new(name, data)
    collection.objects.link(obj)
    return obj


def polygon(name, points, mat, collection, z=0):
    verts = [(x, y, 0) for x, y in points]
    return mesh_object(name, verts, [tuple(range(len(verts)))], mat, collection, z)


def flame_polygon(frame, layer, mat, collection):
    rng = random.Random(2700 + frame * 31 + layer * 113)
    base = 3.18
    tip = -3.82 - layer * .11
    count = 24
    top = []
    bottom = []
    phase = tau * frame / COUNT
    for i in range(count + 1):
        u = i / count
        x = base + (tip - base) * u
        tail = u
        # The plume is thick away from the throat and contracts into a bright
        # nozzle core. Noise and moving sine bands keep the edge flame-like.
        width = (.18 + 1.03 * tail ** .62) * (1 + .12 * sin(phase * 2 + u * 17 + layer))
        width += .11 * sin(phase * (2.4 + layer * .2) + u * 39 + layer)
        center = .10 * sin(phase * 1.7 + u * 11 + layer) * tail
        center += .045 * sin(phase * 4.1 + u * 47)
        if i in {3, 7, 12, 18, 22}:
            width *= 1.18 + .08 * rng.random()
        top.append((x, center + width))
        bottom.append((x, center - width))
    points = top + list(reversed(bottom))
    return polygon(f'FLAME | layer {layer}', points, mat, collection, z=layer * .012)


def tongue(frame, index, mat, collection):
    rng = random.Random(8000 + frame * 47 + index * 19)
    phase = tau * frame / COUNT
    base = 3.05
    tip = -2.5 - (index % 4) * .35 - rng.random() * .6
    side = -1 if index % 2 else 1
    offset = side * (.13 + (index % 3) * .22)
    points = []
    for i in range(15):
        u = i / 14
        x = base + (tip - base) * u
        swell = (.12 + .45 * u ** .65) * (1 + .1 * sin(phase * 2 + index + u * 20))
        y = offset + side * .12 * sin(phase * 2.2 + index * 1.4 + u * 13) * u
        points.append((x, y + swell))
    for i in range(14, -1, -1):
        u = i / 14
        x = base + (tip - base) * u
        swell = (.12 + .45 * u ** .65) * (1 + .1 * sin(phase * 2 + index + u * 20))
        y = offset + side * .12 * sin(phase * 2.2 + index * 1.4 + u * 13) * u
        points.append((x, y - swell))
    return polygon(f'FLAME | tongue {index}', points, mat, collection, z=.09 + index * .002)


def particle(frame, index, mat, collection):
    rng = random.Random(43000 + frame * 67 + index * 137)
    phase = tau * frame / COUNT
    age = (frame / COUNT * 1.35 + index * .173 + rng.random() * .08) % 1
    x = 2.86 - age * (1.2 + rng.random() * 2.15)
    y = .04 + (rng.random() - .5) * (.25 + age * 1.15)
    y += .22 * sin(phase * 2 + index * 1.7) * age
    size = (.018 + (1 - age) * (.025 + (index % 7 == 0) * .045))
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1, radius=size, location=(x, y, .18 + index * .0005))
    obj = bpy.context.object
    obj.name = f'PARTICLES | spark {index:02d}'
    # Operators link to the active collection; move it under the effect root.
    for c in list(obj.users_collection):
        c.objects.unlink(obj)
    collection.objects.link(obj)
    obj.data.materials.append(mat)
    obj['particle_age'] = age
    obj['particle_layer'] = 'cyan debris'
    return obj


def build_effect(frame, root, mats):
    # Remove only the previous frame's generated geometry. Materials and camera
    # remain stable, which keeps the saved scene easy to inspect.
    for obj in list(root.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    outer, orange, yellow, core, cyan, particle_mat = mats
    flame_polygon(frame, 0, outer, root)
    flame_polygon(frame, 1, orange, root)
    flame_polygon(frame, 2, yellow, root)

    # Blue-white throat and a narrow hot channel provide the cool center the
    # 2-D reference uses, while the outer layers remain orange-red.
    polygon('FLAME | cyan throat', [(3.24, -.22), (2.55, -.17), (1.55, -.11),
                                    (.75, -.07), (1.35, .07), (2.55, .17),
                                    (3.24, .22)], cyan, root, .16)
    polygon('FLAME | white hot core', [(3.20, -.11), (2.55, -.08), (1.45, -.045),
                                       (.45, 0), (1.45, .045), (2.55, .08),
                                       (3.20, .11)], core, root, .18)
    for i in range(7):
        tongue(frame, i, orange if i % 3 else yellow, root)
    for i in range(38):
        particle(frame, i, particle_mat, root)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    scene, root = scene_setup()
    mats = (
        material('FX outer red', (1.0, .025, .001), 1.5),
        material('FX orange flame', (1.0, .13, .003), 2.2),
        material('FX yellow flame', (1.0, .54, .025), 3.1),
        material('FX white hot core', (.56, .87, 1.0), 4.6),
        material('FX cyan throat', (.005, .28, 1.0), 3.8),
        material('FX cyan particles', (.01, .38, 1.0), 5.2, noisy=False),
    )
    for frame in range(1, COUNT + 1):
        build_effect(frame - 1, root, mats)
        scene.frame_set(frame)
        scene.render.filepath = str(OUT / f'blender-thrust23_{frame:04d}.png')
        bpy.ops.render.render(write_still=True)
    # Leave the first frame in the editable file, with all material and object
    # names visible to an artist opening the scene.
    build_effect(0, root, mats)
    scene.frame_set(1)
    bpy.ops.wm.save_as_mainfile(filepath=str(BLEND), compress=True)
    print(f'Blender exhaust frames: {OUT}', flush=True)


if __name__ == '__main__':
    main()
