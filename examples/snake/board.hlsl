// The CPU supplies animation frames and connectivity, never gameplay state to update.
cbuffer Params : register(b0) {
    float2 origin, extent;
    float exposure, phase, pulse, redPulse;
    float radiusScale, power, aura, width;
    float glow, wave, evolution, sceneScale;
    uint foodReach, liveReach, stage, bodyLength;
    uint sparkCell, sparkFrame;
    float skinScale, padding;
};
struct Paint {
    uint kind, value, row, frame;
    uint turn, field, broken, skinId;
    float2 offset;
    float pivot;
    uint edible;
    float4 delta;
};
static const uint body = 1, tree = 2, apple = 3, shell = 4;
static const int2 grid = int2(33,17);
static const float side = 36;
static const float2 size = grid * side;
static const float3 hues[] = {
    float3(1,1,1), float3(.40,1,.16), float3(.19,.61,1),
    float3(.76,.33,1), float3(1,.56,.09), float3(1,.16,.22)
};
StructuredBuffer<Paint> cells : register(t0);
Texture2D canvas : register(t2);
Texture2D sprites : register(t3);
Texture2D materials : register(t4);
Texture2D<float> fields : register(t5);
SamplerState linearClamp : register(s5);
Texture2D foliage : register(t6);
Texture2D<float> roots : register(t7);

float2 rotateToArt(float2 local, uint dir) {
    float2 p = dir & 1 ? local.yx : local;
    if (dir >= 2) p.x = -p.x;
    return p;
}

float3 spectrum(float t) {
    float3 hue = frac(float3(0, 2.0/3, 1.0/3) - t);
    float3 rgb = smoothstep(1, 2, abs(6 * hue - 3));
    float3 color = lerp(float3(.16, .24, .34), 1, rgb);
    color.g += .15 * rgb.b * (1 - rgb.g);
    return color;
}

// Positive and negative arms of a turn have their own signed age delta.
float pathAt(Paint c, float2 local) {
    return c.value + dot(max(float4(local, -local), 0), c.delta) / side;
}

#include "lighting.hlsli"
#include "snake_paint.hlsli"

struct Vertex {
    float4 pos : SV_Position;
    float2 pointOnBoard : TEXCOORD0;
};

Vertex vs(uint id : SV_VertexID) {
    float2 uv = float2(id >> 1, id & 1);
    Vertex v;
    v.pos = float4(origin + extent * uv, 0, 1);
    v.pointOnBoard = size * uv;
    return v;
}

float3 displayColor(float3 c, bool rim, bool food) {
    float3 light = lerp(c/12.92, pow((c+.055)/1.055, 2.4), step(.04045, c));
    light = rim ? .80 * light : exposure * (food ? .54 * light : .32 * pow(light, 1.08));
    light = saturate(light);
    return lerp(12.92 * light, 1.055 * pow(light, 1/2.4) - .055, step(.0031308, light));
}

float4 ps(Vertex v) : SV_Target {
    float2 p = v.pointOnBoard;
    int2 xy = clamp(int2(p/side), 0, grid-1);
    uint cell = xy.y * grid.x + xy.x;
    float2 local = p - (xy + .5) * side;
    Paint c = cells[cell];
    Lighting lamps = illuminate(cell, local);
    float3 light = incident(xy, local);
    light += lamps.fruit * saturate(1 - .60 * light);
    float3 pearl = lamps.shell * saturate(1 - .60 * light);
    float3 reflection = light + .07 * pearl;
    float3 floorColor = canvas.Load(int3(int2(p) + int2(46,110), 0)).rgb;
    floorColor += reflection * (.095 + .58 * floorColor) + lamps.halo;

    bool rim = false, food = false;
    float4 occupant = 0;
    if (c.kind) {
        float2 q = c.kind == tree ? (local + c.offset) / 3 : rotateToArt(local, c.turn);
        uint2 pixel = min(uint2(saturate(q / side + .5) * 64), 63u);
        int3 addr = int3(uint2(c.frame,c.row)*64 + pixel, 0);
        occupant = sprites.Load(addr);
        if (occupant.a) {
            float3 art = occupant.rgb;
            if (c.kind == tree) {
                float leaf = saturate(art.g * 1.6 - art.r * .8);
                float edge = smoothstep(22,48,length(local + c.offset));
                float bounce = (.18 + .82 * leaf) * (.60 + .40 * edge);
                occupant.rgb += .40 * art * (1-art) + .48 * bounce * (light + .20 * pearl);
            } else if (c.kind == apple) {
                food = true;
                if (c.value != 5 && art.r > art.g && art.b > .75 * art.g)
                    occupant.rgb = lerp(hues[c.value] * (.76*art.r + .24*art.g), 1, saturate(art.g-.32));
            } else if (c.kind == shell) {
                occupant = shellPaint(c, cell, art, addr, local, p, light);
            } else {
                float3 reflected = lamps.fruit + .16 * lamps.shell;
                occupant.rgb = snakePaint(c, art, materials.Load(addr), pixel, local, q, reflected, rim);
            }
        }
    }

    float2 uv = p / size;
    float4 grass = foliage.SampleLevel(linearClamp, uv, 0);
    if (grass.a > 0) {
        float3 blade = saturate(grass.rgb / grass.a);
        blade += reflection * (.095 + .58 * blade) + lamps.halo;
        float root = roots.SampleLevel(linearClamp, uv, 0) * (size.y + 2*side) - side;
        if (root > c.pivot) {
            floorColor = lerp(floorColor, occupant.rgb, occupant.a);
            occupant = float4(blade, .92*grass.a);
        } else floorColor = lerp(floorColor, blade, .92*grass.a);
    }
    float3 color = lerp(floorColor, occupant.rgb, occupant.a);
    if (cell == sparkCell) {
        uint2 pixel = min(uint2(saturate(local/side + .5)*64),63u);
        float4 spark = sprites.Load(int3(uint2(sparkFrame,9)*64 + pixel,0));
        if (spark.a) {
            rim = false;
            color = lerp(color,spark.rgb,spark.a);
        }
    }
    // Dim the complete board before the SDR transfer. The UI is a separate pass.
    return float4(displayColor(color*sceneScale, rim && sceneScale == 1, food && sceneScale == 1), 1);
}
