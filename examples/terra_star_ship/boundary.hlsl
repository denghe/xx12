// Terra Star sky. The terrain and brush are drawn over this pass.
cbuffer SkyParams : register(b0) {
    float2 worldStart, worldEnd;
    float2 skyOffset, invTextureSize;
    float cellsPerPixel, worldWidth, cloudDepth, time;
};
Texture2D stars : register(t0);
Texture2D lattice : register(t1);
SamplerState linearWrap : register(s0);

float4 vs(uint id : SV_VertexID) : SV_Position {
    float2 p = float2((id << 1) & 2, id & 2);
    return float4(p * float2(2, -2) + float2(-1, 1), 0, 1);
}

// Interpolate four independent, periodic noise fields with one texture read.
float4 noise4(float2 p) {
    float2 f = frac(p);
    float2 uv = floor(p) + f*f*(3-2*f) + .5;
    return lattice.SampleLevel(linearWrap, uv / 256, 0) * 2 - 1;
}

// Warp successive octaves to fold the edges of the clouds into wisps.
float4 clouds(float2 p, float t) {
    const float2x2 turn = float2x2(1.76, -1.32, 1.32, 1.76);
    float4 a = noise4(p + t * float2(.024, -.012));
    p = mul(turn, p) + .82*a.zw;
    float4 b = noise4(p + t * float2(-.03, .018));
    p = mul(turn, p) + .72*b.yx;
    float4 c = noise4(p);
    float4 d = noise4(mul(turn, p) + .64*c.xz);
    return a + .56*b + .32*c + .18*d;
}

// Slow travelling waves. Cross-fade between world-space wavelengths so the
// same filament isn't travelling thousands of screen pixels/s in close-ups.
float4 current(float s, float t) {
    return noise4(float2(s - t*.095, t*.07)) + .38*noise4(float2(3.63*s + t*.16, 16 + t*.13));
}

float4 ps(float4 pos : SV_Position) : SV_Target {
    // Subtract in screen space first: the far rim stays sharp even at 80 px/cell.
    float2 axis = min(pos.xy - worldStart, worldEnd - pos.xy);
    float edge = min(axis.x, axis.y);
    float d = edge * cellsPerPixel;
    const float3 abyss = float3(1, 2, 8) / 255;
    if (edge < -48) return float4(abyss, 1);
    float3 sky = stars.SampleLevel(linearWrap, pos.xy * invTextureSize + skyOffset, 0).rgb;
    if (d >= cloudDepth) return float4(sky, 1);

    float2 p = (pos.xy - worldStart) * cellsPerPixel;
    float2 uv = saturate(p / worldWidth);
    float violet = smoothstep(.16, .88, .39*uv.x + .61*uv.y);
    float3 plasma = lerp(float3(.07,.64,1), float3(.54,.16,1), violet);
    float3 ice = lerp(float3(.49,.96,1), float3(.76,.62,1), violet);

    // A wider bend in the diffuse light gathers gas around each corner.
    // Round only a few pixels of the bright trace at chart scale.
    float gap = abs(axis.x-axis.y);
    float corner = saturate(1 - gap*cellsPerPixel / 3500);
    float bend = min(24, 1700/cellsPerPixel);
    float rim = edge - .25*bend * pow(saturate(1-gap/bend), 2);
    float distancePx = abs(rim);
    float halo = exp2(-distancePx / 5) * (1-smoothstep(24, 48, distancePx));
    float core = 1-smoothstep(.30, 1.24, distancePx);
    float medium = 1-smoothstep(1, 13, cellsPerPixel);
    float fine = 1-smoothstep(.08, .9, cellsPerPixel);
    float s = p.x + .91*p.y;
    float4 flow = current(s/980, time);
    if (medium > 0) flow = lerp(flow, current(s/85, time), medium);
    if (fine > 0) flow = lerp(flow, current(s/7, time), fine);
    float pulse = saturate(.5 + .52*flow.z + .15*corner);
    float3 light = plasma * ((.19+.55*pulse)*halo + .37*exp2(-distancePx/1.35));
    light += ice * (1.32 * core);
    if (edge < 0) return float4(abyss + light, 1);

    float4 gas = clouds(p/1190, time*.34);
    // Resolve smaller eddies as we zoom in. Suppress subpixel turbulence on M.
    float4 detail = gas;
    if (cellsPerPixel < 32) {
        float4 eddies = clouds(p/84 + gas.zw, time*.52);
        detail = lerp(detail, eddies, 1-smoothstep(2,32,cellsPerPixel));
        gas = lerp(gas, .79*gas + .66*eddies, medium);
    }
    if (cellsPerPixel < 2) {
        float4 eddies = clouds(p/6 + gas.yz, time*.72);
        detail = lerp(detail, eddies, 1-smoothstep(.12,2,cellsPerPixel));
        gas = lerp(gas, .76*gas + .62*eddies, fine);
    }
    if (cellsPerPixel < .16)
        detail = lerp(detail, clouds(p/.48 + gas.xy, time), 1-smoothstep(.02,.16,cellsPerPixel));

    float depth = saturate(d/cloudDepth);
    float cloud = 1-smoothstep(.04, .94, depth - .19*gas.x - .18*corner*corner);
    cloud *= 1-smoothstep(.68, 1, depth);
    float density = saturate(.43 + .47*gas.y + .24*detail.z);
    float folds = exp2(-abs(gas.x + .34*gas.w + depth*1.4 - .35 + .24*detail.y)*6);
    float thread = exp2(-abs(detail.x + .64*gas.z)*14);
    float3 tint = lerp(float3(.29,.059,.58), plasma, saturate(.44 + .52*gas.z));
    float3 color = lerp(abyss, sky, .38 + .62*smoothstep(.02, .96, depth));
    color += cloud * (tint * (.082 + .48*density*density) + ice * ((.32*folds + .16*thread)*density));

    // Thin arcs fan out into the nebula from a continuous, pixel-wide core.
    float width = clamp(256/cellsPerPixel, 6, 94);
    float band = rim / width;
    float arc = band - .38 + .24*flow.x + .063*detail.x;
    float strand = band - .15 + .12*flow.y + .031*detail.z;
    float stream = exp2(-abs(arc)*min(width, 49)) + .76*exp2(-abs(strand)*min(width, 62));
    color += plasma * exp2(-abs(band)*2) * (.11 + .27*density + .12*pulse);
    color += ice * (stream*(.14 + .53*pulse) + .24*halo*density);
    return float4(lerp(abyss, color, saturate(rim+1)) + light, 1);
}
