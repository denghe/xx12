// Each cell owns a count + packed indirect RGB and up to 9x9 emitter records.
// The CPU already knows the correct animated field and orientation per sprite.
static const uint stride = 82, fruitSlot = 53, shellSlot = 77;
groupshared uint source[561];
groupshared float3 radiance[561];
RWStructuredBuffer<uint> outputBins : register(u0);
StructuredBuffer<uint> bins : register(t1);

[numthreads(561,1,1)]
void cs(uint cell : SV_GroupIndex) {
    Paint c = cells[cell];
    bool snake = liveReach && c.kind == body;
    bool food = foodReach && (c.kind == apple || c.edible);
    source[cell] = snake || food ? (c.field << 8) | (c.turn << 16) | (c.value << 18) : 0;
    if (snake) {
        float3 tint = spectrum(c.value/14.0 - phase);
        radiance[cell] = tint * tint;
    }
    GroupMemoryBarrierWithGroupSync();

    int reach = max(foodReach, liveReach ? max(2u, liveReach) : 0u);
    int2 xy = int2(cell % grid.x, cell / grid.x);
    int2 lo = max(-xy, -reach), hi = min(grid - 1 - xy, reach);
    uint count = 0, base = cell * stride;
    float3 light = 0;
    float weight = 0;
    for (int y = lo.y; y <= hi.y; ++y) {
        for (int x = lo.x; x <= hi.x; ++x) {
            uint other = int(cell) + x + y * grid.x;
            uint item = source[other];
            if (!item) continue;
            bool live = ((item >> 8) & 255) < fruitSlot;
            if (live) {
                float f = saturate(1 - (x*x + y*y) / 8.0);
                light += radiance[other] * (f*f);
                weight += f*f;
            }
            if (max(abs(x),abs(y)) <= int(live ? liveReach : foodReach)) {
                ++count;
                outputBins[base + count] = item | uint(x+8) | (uint(y+8) << 4);
            }
        }
    }
    uint3 rgb = uint3(round(light * (255 / (1.5 + weight))));
    outputBins[base] = count | (rgb.r << 8) | (rgb.g << 16) | (rgb.b << 24);
}

float3 indirect(int2 xy) {
    uint color = bins[(xy.y*grid.x + xy.x)*stride];
    return float3((color >> 8) & 255, (color >> 16) & 255, color >> 24);
}

float3 incident(int2 xy, float2 local) {
    if (!liveReach) return 0;
    int2 n = clamp(xy + int2(sign(local)), 0, grid-1);
    float2 f = abs(local) / side;
    float3 a = lerp(indirect(xy), indirect(int2(n.x,xy.y)), f.x);
    float3 b = lerp(indirect(int2(xy.x,n.y)), indirect(n), f.x);
    return lerp(a,b,f.y) * (aura / 255);
}

float distanceTo(uint slot, float2 delta) {
    float2 inner = clamp(delta,-32,32);
    float2 tile = float2(slot%12,slot/12);
    float2 uv = (tile+.5)*160 + clamp(inner + (delta-inner)/3, -79.5,79.5);
    return fields.SampleLevel(linearClamp, uv/1920, 0) * (65535.0/256) - 20;
}

// Shrink the smoothing region to zero where an emitter leaves the tile list.
float joinContours(float a, float b, float limit, float softness) {
    b = clamp(b,0,limit);
    float k = min(softness, limit - .5*(a+b));
    float overlap = max(0, k-abs(a-b));
    return max(0, min(a,b) - .25*overlap*overlap/max(k,1e-5));
}

float falloff(float d) {
    float f = saturate(1 - d*d/(72*72));
    return f*f;
}

float foodGlow(float d, uint tier) {
    float edge = 1 - smoothstep(0,2,d);
    float inner = 1 - smoothstep(0,12,d);
    float outer = exp2(-d*d/760) * (1 - smoothstep(36,72,d));
    float accent = 1 + .06*tier + (tier == 5 ? redPulse : 0);
    return .56*outer + (.22*inner + .33*edge)*accent;
}

struct Lighting {
    float3 halo, fruit;
    float shell;
};

Lighting illuminate(uint cell, float2 local) {
    Lighting result = (Lighting)0;
    uint base = cell*stride;
    uint count = bins[base] & 255;
    if (!count) return result;
    float shellDistance = 72, snakeDistance = width;
    float3 prism = 0, colors = 0;
    float prismWeight = 0, energy = 0, transmission = 1, lampWeight = 0;
    [loop] for (uint i = 1; i <= count; ++i) {
        uint item = bins[base + i], slot = (item >> 8) & 255;
        int2 offset = int2(item & 15, (item >> 4) & 15) - 8;
        float2 delta = local - side*offset;
        if (slot < fruitSlot) {
            float d = distanceTo(slot, rotateToArt(delta,(item >> 16) & 3));
            if (d >= width) continue;
            int linked = int(cell) + offset.y*grid.x + offset.x;
            float t = pathAt(cells[linked], clamp(delta, -.5*side, .5*side));
            float f = saturate(1 - d/width);
            prism += spectrum(t/14 - phase) * (f*f);
            prismWeight += f*f;
            snakeDistance = joinContours(snakeDistance, d, width, min(14,.45*width));
        } else {
            float d = max(0, distanceTo(slot,delta)) * radiusScale;
            if (slot >= shellSlot) {
                shellDistance = joinContours(shellDistance,d,72,5);
                continue;
            }
            uint tier = item >> 18;
            float3 hue = hues[tier];
            float3 lamp = .18 + .82*hue*hue;
            lamp *= (.07 + .055*tier) / dot(lamp,float3(.2126,.7152,.0722));
            float f = falloff(d), w = f*f*(1+tier);
            result.fruit += lamp*w;
            lampWeight += w;
            transmission *= 1-f;
            float intensity = foodGlow(d,tier);
            colors += hue*intensity;
            energy += intensity;
        }
    }
    float breath = (.84 + .16*pulse)*power;
    result.fruit *= (1-transmission)*breath/max(lampWeight,1e-8);
    result.shell = falloff(shellDistance)*breath*transmission;
    float white = foodGlow(shellDistance,0);
    // Compress overlapping contributions together to preserve their mixed hue.
    result.halo = (colors + white) * ((.34 + .08*pulse)*power / (1 + 1.65*(energy+white)));
    if (prismWeight > 0) {
        float u = saturate(snakeDistance/width);
        float a = .70*(1-smoothstep(0,1,u)) + .30*exp2(-6*u)*(1-u);
        result.halo += prism/max(prismWeight,1e-8) * a * glow * (.17 + .04*pulse);
    }
    return result;
}
