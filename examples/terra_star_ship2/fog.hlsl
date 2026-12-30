// Terra Star fog of war. Drawn as a full-screen pass after terrain / star
// chart and before the ship. Unexplored cells stay dark under drifting cloud
// layers; cells revealed by the ship's vision are transparent. The explored
// bitmap has one bit per 4x4-cell block, packed 8 blocks per byte along X; the
// R8 mask texture is width/32 by height/4 blocks. Point loads plus smooth
// noise domain warping turn the block edge into wispy cloud contours.
cbuffer FogParams : register(b0) {
    float2 worldStart, worldEnd;
    float cellsPerPixel, cellsPerBlock, maskSize, worldWidth, time, reserved[3];
};
Texture2D<float> fogMask : register(t0);
Texture2D<float4> lattice : register(t1);
SamplerState wrapSampler : register(s1);

float4 vs(uint id : SV_VertexID) : SV_Position {
    float2 p = float2((id << 1) & 2, id & 2);
    return float4(p * float2(2, -2) + float2(-1, 1), 0, 1);
}

// Four independent periodic noise fields from one lattice texture.
float4 noise4(float2 p) {
    float2 f = frac(p);
    float2 uv = floor(p) + f*f*(3-2*f) + .5;
    return lattice.SampleLevel(wrapSampler, uv / 256, 0) * 2 - 1;
}

float exploredAt(float2 cell) {
    if (cell.x < 0 || cell.y < 0 || cell.x >= worldWidth || cell.y >= worldWidth) return 0;
    int2 block = clamp(int2(floor(cell / cellsPerBlock)), int2(0, 0), int2(maskSize - 1, maskSize - 1));
    uint bits = uint(fogMask.Load(int3(block.x >> 3, block.y, 0)).r * 255.0 + .5);
    return float((bits >> (block.x & 7)) & 1);
}

float4 ps(float4 pos : SV_Position) : SV_Target {
    float2 cell = (pos.xy - worldStart) * cellsPerPixel;

    // Zoom-adaptive cloud frequencies: pick feature sizes in screen pixels
    // (not fixed world cells) so wisps stay legible from the mining view to
    // the star chart. The warp still shifts the mask in world cells, keeping
    // the same organic silhouette around the ship at every zoom.
    float warpScale = max(1.5, 90.0 * cellsPerPixel);
    float2 flow = float2(time * .035, time * -.026);
    float2 p = cell / warpScale;
    float4 n1 = noise4(p + flow);
    float4 n2 = noise4(p * 2.37 + n1.yx * .8 - flow * 1.6);
    float2 warp = float2(n1.y + .55*n2.x, n2.y - .5*n1.x + .35*n2.z) * min(cellsPerBlock * 1.25, 6.0);
    float2 q = cell + warp;

    // Soften the binary block edge with a small diamond kernel. Center weighted
    // half, four neighbours an eighth each: roughly a 4-cell feather.
    float m = .5 * exploredAt(q)
            + .125 * (exploredAt(q + float2(4, 0)) + exploredAt(q - float2(4, 0))
                    + exploredAt(q + float2(0, 4)) + exploredAt(q - float2(0, 4)));
    float clear = smoothstep(.12, .86, m);
    if (clear >= .997) discard;
    float fog = 1 - clear;

    // Opaque cloud body. Deeper folds are nearly black; lit ridges carry cold
    // blue and a touch of violet, echoing the boundary nebula palette.
    float cloudScale = max(3.0, 230.0 * cellsPerPixel);
    float2 cp = cell / cloudScale;
    float4 c1 = noise4(cp + flow * .35);
    float4 c2 = noise4(cp * 2.61 + c1.zw * .9 - flow * .65);
    float4 c3 = noise4(cp * 5.4 + c2.xy * .7 + flow * 1.4);
    float density = saturate(.42 + .40*c1.x + .27*c2.y + .12*c3.z);
    float wisp = exp2(-abs(c1.y + .45*c2.z + .12) * 4.5);
    float fold = exp2(-abs(c2.x - .35*c1.z) * 9.0);
    float ribbon = exp2(-abs(c3.x + .35*c1.w - .12) * 12.0);
    const float3 abyss = float3(4, 6, 15) / 255;
    const float3 cold = float3(15, 27, 58) / 255;
    const float3 glowC = float3(55, 98, 156) / 255;
    const float3 violet = float3(74, 43, 126) / 255;
    float3 col = lerp(abyss, cold, density * density);
    col += glowC * (wisp * .62 + fold * .22) * (.30 + .70 * density);
    col = lerp(col, violet, saturate(.20 + .45*c1.w) * density * .40);
    col += float3(28, 65, 116) / 255 * ribbon * (.12 + .30 * density);
    // Faint luminous rim where the fog gives way to known space.
    float rim = smoothstep(.02, .52, m) * (1 - smoothstep(.38, .94, m));
    col += glowC * rim * .35;

    float alpha = saturate(fog * (1.12 + .16 * density));
    return float4(col * alpha, alpha);
}
