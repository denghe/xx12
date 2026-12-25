"""Local-space Cycles finishes shared by the modular mining ships."""


def finish(mat, *, turned=False, paint=False, symmetry=1, chipped=False):
    """Modulate color, micro-normal and roughness in local part coordinates."""
    tree = mat.node_tree
    link = tree.links.new
    shader = tree.nodes.get('Principled BSDF')
    shader.location = (710,100)
    tree.nodes.get('Material Output').location = (1030,100)

    def node(kind, x, y):
        n = tree.nodes.new('ShaderNode' + kind)
        n.location = (x,y)
        return n

    xyz = node('TexCoord',-1730,170).outputs['Object']
    if symmetry > 1:
        # Use the same angular period as the modeled blades. The sine/cosine
        # pair keeps the material continuous across the atan2 branch cut.
        split = node('SeparateXYZ',-1710,-230)
        link(xyz,split.inputs[0])
        phase = node('Math',-1510,-230)
        phase.operation = 'ARCTAN2'
        link(split.outputs[1],phase.inputs[0])
        link(split.outputs[2],phase.inputs[1])
        angle = node('Math',-1320,-230)
        angle.operation = 'MULTIPLY'
        link(phase.outputs[0],angle.inputs[0])
        angle.inputs[1].default_value = symmetry
        combine = node('CombineXYZ',-950,150)
        link(split.outputs[0],combine.inputs[0])
        for i,op in enumerate(('SINE','COSINE'),1):
            fold = node('Math',-1130,300-i*190)
            fold.operation = op
            link(angle.outputs[0],fold.inputs[0])
            link(fold.outputs[0],combine.inputs[i])
        xyz = combine.outputs[0]

    if turned:
        tangent = node('Tangent',390,-470)
        tangent.direction_type = 'RADIAL'
        tangent.axis = 'X'
        link(tangent.outputs[0],shader.inputs['Tangent'])
        shader.inputs['Anisotropic'].default_value = .41

    def noise(scale,stretch,y):
        size = node('VectorMath',-755,y)
        size.operation = 'MULTIPLY'
        size.inputs[1].default_value = (stretch,1,1)
        link(xyz,size.inputs[0])
        tex = node('TexNoise',-555,y)
        tex.inputs['Scale'].default_value = scale
        tex.inputs['Detail'].default_value = 3
        link(size.outputs[0],tex.inputs[0])
        return tex.outputs[0]

    def ramp(source, keys, x, y):
        n = node('ValToRGB',x,y)
        link(source,n.inputs[0])
        colors = n.color_ramp.elements
        for i,(where,color) in enumerate(keys):
            e = colors[i] if i<2 else colors.new(where)
            e.position = where
            e.color = (*color,1)
        return n.outputs[0]

    base = mat.diffuse_color[:3]
    def tint(f):
        return tuple(min(1,c*f) for c in base)

    patina = noise(3,3,560) if symmetry > 1 else noise(8,1,560)
    if turned:
        grain = noise(2.4,48,100) if symmetry > 1 else noise(9,14,100)
    else:
        grain = noise(47,1.2,100)
    color = ramp(patina,[(.24,tint(.35)),(.72,tint(1.18)),(.44,tint(.78))],-300,640)
    micro = ramp(grain,[(.28,(.12,.105,.09)),(.68,(1,1,1)),(.38,(.83,.81,.8))],-300,370)
    mix = node('MixRGB',10,550)
    mix.blend_type = 'MULTIPLY'
    mix.inputs[0].default_value = .82 if paint else .54
    link(color,mix.inputs[1])
    link(micro,mix.inputs[2])
    color = mix.outputs[0]
    if paint:
        ao = node('AmbientOcclusion',-240,920)
        ao.samples = 8
        ao.inputs['Distance'].default_value = .115
        dust = ramp(ao.outputs['AO'],[(0,(.09,.043,.025)),(.97,(1,1,1)),(.64,(.54,.42,.37))],10,890)
        stain = node('MixRGB',360,580)
        stain.blend_type = 'MULTIPLY'
        stain.inputs[0].default_value = .91
        link(color,stain.inputs[1])
        link(dust,stain.inputs[2])
        color = stain.outputs[0]
    # Sparse, long abrasion marks in the part's own coordinate system.
    score = noise(3.6 if turned else 86,34 if turned else .095,-340)
    scratches = ramp(score,[(.255,(.95,)*3),(.324,(0,)*3),(.746,(0,)*3),(.788,(.7,)*3)],-265,-325)
    scuff = node('MixRGB',420,265)
    link(scratches,scuff.inputs[0])
    link(color,scuff.inputs[1])
    scuff.inputs[2].default_value = (.065,.05,.038,1) if paint else (.48,.43,.4,1)
    link(scuff.outputs[0],shader.inputs['Base Color'])
    rough = shader.inputs['Roughness'].default_value
    variation = ramp(grain,[(.28,(rough+.21,)*3),(.73,(rough-.095,)*3)],-210,20)
    link(variation,shader.inputs['Roughness'])
    bump = node('Bump',245,-130)
    bump.inputs['Strength'].default_value = .23 if turned else .255
    bump.inputs['Distance'].default_value = .004 if turned else .010
    link(grain,bump.inputs['Height'])
    link(bump.outputs[0],shader.inputs['Normal'])

    if chipped:
        # Only faces created by the bevel modifier use this second finish.
        worn = mat.copy()
        worn.name = mat.name + ' | Exposed edges'
        nodes = worn.node_tree.nodes
        edges = worn.node_tree.links.new
        bsdf = nodes['Principled BSDF']
        chips = nodes.new('ShaderNodeValToRGB')
        chips.label = 'Enamel / primer / exposed alloy'
        chips.location = (685,660)
        edges(nodes[patina.node.name].outputs[0],chips.inputs[0])
        chips.color_ramp.elements[0].position = .405
        chips.color_ramp.elements[0].color = (0,0,0,1)
        chips.color_ramp.elements[1].position = .462
        chips.color_ramp.elements[1].color = (1,1,1,1)
        wear = nodes.new('ShaderNodeMixRGB')
        wear.location = (980,505)
        edges(chips.outputs[0],wear.inputs[0])
        wear.inputs[1].default_value = (.079,.065,.054,1)
        edges(nodes[scuff.name].outputs[0],wear.inputs[2])
        edges(wear.outputs[0],bsdf.inputs['Base Color'])
        bsdf.inputs['Metallic'].default_value = .81
        bsdf.location = (1200,265)
        nodes['Material Output'].location = (1490,265)
        mat['bevel_finish'] = worn


def glazing(mat, transmission, coat=.48):
    glass = mat.node_tree.nodes['Principled BSDF'].inputs
    glass['IOR'].default_value = 1.47
    glass['Coat Weight'].default_value = coat
    glass['Coat Roughness'].default_value = .095
    glass['Transmission Weight'].default_value = transmission
    glass['Thin Wall'].default_value = True


