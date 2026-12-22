// Scene passes. The C++ matrices are DirectXMath row matrices, loaded here as columns.
cbuffer Scene : register(b0) {
    float4x4 viewProjection, shadeMatrix, mirrorMatrix;
    float3 cameraPosition;
    float capture;
    float3 root;
    float now;
    float3 bowlPos;
    float ripple;
    float3 handleAxis;
    float settle;
    float3 fruit;
    float focus;
    float4 sway[9];
    float4 press;
    float3 push;
    float mainPass;
    float4 pieceJiggle;
    float3 pivot;
    float warp;
    float2 viewportBottomLeft;
};
cbuffer Object : register(b1) {
    float4x4 modelMatrix;
    float piece, hasFruit, type, pad;
};
struct Vertex {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    float3 color : COLOR0;
};
struct Pixel {
    float4 clip : SV_Position;
    float3 P : TEXCOORD0;
    float3 N : TEXCOORD1;
    float3 R0 : TEXCOORD2;
    float2 tex : TEXCOORD3;
    float3 color : COLOR0;
};

float3 moveGel(float3 p) {
    float4 jiggle = piece > .5 ? pieceJiggle : float4(0, 0, warp, 0);
    // Gravity-driven relaxation of the two longest rivulets along the mold.
    float drop1 = length((p.xz - float2(.192, 1.481)) * float2(1.9, .68));
    float drop2 = length((p.xz - float2(-1.26, .942)) * float2(.91, .86));
    float weight = smoothstep(.10, .52, p.y) * (1. - smoothstep(.67, 1.41, p.y));
    float dy =
        settle * weight * (.157 * (1. - smoothstep(.14, .54, drop1)) + .082 * (1. - smoothstep(.14, .51, drop2)));
    p.y += dy;
    p.xz *= 1. - dy * .105;
    if (piece > .5) {
        float3 q = p - pivot;
        return p + float3(jiggle.x, jiggle.y, jiggle.z) * q.y + float3(q.x, -2. * q.y, q.z) * jiggle.w;
    }
    float h = clamp(p.y / 1.6, 0., 1.);
    float k = h * 7.999;
    int i = int(k);
    float4 w = lerp(sway[i], sway[i + 1], frac(k));
    float2 a = w.xz;
    float e = w.w;
    float2 shear = float2(p.x * e + p.z * jiggle.z, -p.z * e + p.x * jiggle.z) * h;
    float3 q = p + float3(a.x + shear.x, p.y * w.y, a.y + shear.y);
    q.xz -= p.xz * w.y * .43;
    q.y -= (dot(p.xz, a) * .176 + dot(a, a) * .19) * h;
    float3 d = p - press.xyz;
    float d2 = dot(d, d * float3(1., .82, 1.));
    float stress = exp(-d2 * 4.5) * smoothstep(0., .32, h);
    q += press.w * stress * (push + float3(d.x, .28 * d.y, d.z) * 1.02);
    return q;
}

Pixel project(Vertex v, float3 p, float3 n) {
    Pixel output;
    output.R0 = v.position;
    output.tex = v.uv;
    output.color = v.color;
    float4 wp = mul(modelMatrix, float4(p, 1));
    output.P = wp.xyz;
    output.N = normalize(mul((float3x3)modelMatrix, n));
    output.clip = mul(viewProjection, wp);
    return output;
}
Pixel MeshVS(Vertex v) {
    return project(v, v.position, v.normal);
}

Pixel FoodVS(Vertex v) {
    float3 n = v.normal;
    float3 ta = normalize(cross(n, abs(n.y) > .84 ? float3(1, 0, 0) : float3(0, 1, 0)));
    float3 tb = cross(n, ta);
    float d = .012;
    float3 nx = moveGel(v.position + ta * d) - moveGel(v.position - ta * d);
    float3 ny = moveGel(v.position + tb * d) - moveGel(v.position - tb * d);
    return project(v, moveGel(v.position), normalize(cross(nx, ny)));
}

Pixel FruitVS(Vertex v) {
    Pixel output = MeshVS(v);
    if (type < .5)
        output.R0 = v.normal / float3(1, .963, 1);
    else if (type > 2.5)
        output.R0 = v.color;
    return output;
}

Pixel GlowVS(Vertex v) {
    Pixel o = (Pixel)0;
    o.clip = mul(viewProjection, float4(v.position, 1));
    float r = v.normal.x;
    float k = 1. - focus / max(.1, o.clip.w);
    float size = r * (.093 + .19 * min(1., abs(k) * 2.07));
    if (capture > .5)
        size = r * .105;
    else if (o.clip.w < focus + 1.12)
        size = 0.;
    o.tex = v.uv * 2. - 1.;
    o.color = .39 + .72 * r;
    float2 scale = float2(length(viewProjection[0].xyz), length(viewProjection[1].xyz));
    o.clip.xy += (v.uv - .5) * size * 3.85 * scale;
    return o;
}

Texture2D noiseMap : register(t0);
Texture2D shadowMap : register(t1);
Texture2D room : register(t2);
Texture2D reflected : register(t3);
Texture2D silverRoom : register(t4);
SamplerState wrapSampler : register(s0);
SamplerState pointSampler : register(s1);
SamplerState linearSampler : register(s2);

// The 64 slices are stacked with one wrapped row on either side for bilinear Y filtering.
float3 rand3(float3 p) {
    float z = p.z - .5;
    float2 uv = float2(p.x / 64., (frac(p.y / 64.) * 64. + 1. + 66. * floor(z)) / (64. * 66.));
    float3 a = noiseMap.SampleLevel(wrapSampler, uv, 0).rgb;
    float3 b = noiseMap.SampleLevel(wrapSampler, uv + float2(0, 1. / 64.), 0).rgb;
    return lerp(a, b, frac(z));
}

// 3x2 cube atlas (+X,-X,+Y,-Y,+Z,-Z) with per-face mip footprints.
float3 cube(Texture2D atlas, float3 d, float lod) {
    float3 a = abs(d);
    float2 uv;
    uint face;
    if (a.x >= max(a.y, a.z)) {
        face = d.x > 0 ? 0 : 1;
        uv = float2(sign(d.x) * d.z, -d.y) / a.x;
    } else if (a.y >= a.z) {
        face = d.y > 0 ? 2 : 3;
        uv = float2(-d.x, sign(d.y) * d.z) / a.y;
    } else {
        face = d.z > 0 ? 4 : 5;
        uv = float2(-sign(d.z) * d.x, -d.y) / a.z;
    }
    float margin = exp2(ceil(lod)) / 512.;
    uv = clamp(.5 + .5 * uv, margin, 1. - margin);
    return atlas.SampleLevel(linearSampler, (uv + float2(face % 3, face / 3)) / float2(3, 2), lod).rgb;
}

// Alpha holds eye-space depth in the main HDR pass and opacity in reflection passes.
// Derive distance from the interpolated world position, also used for foliage clipping.
float eyeDepth(float3 p) {
    return dot(viewProjection[3], float4(p, 1.));
}
float4 surface(float3 c, float depth) {
    return float4(c, mainPass > .5 ? depth : 1.);
}
float ShadowPS(Pixel input) : SV_Target {
    return input.clip.z;
}

static const float PI = 3.14159265;
static const float3 up = float3(0, 1, 0), key = float3(-.7400, .604, -.296), rim = float3(.673, .469, -.572);
float sat(float x) {
    return clamp(x, 0., 1.);
}
float sq(float x) {
    return x * x;
}
float fifth(float a) {
    float x = a * a;
    return x * x * a;
}
float hash(float2 p) {
    float3 h = frac(p.xyx * float3(.1031, .1030, .0973));
    h += dot(h, h.yzx + 33.33);
    return frac((h.x + h.y) * h.z);
}

float val(float3 p) {
    return rand3(p).x;
}
float fbm(float3 p) {
    return .52 * val(p) + .27 * val(p * 2.31) + .144 * val(p * 4.91) + .066 * val(p * 11.2);
}
float pits(float3 q, float f, float width, float gate) {
    float3 a = q * f;
    float3 id = floor(a);
    float3 h = rand3(id + .5);
    float3 p = frac(a) - .5 - (h - .5) * .39;
    float d = length(p);
    float sz = width * (.5 + .5 * h.z);
    return (1. - smoothstep(sz * .32, sz, d)) * smoothstep(gate, gate + .113, h.x);
}
float3 boxLights(float3 p, float3 r, float blur) {
    float t = (-4.9 - p.z) / min(-.0001, r.z);
    float3 hit = p + t * r;
    float2 u = hit.xy;
    float a = u.y - 3.33 + .19 * u.x;
    float card = (1. - smoothstep(.23 - blur, .23 + blur, abs(a))) *
                 (1. - smoothstep(1.38 - blur, 1.38 + blur, abs(u.x + 2.05)));
    float glint = (1. - smoothstep(.041 - blur * .32, .041 + blur * .32, abs(a - .291))) *
                  (1. - smoothstep(.72 - blur, .72 + blur, abs(u.x + 1.54)));
    float3 c = float3(1.18, 1.25, 1.34) * card + float3(1.76, 1.72, 1.58) * glint;
    if (r.z >= -.04) c = (0.).xxx;
    float y = (p.y - 1.) * .055;
    float strip = (1. - smoothstep(.042 - blur * .09, .042 + blur * .09, abs(r.z + .296 - y))) *
                  smoothstep(-.17, .05, r.y) * (1. - smoothstep(.44, .57, r.y));
    float strip2 = (1. - smoothstep(.018 - blur * .07, .018 + blur * .07, abs(r.z - .014 - y))) *
                   smoothstep(-.22, -.07, r.y) * (1. - smoothstep(.53, .68, r.y));
    c += float3(4.2, 4.3, 4.41) * (strip + strip2 * .79) * smoothstep(.02, .41, -r.x);
    float glow = exp(-sq((r.z - .014 - y) * 6.2) - sq((r.y - .122) * 3.6)) * smoothstep(.12, .94, -r.x);
    c += float3(1.01, 1.02, 1.05) * glow;
    float g = exp(-sq((r.z - .16) * 42.) - sq((r.y - .164) * 4.6)) * smoothstep(.29, .96, r.x);
    return c + float3(4., 2.9, 1.28) * g;
}
float len2(float3 x) {
    return dot(x, x);
}
float len2(float2 x) {
    return dot(x, x);
}

float3 detail(float3 n, float3 p, float freq, float amp) {
    return normalize(n + (rand3(p * freq) - .5) * amp);
}
float3 perturb(float3 P, float3 n, float height) {
    float3 dx = ddx(P), dy = ddy(P);
    float3 a = cross(dy, n), b = cross(n, dx);
    float det = dot(dx, a);
    float3 grad = (a * ddx(height) + b * ddy(height));
    return normalize(abs(det) * n - sign(det) * grad);
}
float shadowAt(float2 pixel, float3 p, float3 normal) {
    float4 q = mul(shadeMatrix, float4(p + normal * .005, 1.));
    float3 sc = q.xyz / q.w * float3(.5, -.5, 1) + float3(.5, .5, 0);
    if (any(abs(sc.xy - .5) > .499) || sc.z < 0. || sc.z > 1.) return 1.;
    float z = sc.z - .0006;
    float blocker = 0., cnt = .00001;
    // gl_FragCoord is relative to a single face and starts at its bottom left.
    // Sample the same spiral in the Y-down shadow texture.
    float2 frag = (pixel - viewportBottomLeft) * float2(1, -1);
    float a = hash(frag) * 6.283;
    float2 v = float2(cos(a), -sin(a));

    for (int i = 0; i < 10; i++) {
        v = -.73737 * v + .67549 * float2(v.y, -v.x);
        float d = shadowMap.SampleLevel(pointSampler, sc.xy + .031 * v * sqrt(float(i) * .1), 0.).r;
        float b = step(d + .0003, z);
        cnt += b;
        blocker += (z - d) * b;
    }
    float rad = clamp(1.25 * (blocker / cnt), .0015, .077);
    float occ = 0.;
    for (int i = 0; i < 22; i++) {
        v = -.73737 * v + .67549 * float2(v.y, -v.x);
        float2 du = rad * v * sqrt((float(i) + .5) / 22.);
        float d = shadowMap.SampleLevel(pointSampler, sc.xy + du, 0.).r;
        occ += smoothstep(.0001, .002, z - d - length(du) * .33);
    }
    return 1. - occ / 22.;
}
float fres(float cosi, float f0) {
    return f0 + (1. - f0) * fifth(1. - sat(cosi));
}
// Trowbridge-Reitz microfacets, correlated Smith masking and Fresnel.
float brdf(float3 n, float3 v, float3 l, float r, float f0) {
    float3 h = normalize(v + l);
    float nl = sat(dot(n, l)), nv = max(.05, dot(n, v)), nh = sat(dot(n, h));
    float a = r * r;
    float a2 = a * a;
    float D = a2 / (PI * sq(nh * nh * (a2 - 1.) + 1.));
    float vis = .5 / (nl * sqrt(nv * nv * (1. - a2) + a2) + nv * sqrt(nl * nl * (1. - a2) + a2) + .000001);
    return nl * fres(dot(v, h), f0) * vis * D;
}
float panel(float2 p, float2 s, float w) {
    float2 c = abs(p) - s;
    return 1. - smoothstep(-w, w, max(c.x, c.y));
}
float3 studio(float3 d) {
    float y = d.y;
    float3 c = lerp(float3(.034, .016, .009), float3(.265, .189, .122), smoothstep(.04, .75, y));
    c += float3(.11, .135, .16) * smoothstep(.24, .73, d.z);
    float x = max(.05, -d.x);
    float2 uv = d.zy / x;
    // Daylight panes, black flags and the linen bounce card.
    if (d.x < 0.) {
        float2 cc = uv - float2(-.38, .71);
        float2 bars = abs(frac((cc + float2(.7, .595)) / float2(.465, .59)) - .5) * 2.;
        float frame = .36 + .64 * (1. - smoothstep(.90, .995, max(bars.x, bars.y)));
        c += float3(4.2, 4.5, 4.9) * panel(cc, float2(.7, .595), .023) * frame;
        c += float3(5.5, 5.6, 5.9) * panel(uv - float2(.76, .57), float2(.08, .42), .018);
    }
    if (d.x > 0.) {
        float2 u = d.zy / d.x;
        c += float3(.95, .81, .68) * panel(u - float2(.96, .57), float2(.54, .48), .075);
        c += float3(5.2, 3.55, 2.1) * panel(u - float2(-.92, .61), float2(.14, .5), .055);
        c += float3(.66, .65, .61) * panel(u - float2(-.39, .94), float2(.18, .65), .14);
    }
    if (y > 0.) {
        float2 t = d.xz / y;
        c += float3(.7, .77, .91) * panel(t - float2(-.21, .02), float2(.42, .64), .08);
        c += float3(2.5, 1.55, .83) * panel(t - float2(.4, -1.38), float2(1.34, .14), .07);
    }
    if (d.z > 0.) {
        float2 t = d.xy / d.z;
        c += float3(.44, .44, .4) * panel(t - float2(-.04, .35), float2(.83, .41), .05);
        c -= (.35).xxx * panel(t - float2(.02, .35), float2(.187, .29), .03);
    }
    return max((.006).xxx, c);
}

float3 reflection(float3 d, float rough) {
    return cube(room, d, max(0., log2(1. + rough * rough * 165.))).rgb;
}
float3 glossy(float3 n, float3 v, float r, float f0, float vis) {
    float3 R = reflect(-v, n);
    float3 e = reflection(R, r);
    float F = fres(dot(n, v), f0);
    float3 g = e * F * (1. - r * .48);
    g += float3(1.15, 1.13, 1.1) * brdf(n, v, key, sqrt(.055 + r * r), f0) * vis;
    g += float3(.58, .35, .14) * brdf(n, v, rim, sqrt(.026 + r * r), f0);
    return g;
}
float2 axes(float3 d, float3 a) {
    return float2(dot(d.xz, a.xz), dot(d.xz, float2(-a.z, a.x)));
}
float spoonOcclusion(float3 p) {
    float3 delta = p - bowlPos;
    float2 d = axes(delta, handleAxis);
    float h = max(0., -delta.y);
    float s = exp(-len2(d / float2(.63 + h * .18, .43 + h * .18)) * 1.6) / (1. + 3. * h * h);
    float t = exp(-sq(d.y / (.117 + h * .15))) * smoothstep(.26, .8, d.x) * (1. - smoothstep(3.6, 4.4, d.x)) /
              (1. + 7. * h * h);
    return sat((s + t) * smoothstep(-.5, .03, -delta.y));
}

float4 FoodPS(Pixel input, bool front : SV_IsFrontFace) : SV_Target {
    float3 P = input.P, R0 = input.R0;
    float2 tex = input.tex;
    float2 F = tex;
    float3 scatter = input.color;
    float3 n = normalize(front ? input.N : -input.N), v = normalize(cameraPosition - P), p = R0;
    float a = atan2(p.x, p.z), y = p.y;
    float depth = F.y;
    float fresh = smoothstep(.003, .041, depth);
    float sugar = 1. - smoothstep(-.009, .008, F.x);
    float caramel = sat(1. - smoothstep(-.072, .108, F.x));
    float rimfilm = (1. - smoothstep(.015, .16, F.x)) * (1. - fresh);
    float marbling = fbm(p * float3(6, 2.5, 6));
    float micro = val(p * 122.);
    float spots = pits(p, 28., .187, .772) * (1. - sugar);
    float pore = pits(p, 15.36, .217, .796) * (1. - sugar);
    float crag = val(p * 50.) * .0032 + val(p * 132.) * .0017 + val(p * 20.) * .008;
    float height = fresh * crag + (.00065 * val(p * 36.) - .0081 * pore - .00341 * spots + .0015 * val(p * 11.)) *
                                      (1. - sugar * .9);
    n = perturb(P, n, height);
    n = detail(n, p, 9., lerp(.044, .011, sugar) + fresh * .02);
    n = detail(n, p, 73., lerp(.034, .005, sugar) + fresh * .09);
    float rough = lerp(.17, .066, sugar) + .052 * (micro - .48) + fresh * .07;
    float nl = sat(dot(n, key)), nr = sat(dot(n, rim)), nv = sat(dot(n, v));
    float shade = shadowAt(input.clip.xy, P, n);
    float occ = (1. - .39 * spoonOcclusion(P));
    float skinAO = exp(-len2((P - fruit) / float3(.40, .30, .32)) * .8) * hasFruit;
    occ *= 1. - skinAO * .72;
    float2 fd = P.xz - fruit.xz;
    float nearFruit = max(exp(-len2((fd - float2(.189, .051)) / float2(.195, .162))),
                          exp(-len2((fd + float2(.204, -.039)) / float2(.217, .177))));
    occ *= 1. - .67 * nearFruit * hasFruit * smoothstep(1.41, 1.54, y);
    float ao = (.67 + .33 * smoothstep(.01, .29, y));
    if (piece > .5) ao = lerp(.59, 1., smoothstep(-.50, -.17, y - pivot.y));
    float cutAO = 1. - fresh * .35 * smoothstep(.047, .39, depth) * (1. - piece);
    float3 tint = lerp(float3(1., .743, .377), float3(1., .807, .449), fresh);
    tint *= 1. + (marbling - .48) * .087 + (micro - .5) * .03;
    tint *= 1. - spots * .39 - pore * .31;
    float fleck = pits(p + 5., 27., .212, .839) + pits(p - 7., 46.6, .201, .806);
    tint *= 1. - float3(.32, .47, .58) * fleck * (.55 + .28 * smoothstep(1.03, 1.52, y));
    // Normalized finite-volume diffuse exitance, with the short-path
    // single-scatter lobe evaluated against the deformed normal.
    float3 diffuse = scatter * float3(.95, 1.12, 1.27);
    float3 soft = float3(.26, .239, .196) + float3(.087, .085, .079) * n.y;
    float3 direct = float3(1.05, 1.081, 1.137) * nl * shade + float3(.63, .42, .223) * nr;
    float3 bounce =
        float3(.194, .115, .051) * exp(-y * 2.4) + float3(.31, .35, .41) * sat(dot(n, float3(-.7, .39, .62)));
    float3 milk = tint * (diffuse * (.68 + .32 * shade) + .54 * (direct + soft + bounce)) * ao * cutAO;
    milk += float3(.29, .201, .102) * pow(1. - nv, 2.) * smoothstep(.09, .75, y);
    milk *= lerp((1.).xxx, float3(1., .73, .34), rimfilm * .84);
    milk *= lerp(float3(.81, .49, .21), (1.).xxx, smoothstep(.03, .23, y));
    float optical = lerp(1.62, .637, smoothstep(.022, .25, 1.6 - y));
    optical += .45 * (marbling - .5) + .092 * sin(13. * a) * smoothstep(.84, 1.38, length(p.xz));
    optical *= .69 + .31 * smoothstep(.006, .042, abs(F.x));
    optical += .092 * smoothstep(-1., 1., p.z) + .076 * sin(p.x * 4. + p.z * 2.);
    optical *= 1. - .124 * smoothstep(1.1, 1.48, length(p.xz));
    float F0 = .037;
    float glassPool = val(p * 12.);
    optical += .02 * glassPool;
    optical *= 1. - .24 * smoothstep(.023, .05, F.x);
    float3 beer = exp(-float3(.988, 2.519, 6.31) * optical);
    float3 caramelBase = (.46 + .32 * shade + .30 * nl + .24 * nr) * beer * float3(1.09, .91, .61);
    caramelBase += float3(.008, .001, .0004);
    caramelBase += float3(.132, .052, .008) * (1. - nv) * smoothstep(.04, .24, 1.6 - y);
    caramelBase *= 1. + .024 * (micro - .5);
    caramelBase *= 1. - .5 * smoothstep(.935, .984, val(p * 62.));
    float casting = 1. - .64 * (1. - shade);
    float3 c = lerp(milk, caramelBase * casting, lerp(caramel, sugar, .61)) * occ;
    float3 R = reflect(-v, n);
    float3 shine = glossy(n, v, rough, F0, shade);
    if (R.y < -.02) {
        float t = -(P.y - root.y) / R.y;
        float2 at = P.xz - root.xz + R.xz * t;
        float d = length(at);
        float3 base = lerp(float3(.44, .12, .026), float3(.74, .65, .51), smoothstep(2.1, 2.4, d));
        shine += base * (1. - smoothstep(3.15, 3.8, d)) * fres(nv, F0) * .76;
    }
    float3 fp = fruit - P;
    float fdist = length(fp - R * max(.0, dot(fp, R)));
    shine += boxLights(P, R, .054 + rough * .67) * fres(nv, .044) * (.59 + .41 * shade);
    float thickSpot = smoothstep(.06, .13, 1.6 - y) * sugar;
    float3 caustic = float3(.27, .11, .019) * pow(sat(dot(-n, key)), 2.) * thickSpot;
    c += caustic * (1. - smoothstep(.18, .57, 1.6 - y));
    shine *= 1. - .79 * (1. - smoothstep(.05, .38, fdist)) * hasFruit;
    shine += float3(.24, .009, .003) * exp(-fdist * fdist * 12.) * hasFruit * fres(nv, F0);
    c = c * (1. - .68 * fres(nv, F0)) + shine * (.95 + .41 * sugar) * (.58 + .42 * occ);
    return surface(c, eyeDepth(input.P));
}

float3 bounce(float3 P, float3 n, float3 v, float rough) {
    float3 d = reflect(-v, n);
    float3 sky = reflection(d, rough);
    if (d.y < -.04) return sky;
    float3 diff = d - reflect(-v, up);
    float3 a = P + float3(diff.x, -P.y + root.y, diff.z) * float3(1.34, 0., 1.34);
    float4 m = mul(mirrorMatrix, float4(a, 1.));
    float2 st = m.xy / m.w * float2(.5, -.5) + .5;
    float4 b = reflected.SampleLevel(linearSampler, st, rough * 10. + .15);
    float inside = 1. - smoothstep(.44, .5, max(abs(st.x - .5), abs(st.y - .5)));
    return lerp(sky, b.rgb + sky * (1. - b.a), inside);
}
float4 ChinaPS(Pixel input, bool front : SV_IsFrontFace) : SV_Target {
    float3 P = input.P, R0 = input.R0;
    float2 tex = input.tex;
    float3 n = normalize(front ? input.N : -input.N), v = normalize(cameraPosition - P);
    float r = length(R0.xz), a = atan2(R0.x, R0.z);
    float m = val(R0 * 105.);
    float shade = shadowAt(input.clip.xy, P, n), h = sat(dot(n, key));
    float occ = 1. - .71 * spoonOcclusion(P);
    float rd = r - .074 * cos(a * 14.) + .017 * cos(a * 28.);
    float contact = 1. - .77 * exp(-max(0., rd - 1.55) * 3.1);
    float base = shade * .62 + .38;
    float closeToBowl = exp(-len2(axes(P - bowlPos, handleAxis) / float2(.378, .304)) * 1.14) *
                        exp(-sq(max(0., bowlPos.y - P.y) * 5.86));
    occ *= 1. - closeToBowl * .62;
    float castShadow = exp(-sq((R0.x - 1.96) * 1.28) - sq((R0.z - .89) * .68));
    float3 c;
#ifdef POOL
    float edge = tex.x;
    float damp = smoothstep(.0, .4, edge);
    float t = damp * (sin(a * 4. + r * 18. - now * 11.) + sin(r * 22. - now * 16. + a * 2.)) * .006 * ripple;
    float meniscus = exp(-max(0., rd - 1.604) * 13.);
    n = perturb(P, n,
                t + .037 * meniscus + val(R0 * 13.) * .00026 + .0012 * val(R0 * 3.) + .011 * exp(-edge * 21.));
    float fr = fres(dot(n, v), .042);
    float thick = .93 + .25 * smoothstep(2.19, 1.62, rd) + .047 * cos(5. * a) + .049 * sin(a * 4. + 1.);
    thick *= .37 + .64 * smoothstep(.002, .16, edge);
    thick += .035 * sin(a * 4.) + .03 * cos(a * 9.) + .045 * val(R0 * 6.);
    float3 absorb = exp(-float3(.765, 1.984, 4.52) * thick * 1.425);
    c = float3(1.21, .978, .7) * absorb * base * contact * occ * (1. - .295 * castShadow);
    c += float3(.13, .055, .01) * exp(-sq((edge - .027) * 40.)) * base;
    c *= 1. - .47 * meniscus;
    c += float3(.077, .015, .003) * exp(-sq((rd - 1.927) * 5.));
    c *= 1. - .59 * (1. - smoothstep(.0, .011, edge));
    c += float3(.04, .02, .002) * exp(-sq((edge - .09) * 14.));
    c = c * (1. - fr) + bounce(P, n, v, .082) * fr * 1.35;
    c += boxLights(P, reflect(-v, n), .15) * fr * .69;
    c += brdf(n, v, key, .15, .035) * shade * float3(1.2, 1.17, 1.08) +
         brdf(n, v, rim, .188, .037) * float3(.85, .53, .28);
#else
    n = detail(n, R0, 15., .012);
    float nv = sat(dot(n, v));
    float3 dye = float3(1., .958, .89);
    float sunlight = h * 1.235 * shade;
    float fill = .22 * sat(dot(n, rim));
    float3 white = dye * (float3(.234, .226, .21) + float3(.135, .132, .115) * n.y +
                          sunlight * float3(.85, .885, .915) + fill * float3(1., .93, .82));
    white += float3(.21, .078, .012) * exp(-max(r - 2.1, 0.) * 4.);
    white *= .97 + .04 * m;
    white *= lerp(.53, 1., smoothstep(-.18, .2, n.y));
    white *= 1. - .25 * exp(-sq((r - 2.06) * 2.14));
    white *= 1. - .23 * exp(-sq((r - 2.65) * 3.7));
    white *= .96 + .17 * cos(a * 2. - 1.45);
    white *= .95 + .097 * sin(a * 5. + .5) * smoothstep(2.56, 3.55, r);
    white += float3(.38, .37, .365) * exp(-sq((a + .91) * 6.7) - sq((r - 2.87) * 8.1)) * shade;
    float3 R = reflect(-v, n);
    float f = fres(nv, .049);
    c = white * occ * contact * (1. - f * .85) * (1. - castShadow * .42);
    c += bounce(P, n, v, .182) * f * .88;
    c += boxLights(P, R, .32) * f * .45;
    c += 1.36 * float3(1., .95, .87) * brdf(n, v, key, .207, .043) * shade;
    c += float3(.88, .62, .35) * brdf(n, v, rim, .22, .049);
    float edge = 1. - smoothstep(.010, .016, abs(r - 3.598));
    float g = max(edge, .96 * (1. - smoothstep(.004, .009, abs(r - 3.492))));
    g *= smoothstep(.175, .208, R0.y);
    float3 gilt = float3(1., .56, .192) * (.105 + reflection(R, .205) * .66 + .39 * brdf(n, v, key, .27, .73) +
                                           .32 * brdf(n, v, rim, .29, .62));
    c = lerp(c, gilt, g);
#endif
    return surface(c, eyeDepth(input.P));
}

float4 SilverPS(Pixel input, bool front : SV_IsFrontFace) : SV_Target {
    float3 P = input.P, R0 = input.R0;
    float3 v = normalize(cameraPosition - P), n = normalize(front ? input.N : -input.N);
    n = detail(n, R0 * float3(.3, 1., 1.), 228., .020);
    n = detail(n, R0, 19., .007);
    float3 r = reflect(-v, n);
    float x = R0.x;
    float scratches = val(R0 * float3(3., 140., 360.));
    float rough = .104 + .048 * scratches + .036 * smoothstep(.6, 1.3, x);
    float3 refl = cube(silverRoom, r, log2(1. + rough * rough * 116.)).rgb;
    float f = fres(dot(n, v), .94);
    float3 c = (refl * f + .018) * float3(.848, .95, 1.102);
    c += f * boxLights(P, r, .21) * .79;
    c += brdf(n, v, key, .176, .93) * float3(.4, .398, .385);
    c += brdf(n, v, rim, .21, .94) * float3(.25, .18, .109);
    c *= .92 + .08 * scratches;
    c *= 1. - .20 * smoothstep(.31, .76, x);
    return surface(c, eyeDepth(input.P));
}

float4 FruitPS(Pixel input, bool front : SV_IsFrontFace) : SV_Target {
    float3 P = input.P, R0 = input.R0;
    float2 tex = input.tex;
    float3 berryColor = input.color;
    float3 n = normalize(front ? input.N : -input.N), v = normalize(cameraPosition - P);
    float shade = shadowAt(input.clip.xy, P, n);
    float m = val(R0 * 82.);
    float w = fbm(R0 * 5.);
    n = detail(n, R0, 22., .054);
    float3 c;
    if (type < .5) {
        float nl = sat(dot(n, key)), nv = sat(dot(n, v)), nr = sat(dot(n, rim));
        float red = .34 + .21 * w + 1.13 * nl * shade + .4 * nr + .13 * pow(1. - nv, 1.6);
        float3 base = berryColor * red * (.71 + .41 * w + .13 * m);
        c = base * (.41 + .59 * smoothstep(-1., .38, n.y));
        c += float3(.41, .026, .004) * pow(1. - nv, 2.6) * (.4 + .6 * nl);
        c += glossy(n, v, .217 + .11 * w, .034, shade);
        c *= .46 + .54 * shade;
    } else if (type < 1.5) {
        float vx = abs(tex.x), u = tex.y;
        float distanceLine = abs(frac((u - .22 * vx + .074 * vx * vx) * 8.5) - .5);
        float veins = 1. - smoothstep(.002, .052, distanceLine);
        float smaller = 1. - smoothstep(.015, .06, abs(frac(u * 48. - vx * 6. + val(R0 * 85.) * .55) - .5));
        float ridge = (1. - smoothstep(.007, .055, vx)) * (1. - u);
        float veinsMask = .75 * veins * (1. - vx) + ridge;
        float flecks = val(R0 * 162.);
        n = perturb(P, n, .0025 * veinsMask + .001 * flecks + .001 * smaller);
        float3 leaf = lerp(float3(.014, .086, .006), float3(.127, .321, .020),
                           sat(.44 * w + .38 * flecks + .54 * veinsMask + .08 * smaller));
        c = leaf * (.37 + .72 * sat(dot(key, n)) + .76 * sat(-dot(key, n)) + .36 * sat(dot(rim, n))) *
            (.55 + .45 * shade);
        c += float3(.114, .12, .037) * veinsMask * shade + .42 * glossy(n, v, .45, .034, shade);
    } else if (type < 2.5) {
        c = float3(.054, .019, .005) * (.6 + .54 * w) * (.3 + sat(dot(n, key)));
    } else if (type < 3.5) {
        c = float3(.925, .933, .86) * (.38 + .91 * sat(dot(n, key)) * shade) + glossy(n, v, .243, .049, shade);
    } else {
        c = float3(1., .59, .13) * (.14 + glossy(n, v, .24, .81, shade));
    }
    return surface(c, eyeDepth(input.P));
}

float4 WoodPS(Pixel input, bool front : SV_IsFrontFace) : SV_Target {
    float3 P = input.P;
    float3 p = P, n = normalize(front ? input.N : -input.N), v = normalize(cameraPosition - P);
    float a = .88 * p.x - .48 * p.z, b = .88 * p.z + .48 * p.x;
    float plank = floor(b / 1.83);
    float seam = smoothstep(.0, .005, abs(frac(b / 1.83) - .5));
    float3 uvw = float3(a * .4, plank * 37., b * 3.);
    float warp = fbm(uvw);
    float grain = fbm(float3(a * .79, plank * 23., b * 15. + warp * 4.));
    float fiber = val(float3(a * 4.5, plank * 17., (b + warp * .083) * 119.));
    float3 c =
        lerp(float3(.053, .017, .006), float3(.31, .113, .034), sat(grain * 1.25 + .6 * warp + .30 * fiber - .53));
    c *= .61 + .5 * val((plank * 3.4).xxx);
    c *= seam * (.87 + .21 * fiber);
    float r = length(p.xz - root.xz);
    float contact = .24 + .76 * smoothstep(2.52, 4.04, r);
    float ambient = .175 + .53 * smoothstep(7., 2.8, r);
    c *= ambient * contact;
    c += float3(.09, .056, .036) * brdf(n, v, key, .50, .09) * contact;
    return surface(c, eyeDepth(input.P));
}

float4 LinenPS(Pixel input, bool front : SV_IsFrontFace) : SV_Target {
    float3 P = input.P, R0 = input.color;
    float3 p = R0, n = normalize(front ? input.N : -input.N), v = normalize(cameraPosition - P);
    float band = abs(p.x);
    float w = val(p * 143.);
    float fine = .5 + .5 * sin(p.x * 610.) * sin(p.z * 620.);
    n = detail(n, p, 125., .13);
    float metallic = smoothstep(.009, .006, abs(band - 1.225)) + smoothstep(.019, .015, abs(band - 1.28));
    float shade = .25 + .84 * sat(dot(n, key)) + .23 * n.y;
    float3 c = lerp(float3(.36, .0095, .02), float3(.91, .49, .144), sat(metallic));
    c *= 1. + .24 * (val(p * 41.) - .5) + .25 * (fine - .5) + .22 * (w - .5);
    c += float3(.095, .048, .043) * pow(1. - sat(dot(n, v)), 2.1);
    c *= shade * (.17 + .83 * smoothstep(2.4, 3.83, length(P.xz - root.xz)));
    return surface(c, eyeDepth(input.P));
}

float4 SkyPS(Pixel input, bool front : SV_IsFrontFace) : SV_Target {
    float3 P = input.P;
    float3 d = normalize(P - cameraPosition);
    float3 c = studio(d);
    if (capture < .5) {
        float a = fbm(d * 4.);
        c = float3(.028, .009, .003) * (.15 + a) * (.6 + .7 * d.y) + float3(.011, .014, .004) * a;
    }
    return surface(c, eyeDepth(input.P));
}

float4 NeedlesPS(Pixel input, bool front : SV_IsFrontFace) : SV_Target {
    float3 P = input.P;
    float3 col = input.color;
    if (length(cameraPosition) > 8. && eyeDepth(input.P) < 7.96) discard;
    float3 n = normalize(input.N);
    float3 v = normalize(cameraPosition - P);
    float3 key = float3(-.75, .56, -.34);
    float k = .15 + .67 * abs(dot(n, key)) + .10 * n.y;
    float glint = pow(max(0., abs(dot(n, normalize(key + v)))), 32.);
    float3 c = col * k + float3(.156, .19, .179) * glint * .42;
    c *= .43 + .37 * smoothstep(-.25, .3, P.y);
    return surface(c, eyeDepth(input.P));
}

float4 HollyPS(Pixel input, bool front : SV_IsFrontFace) : SV_Target {
    float3 P = input.P;
    if (length(cameraPosition) > 8. && eyeDepth(input.P) < 8.04) discard;
    float3 n = normalize(front ? input.N : -input.N), v = normalize(cameraPosition - P);
    float y = sat(dot(n, key));
    float3 c = float3(.44, .003, .008) * (.21 + .98 * y + .32 * n.y + .09 * val(P * 74.));
    c += float3(.09, .015, .005) * pow(1. - sat(dot(v, n)), 2.);
    c += .61 * brdf(n, v, key, .245, .053) * float3(1., .88, .8);
    c += .46 * brdf(n, v, rim, .216, .049) * float3(1., .66, .33);
    return surface(c, eyeDepth(input.P));
}

float4 BranchPS(Pixel input) : SV_Target {
    if (length(cameraPosition) > 8. && eyeDepth(input.P) < 8.04) discard;
    return surface(input.color, eyeDepth(input.P));
}
float4 BulbPS(Pixel input) : SV_Target {
    if (length(cameraPosition) > 8. && eyeDepth(input.P) < 10.27) discard;
    return surface(input.color, eyeDepth(input.P));
}
float4 GlowPS(Pixel input) : SV_Target {
    float r = length(input.tex);
    float core = 1. - smoothstep(.42, .457, r);
    float light = (core * (.84 + .45 * smoothstep(.361, .415, r)) + .56 * exp(-r * 4.65) + .057 * exp(-r * 1.92)) *
                  (1. - smoothstep(.71, 1., r));
    return float4(float3(1.67, .681, .133) * input.color * light, 0);
}
