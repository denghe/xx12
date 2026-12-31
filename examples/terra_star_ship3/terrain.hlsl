// Enhanced terrain pass for Terra Star Ship 3. Only the substrate receives
// TerraEx-style exposed-edge detail: chipped sawtooth
// silhouettes, stepped bright bevel lips, world-space painted ground, and
// an exposure light mask that brightens rock near openings and fades inward.
cbuffer TerrainParams : register(b0) {
    float2 uCxy;
    float2 atlasSize;
    float tileSize;
    float ambientFloor;
    float exposurePeak;
    float layer; // 0: composite, 1: ground, 2: treasure above cracks
    float stride, extrude, variants, columns;
    float2 jewelAtlasSize;
    float jewelSize, jewelStride;
    float jewelExtrude, jewelColumns;
    uint groundColumns, groundSpan;
    float4 jewelTransforms[8]; // inverse rotation / scale, mip bias, unused
    uint4 groundSlots[16]; // four material IDs per register
};
Texture2D atlas : register(t0);
SamplerState atlasSampler : register(s0);
Texture2D<uint> mapData : register(t1);
Texture2D<float> lightMap : register(t2);
SamplerState lightSampler : register(s2);
Texture2D treasures : register(t3);
SamplerState treasureSampler : register(s3);

struct TerrainInstance {
    float2 topLeft : POSITION;
    float2 size : SIZE;
    float2 mapSize : MAPSIZE;
    float2 originCell : ORIGIN;
    float4 misc : PARAMS; // ground mip, cell pixels, jagged fade, treasure mip
};

struct TerrainPixel {
    float4 position : SV_Position;
    float2 cellCoord : TEXCOORD0;
    nointerpolation float2 mapSize : TEXCOORD1;
    nointerpolation float2 originCell : TEXCOORD2;
    nointerpolation float4 misc : TEXCOORD3;
};

TerrainPixel vs(TerrainInstance i, uint id : SV_VertexID) {
    static const float2 corners[4] = { float2(0,0), float2(0,1), float2(1,0), float2(1,1) };
    float2 c = corners[id];
    float2 pos = i.topLeft + c * i.size;
    TerrainPixel o;
    o.position = float4(pos * uCxy + float2(-1, 1), 0, 1);
    o.cellCoord = c * i.mapSize;
    o.mapSize = i.mapSize;
    o.originCell = i.originCell;
    o.misc = i.misc;
    return o;
}

float HashU(uint2 q) {
    uint h = q.x * 374761393u ^ q.y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return float(h & 0xFFFFFFu) / 16777215.0;
}

float VNoise(float2 p) {
    float2 c = floor(p);
    float2 f = p - c;
    f = f * f * (3.0 - 2.0 * f);
    float a = HashU(uint2(max(c, 0.0)));
    float b = HashU(uint2(max(c + float2(1, 0), 0.0)));
    float d = HashU(uint2(max(c + float2(0, 1), 0.0)));
    float e = HashU(uint2(max(c + float2(1, 1), 0.0)));
    return lerp(lerp(a, b, f.x), lerp(d, e, f.x), f.y);
}

// Stepped chip depth (in cell fractions, 24 steps per cell) for one exposed
// edge. Each patch shares a coarse wear amount, neighbouring steps differ like
// TerraEx's chipped rock lips, and corner steps get extra end-grain nicks.
float EdgeCut(int edgeId, float along, uint2 cellWorld, float jagged) {
    int step = clamp(int(floor(along * 24.0)), 0, 23);
    int patch = step / 4;
    uint2 seed = cellWorld * uint2(7u, 11u);
    float coarse = HashU(seed + uint2(patch * 13u + edgeId * 29u, patch * 5u + edgeId * 17u + 3u));
    float fine = HashU(seed + uint2(step * 17u + edgeId * 37u, step * 3u + edgeId * 23u + 5u));
    float depthSteps = 0.9 + 1.5 * coarse + 1.0 * fine;
    if (coarse > 0.74) depthSteps += 1.25;
    if (step == 0 || step == 23) depthSteps += 0.8;
    depthSteps = min(depthSteps, 4.4);
    return depthSteps / 24.0 * jagged;
}

float2 JewelUV(float2 local, float2 start, float2 rot) {
    float2 p = local - .5;
    float2 q = float2(dot(p, rot), dot(p, float2(-rot.y, rot.x)));
    return (start + saturate(q + .5) * jewelSize) / jewelAtlasSize;
}

float4 ps(TerrainPixel i) : SV_Target {
    float2 mapSize = max(i.mapSize, 1.0);
    int2 cell = clamp(int2(floor(i.cellCoord)), int2(0, 0), int2(mapSize) - 1);
    uint id = mapData.Load(int3(cell, 0));
    if (id == 65535u) return 0;

    uint2 origin = uint2(id % uint(variants), id / uint(columns));
    float2 localUV = i.cellCoord - float2(cell);

    // One overlapping texel per side keeps the filtered depth continuous
    // across chunk boundaries. Both layers use the same smooth falloff.
    float2 lightUV = (i.cellCoord + 1.0) / (mapSize + 2.0);
    float distance01 = lightMap.SampleLevel(lightSampler, lightUV, 0).r;
    float fade = 1.0 - distance01;
    float exposure = fade * fade * fade * fade * (1.0 + 4.0 * distance01);
    float ambient = lerp(ambientFloor, exposurePeak, exposure);
    float4 jewel = 0;
    if (layer != 1) {
        uint2 slot = uint2(origin.y % uint(jewelColumns), origin.y / uint(jewelColumns));
        float2 start = slot * jewelStride + jewelExtrude;
        float3 pose = jewelTransforms[origin.x].xyz;
        float lod = i.misc.w + pose.z;
        jewel = treasures.SampleLevel(treasureSampler, JewelUV(localUV, start, pose.xy), lod);
        jewel.rgb *= ambient;
        // Contact shadow stays on the ground when the jewel lifts off.
        float2 shadowUV = JewelUV(localUV - float2(1.5, 3) / 64.0, start, pose.xy);
        float shadow = treasures.SampleLevel(treasureSampler, shadowUV, lod).a;
        jewel.a += (1.0 - jewel.a) * shadow * 0.56;
        if (layer == 2) return jewel;
    }
    uint2 worldCell = uint2(int2(i.originCell) + cell);
    uint ground = groundSlots[origin.y / 4][origin.y % 4];
    uint2 frame = uint2(ground % groundColumns, ground / groundColumns);
    uint2 phase = uint2(worldCell.x + worldCell.y / groundSpan, worldCell.y) % groundSpan;
    float2 offset = (phase + saturate(localUV)) * tileSize;
    float2 uv = (frame * stride + extrude + offset) / atlasSize;
    float3 baseRgb = atlas.SampleLevel(atlasSampler, uv, i.misc.x).rgb;
    if (origin.y == 1) baseRgb *= 0.5; // recessed cave floor

    int edges = int((id % uint(columns)) / uint(variants));
    // Keep the original 24-step scale for chipped edges only.
    int2 localPix = clamp(int2(floor(localUV * 24.0)), int2(0, 0), int2(23, 23));
    uint2 npix = worldCell * 24u + uint2(localPix);

    // Chipped jagged silhouette and distance to the carved lip.
    float jagged = saturate(i.misc.z);
    float minEdge = 10.0;
    float topD = 10.0, bottomD = 10.0, leftD = 10.0, rightD = 10.0;
    if (edges & 1) {
        topD = localUV.y - EdgeCut(0, localUV.x, worldCell, jagged);
        minEdge = min(minEdge, topD);
    }
    if (edges & 2) {
        bottomD = (1.0 - localUV.y) - EdgeCut(1, localUV.x, worldCell, jagged);
        minEdge = min(minEdge, bottomD);
    }
    if (edges & 4) {
        leftD = localUV.x - EdgeCut(2, localUV.y, worldCell, jagged);
        minEdge = min(minEdge, leftD);
    }
    if (edges & 8) {
        rightD = (1.0 - localUV.x) - EdgeCut(3, localUV.y, worldCell, jagged);
        minEdge = min(minEdge, rightD);
    }
    float alpha = 1.0;
    if (edges) alpha = saturate(minEdge * 64.0 / 1.4);

    // Broad, continuous variations leave fine detail to the painted texture.
    float3 grainColor = baseRgb * (0.88 + 0.24 * VNoise((worldCell + localUV) * 0.63));

    float3 color = grainColor * ambient * float3(1.03, 1.00, 0.95);

    if (edges) {
        const float bevelWidth = 0.17;
        float depth = saturate(minEdge / bevelWidth);
        float lip = 1.0 - depth;

        // Chipped splits in the lip: patchy spacing, dark tips cut inward.
        float wear = VNoise(float2(npix) * 0.16 + 31.0);
        float density = lerp(0.07, 0.36, smoothstep(0.24, 0.78, wear));
        float split = saturate(1.0 - HashU(npix + uint2(79u, 79u)) / density);
        if (split > 0.0 && depth < 0.008) alpha = 0.0;

        // Stepped facet relief quantized into bright lip bands.
        float face = VNoise((float2(npix) + 0.5) * 0.32 + 11.0);
        float facet = smoothstep(0.28, 0.72, face);
        float relief = lip * (0.40 + 0.60 * lip) * (0.52 + 0.48 * facet);
        float band = floor(relief * 8.0 + 0.5) / 8.0;

        // Bright exposed rim: keep the material hue but lift toward a cool
        // highlight on the outer bands, then darken split grooves.
        float3 highlight = float3(1.02, 1.07, 1.18);
        float3 bevel = lerp(grainColor * (0.90 + 0.72 * band),
                            highlight * (0.86 + 0.62 * band), band * 0.58);
        if (split > 0.0) {
            float cut = 0.62 * split * split;
            bevel *= lerp(0.06, 1.0, smoothstep(cut, cut + 0.18, depth));
        }

        // Directional edge light from the upper-left, softened so top-facing
        // lips are brightest and bottom-facing lips still read as bevels.
        float wTop = (edges & 1) ? saturate(1.0 - topD / bevelWidth) : 0.0;
        float wLeft = (edges & 4) ? saturate(1.0 - leftD / bevelWidth) : 0.0;
        float wRight = (edges & 8) ? saturate(1.0 - rightD / bevelWidth) : 0.0;
        float wBottom = (edges & 2) ? saturate(1.0 - bottomD / bevelWidth) : 0.0;
        float dir = max(max(wTop, wLeft * 0.78), max(wRight * 0.58, wBottom * 0.46));
        bevel *= lerp(0.62, 1.20, dir) * lerp(0.84, 1.04, exposure);
        color = lerp(color, bevel, 1.0 - smoothstep(0.64, 0.97, depth));
    }

    return jewel + (1.0 - jewel.a) * float4(color * alpha, alpha);
}
