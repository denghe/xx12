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

// Increment this whenever terrain.hlsl changes. It is rendered as a small
// V## badge in the upper-left of the terrain pass so captures identify the
// shader binary that produced them.
static const uint TERRAIN_SHADER_VERSION = 23u;
Texture2D atlas : register(t0);
SamplerState atlasSampler : register(s0);
Texture2D<uint> mapData : register(t1);
Texture2D<float> lightMap : register(t2);
SamplerState lightSampler : register(s2);
Texture2D treasures : register(t3);
SamplerState treasureSampler : register(s3);
Texture2D<uint> edgeMap : register(t4);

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

// A continuous, segmented color fissure for one exposed edge. The target
// depth is interpolated between neighboring segment values, so the crack
// wanders along the rim without turning into independent square pixels.
float CrackNode(int edgeId, int node, uint2 cellWorld, float jagged) {
    uint2 seed = cellWorld * uint2(37u, 53u)
               + uint2(uint(edgeId) * 97u + uint(node) * 17u,
                       uint(edgeId) * 43u + uint(node) * 29u + 11u);
    return lerp(0.018, 0.092, HashU(seed)) * (0.72 + 0.28 * jagged);
}

float EdgeCrack(int edgeId, float along, float rawDistance, uint2 cellWorld, float jagged) {
    float segmentPos = along * 8.0;
    int segment = clamp(int(floor(segmentPos)), 0, 7);
    float segmentT = smoothstep(0.08, 0.92, frac(segmentPos));
    float targetA = CrackNode(edgeId, segment, cellWorld, jagged);
    float targetB = CrackNode(edgeId, segment + 1, cellWorld, jagged);
    float target = lerp(targetA, targetB, segmentT);
    uint2 seed = cellWorld * uint2(37u, 53u)
               + uint2(uint(edgeId) * 97u + uint(segment) * 17u,
                       uint(edgeId) * 43u + uint(segment) * 29u + 11u);
    float width = lerp(0.012, 0.028, HashU(seed + uint2(71u, 113u)));
    float groove = 1.0 - smoothstep(width * 0.35, width * 1.45,
                                    abs(rawDistance - target));
    float branchTarget = target + lerp(0.028, 0.070,
                                       HashU(seed + uint2(131u, 19u)));
    float branch = 1.0 - smoothstep(width * 0.28, width * 1.25,
                                    abs(rawDistance - branchTarget));
    return max(groove, branch * 0.34) * saturate(jagged + 0.25);
}

// A cell with one exposed side still needs a visible diagonal facet at the
// side's endpoints. Adjacent cells can carry the perpendicular edge bit, so
// waiting for a two-bit TileIndex leaves outside corners completely plain.
float EndpointFacet(float along, float distance) {
    float fromEnd = min(along, 1.0 - along);
    float endMask = 1.0 - smoothstep(0.008, 0.12, fromEnd);
    float edgeMask = 1.0 - smoothstep(-0.008, 0.11, distance);
    float diagonal = distance + fromEnd * 0.66;
    return endMask * edgeMask * (1.0 - smoothstep(0.008, 0.10, diagonal));
}

// A real corner plane spans the two exposed sides. Its diagonal distance is
// the sum of the two inward rectangular distances, so the whole triangular
// turn is visible inside the cell instead of being reduced to a thin edge.
float CornerLip(float a, float b) {
    return 1.0 - smoothstep(0.02, 0.78, max(a, 0.0) + max(b, 0.0));
}

bool SolidTile(uint id) {
    return id != 65535u && id / uint(columns) > 1u;
}

// A straight boundary has two solid and two empty cells around a grid vertex.
// A real convex or concave turn has one or three. Restricting the facet to
// those topologies prevents a long straight ledge from becoming a broad
// diagonal wedge.
float TurnCorner(float2 localUV, float2 vertex, uint a, uint b, uint c, uint d) {
    uint count = uint(SolidTile(a)) + uint(SolidTile(b))
               + uint(SolidTile(c)) + uint(SolidTile(d));
    if (count != 1u && count != 3u) return 0.0;
    float2 delta = abs(localUV - vertex);
    // Manhattan distance from the vertex forms a triangular facet. max()
    // would make the old square patch visible again.
    return 1.0 - smoothstep(0.015, 0.42, delta.x + delta.y);
}

uint VersionGlyphRow(uint glyph, uint row) {
    // 5x7 glyphs: V, and decimal digits 0-9.
    if (glyph == 0u) {
        static const uint rows[7] = {17u, 17u, 17u, 17u, 10u, 10u, 4u};
        return rows[row];
    }
    uint digit = glyph - 1u;
    static const uint digits[10][7] = {
        {14u, 17u, 19u, 21u, 25u, 17u, 14u},
        {4u, 12u, 4u, 4u, 4u, 4u, 14u},
        {14u, 17u, 1u, 2u, 4u, 8u, 31u},
        {30u, 1u, 1u, 14u, 1u, 1u, 30u},
        {2u, 6u, 10u, 18u, 31u, 2u, 2u},
        {31u, 16u, 16u, 30u, 1u, 1u, 30u},
        {14u, 16u, 16u, 30u, 17u, 17u, 14u},
        {31u, 1u, 2u, 4u, 8u, 8u, 8u},
        {14u, 17u, 17u, 14u, 17u, 17u, 14u},
        {14u, 17u, 17u, 15u, 1u, 1u, 14u}
    };
    return digits[min(digit, 9u)][row];
}

float4 ApplyShaderVersionBadge(float4 result, float2 screenPosition) {
    float screenWidth = 2.0 / uCxy.x;
    float scale = max(1.0, floor(screenWidth / 640.0));
    float2 q = (screenPosition - float2(4.0, 3.0) * scale) / scale;
    bool inBadge = q.x >= 0.0 && q.x < 22.0 && q.y >= 0.0 && q.y < 10.0;
    if (!inBadge) return result;

    int2 p = int2(floor(q));
    bool border = p.x == 0 || p.x == 21 || p.y == 0 || p.y == 9;
    float3 badgeColor = border ? float3(0.18, 0.82, 1.0) : float3(0.015, 0.025, 0.055);
    int glyphX = p.x - 2;
    if (glyphX >= 0 && glyphX < 18 && p.y >= 1 && p.y <= 7) {
        uint glyph = uint(glyphX / 6);
        uint localX = uint(glyphX % 6);
        uint row = uint(p.y - 1);
        uint version = TERRAIN_SHADER_VERSION % 100u;
        uint value = glyph == 0u ? 0u : (glyph == 1u ? version / 10u : version % 10u);
        uint rowBits = VersionGlyphRow(glyph == 0u ? 0u : value + 1u, row);
        if (localX < 5u && (rowBits & (1u << (4u - localX))) != 0u)
            badgeColor = float3(0.72, 0.96, 1.0);
    }
    result.rgb = badgeColor;
    result.a = 1.0;
    return result;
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
    // Exposed cells always remain fully opaque. The edge profile below is a
    // color treatment only, so the visible rectangle agrees with collision
    // and digging even when the ship is reduced to a few pixels.
    const float alpha = 1.0;
    // Keep the visual lip at a stable screen width as the camera zooms. The
    // cell remains a full opaque quad; this value only controls RGB blending.
    const float bevelWidth = 0.12;
    float rawMinEdge = 10.0;
    float topRaw = 10.0, bottomRaw = 10.0, leftRaw = 10.0, rightRaw = 10.0;
    if (edges & 1) {
        topRaw = localUV.y;
        rawMinEdge = min(rawMinEdge, topRaw);
    }
    if (edges & 2) {
        bottomRaw = 1.0 - localUV.y;
        rawMinEdge = min(rawMinEdge, bottomRaw);
    }
    if (edges & 4) {
        leftRaw = localUV.x;
        rawMinEdge = min(rawMinEdge, leftRaw);
    }
    if (edges & 8) {
        rightRaw = 1.0 - localUV.x;
        rawMinEdge = min(rawMinEdge, rightRaw);
    }
    float cornerLip = 0.0;
    float turnLip = 0.0;
    float endpointLip = 0.0;
    float cornerSlope = 0.5;
    if ((edges & 5) == 5) {
        float lip = CornerLip(topRaw, leftRaw);
        if (lip > cornerLip) cornerSlope = saturate(0.5 + (topRaw - leftRaw) * 3.0);
        cornerLip = max(cornerLip, lip);
    }
    if (edges & 1) endpointLip = max(endpointLip, EndpointFacet(localUV.x, topRaw));
    if (edges & 2) endpointLip = max(endpointLip, EndpointFacet(localUV.x, bottomRaw));
    if (edges & 4) endpointLip = max(endpointLip, EndpointFacet(localUV.y, leftRaw));
    if (edges & 8) endpointLip = max(endpointLip, EndpointFacet(localUV.y, rightRaw));
    if ((edges & 9) == 9) {
        float lip = CornerLip(topRaw, rightRaw);
        if (lip > cornerLip) cornerSlope = saturate(0.5 + (topRaw - rightRaw) * 3.0);
        cornerLip = max(cornerLip, lip);
    }
    if ((edges & 6) == 6) {
        float lip = CornerLip(bottomRaw, leftRaw);
        if (lip > cornerLip) cornerSlope = saturate(0.5 + (bottomRaw - leftRaw) * 3.0);
        cornerLip = max(cornerLip, lip);
    }
    if ((edges & 10) == 10) {
        float lip = CornerLip(bottomRaw, rightRaw);
        if (lip > cornerLip) cornerSlope = saturate(0.5 + (bottomRaw - rightRaw) * 3.0);
        cornerLip = max(cornerLip, lip);
    }

    // A convex turn can be split across two diagonal tiles. For example, the
    // current tile's bottom edge and the lower-left tile's right edge meet at
    // the current tile's bottom-left vertex. The halo lets this relation work
    // even when the two tiles belong to different chunk textures.
    // The corner topology uses the halo's direct tile IDs. The current map is
    // still authoritative for the center tile and the material lookup.
    uint centerId = edgeMap.Load(int3(cell + int2(1, 1), 0));
    uint westTile = edgeMap.Load(int3(cell + int2(0, 1), 0));
    uint eastTile = edgeMap.Load(int3(cell + int2(2, 1), 0));
    uint northTile = edgeMap.Load(int3(cell + int2(1, 0), 0));
    uint southTile = edgeMap.Load(int3(cell + int2(1, 2), 0));
    uint nwTile = edgeMap.Load(int3(cell + int2(0, 0), 0));
    uint neTile = edgeMap.Load(int3(cell + int2(2, 0), 0));
    uint swTile = edgeMap.Load(int3(cell + int2(0, 2), 0));
    uint seTile = edgeMap.Load(int3(cell + int2(2, 2), 0));
    uint c = centerId, w = westTile, n = northTile, nw = nwTile;
    uint e = eastTile, ne = neTile, s = southTile, sw = swTile, se = seTile;
    float2 turnVertex = float2(0, 0);
    float turnTL = TurnCorner(localUV, float2(0, 0), nw, n, w, c);
    float turnTR = TurnCorner(localUV, float2(1, 0), n, ne, c, e);
    float turnBL = TurnCorner(localUV, float2(0, 1), w, c, sw, s);
    float turnBR = TurnCorner(localUV, float2(1, 1), c, e, s, se);
    turnLip = turnTL;
    if (turnTR > turnLip) { turnLip = turnTR; turnVertex = float2(1, 0); }
    if (turnBL > turnLip) { turnLip = turnBL; turnVertex = float2(0, 1); }
    if (turnBR > turnLip) { turnLip = turnBR; turnVertex = float2(1, 1); }
    // Broad, continuous variations leave fine detail to the painted texture.
    float3 grainColor = baseRgb * (0.88 + 0.24 * VNoise((worldCell + localUV) * 0.63));

    float3 color = grainColor * ambient * float3(1.03, 1.00, 0.95);

    if (edges) {
        // The lip width follows the rectangular cell boundary. EdgeCut is
        // reserved for the dark crack's wandering depth and cannot spread a
        // bright color block across the whole exposed cell.
        float depth = saturate(rawMinEdge / bevelWidth);
        float lip = 1.0 - depth;

        // Stepped facet relief quantized into bright lip bands.
        float face = VNoise((float2(npix) + 0.5) * 0.32 + 11.0);
        float facet = smoothstep(0.28, 0.72, face);
        float relief = lip * (0.40 + 0.60 * lip) * (0.52 + 0.48 * facet);
        float band = floor(relief * 8.0 + 0.5) / 8.0;

        // Bright exposed rim: derive the light from the actual material so
        // the fracture reads as a colored bevel instead of a white opening.
        float3 rimBase = grainColor * ambient;
        float3 highlight = saturate(lerp(rimBase * (1.34 + 0.40 * exposure),
                                         float3(1.0, 0.97, 0.88), 0.86)
                                    + float3(0.025, 0.025, 0.025));
        float3 bevel = lerp(rimBase * (0.68 + 0.18 * band),
                            highlight * (0.92 + 0.24 * band), band * 0.62);
        float edgeCrack = 0.0;
        if (edges & 1) edgeCrack = max(edgeCrack,
            EdgeCrack(0, localUV.x, topRaw, worldCell, jagged));
        if (edges & 2) edgeCrack = max(edgeCrack,
            EdgeCrack(1, localUV.x, bottomRaw, worldCell, jagged));
        if (edges & 4) edgeCrack = max(edgeCrack,
            EdgeCrack(2, localUV.y, leftRaw, worldCell, jagged));
        if (edges & 8) edgeCrack = max(edgeCrack,
            EdgeCrack(3, localUV.y, rightRaw, worldCell, jagged));
        float3 crackColor = saturate(rimBase * 0.025 + float3(0.004, 0.005, 0.008));
        bevel = lerp(bevel, crackColor, edgeCrack * 0.98);

        // The corner is a single diagonal plane. It deliberately overrides
        // both straight-edge strips in this triangular area, which removes the
        // square overlap and produces the sloped transition at a turn.
        if (cornerLip > 0.0 || turnLip > 0.0) {
            float cornerNoise = VNoise(float2(npix) * 0.24 + 47.0);
            float cornerLight = smoothstep(0.18, 0.82, cornerNoise);
            float3 cornerDark = crackColor * (0.78 + 0.16 * cornerLight);
            float3 cornerBright = highlight * (0.98 + 0.24 * cornerLight);
            float3 cornerBevel = lerp(cornerDark, cornerBright,
                                      0.20 + 0.64 * cornerSlope);
            bevel = lerp(bevel, cornerBevel, max(cornerLip, turnLip));
        }

        if (endpointLip > 0.0) {
            float endpointNoise = smoothstep(0.16, 0.84,
                                             VNoise(float2(npix) * 0.27 + 83.0));
            float3 endpointBevel = lerp(crackColor * 0.72,
                                        highlight * (0.92 + 0.22 * endpointNoise),
                                        0.38 + 0.38 * endpointNoise);
            bevel = lerp(bevel, endpointBevel, endpointLip * 0.92);
        }

        // Directional edge light from the upper-left, softened so top-facing
        // lips are brightest and bottom-facing lips still read as bevels.
        float wTop = (edges & 1) ? saturate(1.0 - topRaw / bevelWidth) : 0.0;
        float wLeft = (edges & 4) ? saturate(1.0 - leftRaw / bevelWidth) : 0.0;
        float wRight = (edges & 8) ? saturate(1.0 - rightRaw / bevelWidth) : 0.0;
        float wBottom = (edges & 2) ? saturate(1.0 - bottomRaw / bevelWidth) : 0.0;
        float dir = max(max(wTop, wLeft * 0.78), max(wRight * 0.58, wBottom * 0.46));
        bevel *= lerp(0.62, 1.20, dir) * lerp(0.84, 1.04, exposure);
        float rimBlend = max(1.0 - smoothstep(0.02, 0.98, depth),
                             max(max(cornerLip, turnLip), endpointLip) * 0.68);
        color = lerp(color, bevel, rimBlend);
    }

    // A turn can belong to a solid tile whose own TileIndex has no exposed
    // side: its neighboring tiles carry the two sides that form the turn. Keep
    // this pass outside if (edges) so the corner plane is actually rendered.
    if (turnLip > 0.0) {
        float2 turnDelta = abs(localUV - turnVertex);
        float turnDistance = turnDelta.x + turnDelta.y;
        float turnNoise = smoothstep(0.16, 0.84,
                                     VNoise(float2(npix) * 0.23 + 139.0));
        float3 turnBase = grainColor * ambient;
        float3 turnHighlight = saturate(lerp(turnBase * (1.28 + 0.32 * exposure),
                                             float3(1.0, 0.97, 0.90), 0.88)
                                        + float3(0.02, 0.02, 0.025));
        float3 turnDark = saturate(turnBase * 0.035 + float3(0.004, 0.005, 0.008));
        float innerLight = saturate(1.0 - turnDistance / 0.46);
        float3 turnPlane = lerp(turnBase * 0.22, turnHighlight,
                                0.22 + 0.42 * turnNoise + 0.28 * innerLight);
        float rimPosition = 0.35 + (turnNoise - 0.5) * 0.045;
        float brightRim = 1.0 - smoothstep(0.008, 0.030,
                                           abs(turnDistance - rimPosition));
        float crackPosition = 0.20 + (1.0 - turnNoise) * 0.045;
        float fissure = 1.0 - smoothstep(0.008, 0.026,
                                         abs(turnDistance - crackPosition));
        turnPlane = lerp(turnPlane, turnHighlight, brightRim * 0.96);
        turnPlane = lerp(turnPlane, turnDark, fissure * 0.94);
        color = lerp(color, turnPlane, turnLip * 0.94);
    }

    float4 result = jewel + (1.0 - jewel.a) * float4(color * alpha, alpha);
    return ApplyShaderVersionBadge(result, i.position.xy);
}
