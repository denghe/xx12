static const float3 silver = float3(.89,.96,1), cream = float3(.94,.98,.91);

float3 scales(uint level, float3 art, bool head, bool rim, float t, float path) {
    if (level >= 9) {
        float f = path/14 - phase;
        float3 prism = spectrum(f);
        float band = smoothstep(.10,.82,cos(6.2831853 * (2*f - phase)));
        float3 ruby = float3(1,.095,.21) * lerp(.80,1,t);
        float3 base = level == 9 ? lerp(ruby,prism,.82*band) : prism;
        if (rim) return lerp(silver,base,.28);
        if (head && level == 10) base = lerp(prism,silver,.72);
        if (!head && art.r > .80) return lerp(lerp(spectrum(f+.18),silver,.24),silver,.30*band);
        if (!head && art.r > .34 && art.g < .75) return lerp(base,silver,.58);
        return lerp(base*art.g,silver,art.g > .99 ? .22 : 0);
    }
    // On the very first shed the sweep starts at the last fixed palette.
    uint tier = level ? level-1 : 5;
    float3 base = hues[tier], accent = lerp(base,1,.56);
    if (!tier) {
        base = lerp(float3(.53,.87,.95),1,t);
        accent = float3(.86,1,1);
    } else if (tier == 1) base = lerp(float3(.05,.69,.48),base,t);
    else if (tier == 2) accent = float3(.48,.96,1);
    else if (tier == 3) accent = float3(1,.57,.97);
    else if (tier == 4) {
        base = lerp(float3(.94,.26,.05),base,t);
        accent = float3(1,.78,.32);
    } else {
        base *= lerp(.78,1,t);
        accent = float3(1,.40,.46);
    }
    if (rim) return lerp(accent,1,.52);
    float3 color = !head && art.r > .80 ? accent : base;
    if (level >= 5) {
        float ripple = pow(saturate(.5 + .5*cos(6.2831853 * (path/8 - wave))),4);
        color = lerp(color,accent,ripple*(level == 5 ? .26 : .36));
    }
    return saturate(color*art.g);
}

float3 snakePaint(Paint c, float3 art, float4 mask, uint2 pixel, float2 local, float2 q,
                  float3 reflected, out bool rim) {
    rim = mask.r > 0;
    bool head = c.row < 4;
    uint level = stage == 7 ? 10 : stage;
    float path = pathAt(c,local), t = float(c.value)/bodyLength;
    float front = 1.24*evolution - (path-1)/max(1.0,bodyLength-1.0);
    float3 color = art;
    float flash = 0;
    if (rim || mask.a > 0) {
        color = scales(level,art,head,rim,t,path);
        if (evolution < 1) {
            float d = front - .12;
            float3 old = scales(level-1,art,head,rim,t,path);
            flash = 1-smoothstep(0,.12,abs(d));
            color = lerp(lerp(old,color,smoothstep(-.06,.06,d)),cream,.88*flash);
        }
    }
    if (stage == 7) {
        float reveal = evolution >= 1 ? 1 : smoothstep(0,.12,front);
        if (head) {
            float2 gem = q + float2(5,0);
            float d = abs(gem.x) + 1.2*abs(gem.y);
            if (d < 5) {
                float3 jewel = d > 3.6 ? cream : spectrum(path/14 - phase + gem.x*.05);
                color = lerp(color,gem.y < 0 ? lerp(jewel,1,.28) : jewel,reveal);
                flash = max(flash,reveal);
            }
        } else if (c.value > 1) {
            float2 facet = c.row == 4 ? float2(16,16) :
                float2(c.row == 10 || c.row == 12 ? 11 : 20, c.row == 11 || c.row == 12 ? 11 : 20);
            float2 d = abs(float2(pixel)*.5 - facet + float2(0,2));
            float gleam = pow(saturate(cos(6.2831853 * (c.value/14.0 - phase))),32)*reveal;
            if (min(d.x,d.y) < .8 && max(d.x,d.y) < 5*gleam) {
                color = lerp(color,1,gleam);
                flash = max(flash,gleam);
            }
        }
    }
    if (!rim && mask.a > 0) color += reflected * .56 * saturate(1-.60*color) * (1-flash);
    return color;
}

float grain(uint2 p, uint seed) {
    uint h = p.x * 0x9e3779b9u ^ p.y * 0x85ebca6bu ^ seed;
    h = (h ^ (h>>16))*0x7feb352du;
    return ((h ^ (h>>15)) & 255) / 255.0;
}

float4 shellPaint(Paint c, uint cell, float3 art, int3 addr, float2 local, float2 boardPos, float3 light) {
    float depth = side;
    for (uint dir = 0; dir < 4; ++dir) {
        if (!(c.broken & (1u << dir))) continue;
        float2 q = rotateToArt(local,dir);
        float notch = floor(grain(uint2((q.y + 18)/2,dir),27)*4);
        depth = min(depth,15 - q.x - notch);
    }
    if (depth < 0) return 0;
    float shade = dot(art,float3(.25,.55,.20));
    if (c.edible) {
        float noise = grain(uint2(addr.xy)/4,cell);
        float pearl = saturate(.22 + .76*shade + .12*(noise-.5));
        if (noise < .09) pearl *= .66;
        if (depth < 2) pearl = 1;
        else if (depth < 4) pearl *= .38;
        float3 color = pearl + light * (.32 * 4 * pearl * (1-pearl));
        return float4(color * skinScale,1);
    }
    const float3 sulfur = float3(1,.94,.055), tar = float3(.072,.066,.085);
    uint seed = c.skinId << 24;
    float speck = grain(uint2(boardPos)/2,seed);
    float patch = .6*grain(uint2(boardPos)/7,seed) + .4*speck;
    float3 color = patch > .70 ? sulfur : patch > .55 ? float3(.59,.55,.12) :
                   patch > .32 ? float3(.33,.32,.29) : tar;
    color *= .46 + .60*shade;
    if (shade < .2) color = float3(.54,.50,.18);
    if (materials.Load(addr).r) color = sulfur * (.38 + .48*speck);
    if (c.value%3 == 2 && c.row != 6) {
        static const uint skull[] = {0x07c,0x0fe,0x1ff,0x199,0x199,0x1ef,0x0fe,0x054,0x054};
        int2 q = int2(floor(local/2+4.5));
        if (all(q >= -1) && all(q <= 9)) color = tar;
        if (all(q >= 0) && all(q < 9)) {
            if (skull[q.y] & (1u << q.x)) color = sulfur;
        }
    }
    if (depth < 4) color = depth < 2 ? sulfur : tar;
    return float4(color,1);
}
