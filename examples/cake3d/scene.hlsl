// Scene passes. The C++ matrices are DirectXMath row matrices, loaded here as columns.
cbuffer Scene : register(b0) {
    float4x4 viewProjection, shadowMatrix, mirrorMatrix;
    float3 cameraPosition;
    uint environmentPass;
    float3 trayPosition;
    float now;
    float3 bowlPosition;
    float ripple;
    float3 handleAxis;
    float settle;
    float3 garnishPosition;
    float focus;
    float4 sway[9];
    float4 press;
    float3 push;
    uint mainPass;
    float4 biteJiggle;
    float3 pivot;
    float warp;
    float2 viewportBottomLeft;
};

cbuffer Object : register(b1) {
    float4x4 modelMatrix;
    uint isBite, hasGarnish, garnishKind, padding;
};

// GarnishKind in renderer.cpp.
static const uint garnishBerry = 0;
static const uint garnishMint = 1;
static const uint garnishCalyx = 2;
static const uint garnishSugar = 3;
static const uint garnishGold = 4;

struct Vertex {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    float3 color : COLOR0;
};

struct Pixel {
    float4 clip : SV_Position;
    float3 worldPos : TEXCOORD0;
    float3 worldNormal : TEXCOORD1;
    // Rest position for rigid and deformable meshes. GarnishVS supplies per-material coordinates.
    float3 materialPos : TEXCOORD2;
    float2 uv : TEXCOORD3;
    float3 color : COLOR0;
};

float3 DeformPudding(float3 position) {
    float4 jiggle = isBite != 0 ? biteJiggle : float4(0, 0, warp, 0);
    // Gravity-driven relaxation of the two longest rivulets along the mold.
    float drop1 = length((position.xz - float2(0.192, 1.481)) * float2(1.9, 0.68));
    float drop2 = length((position.xz - float2(-1.26, 0.942)) * float2(0.91, 0.86));
    float weight = smoothstep(0.10, 0.52, position.y) * (1.0 - smoothstep(0.67, 1.41, position.y));
    float dropOffset =
        settle * weight
        * (0.157 * (1.0 - smoothstep(0.14, 0.54, drop1)) + 0.082 * (1.0 - smoothstep(0.14, 0.51, drop2)));
    position.y += dropOffset;
    position.xz *= 1.0 - dropOffset * 0.105;
    if (isBite != 0) {
        float3 relativeToPivot = position - pivot;
        return position + float3(jiggle.x, jiggle.y, jiggle.z) * relativeToPivot.y
               + float3(relativeToPivot.x, -2.0 * relativeToPivot.y, relativeToPivot.z) * jiggle.w;
    }

    // Interpolate between the nine simulated layers before applying local spoon pressure.
    float heightRatio = clamp(position.y / 1.6, 0.0, 1.0);
    float layerIndex = heightRatio * 7.999;
    int i = int(layerIndex);
    float4 layer = lerp(sway[i], sway[i + 1], frac(layerIndex));
    float2 offset = layer.xz;
    float shearAmount = layer.w;
    float2 shear =
        float2(position.x * shearAmount + position.z * jiggle.z, -position.z * shearAmount + position.x * jiggle.z)
        * heightRatio;
    float3 deformed = position + float3(offset.x + shear.x, position.y * layer.y, offset.y + shear.y);
    deformed.xz -= position.xz * layer.y * 0.43;
    deformed.y -= (dot(position.xz, offset) * 0.176 + dot(offset, offset) * 0.19) * heightRatio;

    float3 pressDelta = position - press.xyz;
    float distanceSquared = dot(pressDelta, pressDelta * float3(1.0, 0.82, 1.0));
    float stress = exp(-distanceSquared * 4.5) * smoothstep(0.0, 0.32, heightRatio);
    deformed += press.w * stress * (push + float3(pressDelta.x, 0.28 * pressDelta.y, pressDelta.z) * 1.02);
    return deformed;
}

Pixel ProjectVertex(Vertex vertex, float3 localPos, float3 localNormal) {
    Pixel output;
    output.materialPos = vertex.position;
    output.uv = vertex.uv;
    output.color = vertex.color;
    float4 worldPos = mul(modelMatrix, float4(localPos, 1));
    output.worldPos = worldPos.xyz;
    output.worldNormal = normalize(mul((float3x3)modelMatrix, localNormal));
    output.clip = mul(viewProjection, worldPos);
    return output;
}

Pixel MeshVS(Vertex vertex) {
    return ProjectVertex(vertex, vertex.position, vertex.normal);
}

Pixel PuddingVS(Vertex vertex) {
    float3 normal = vertex.normal;
    float3 tangent = normalize(cross(normal, abs(normal.y) > 0.84 ? float3(1, 0, 0) : float3(0, 1, 0)));
    float3 bitangent = cross(normal, tangent);
    float offset = 0.012;
    float3 tangentDelta =
        DeformPudding(vertex.position + tangent * offset) - DeformPudding(vertex.position - tangent * offset);
    float3 bitangentDelta =
        DeformPudding(vertex.position + bitangent * offset) - DeformPudding(vertex.position - bitangent * offset);
    return ProjectVertex(vertex, DeformPudding(vertex.position), normalize(cross(tangentDelta, bitangentDelta)));
}

Pixel GarnishVS(Vertex vertex) {
    Pixel output = MeshVS(vertex);
    // Unit sphere coordinates on berries; unscaled polyhedron coordinates on sugar and gold.
    if (garnishKind == garnishBerry) {
        output.materialPos = vertex.normal / float3(1, 0.963, 1);
    } else if (garnishKind == garnishSugar || garnishKind == garnishGold) {
        output.materialPos = vertex.color;
    }
    return output;
}

Pixel GlowVS(Vertex vertex) {
    Pixel output = (Pixel)0;
    output.clip = mul(viewProjection, float4(vertex.position, 1));
    float radius = vertex.normal.x;
    float defocus = 1.0 - focus / max(0.1, output.clip.w);
    float size = radius * (0.093 + 0.19 * min(1.0, abs(defocus) * 2.07));
    if (environmentPass != 0) {
        size = radius * 0.105;
    } else if (output.clip.w < focus + 1.12) {
        size = 0.0;
    }
    output.uv = vertex.uv * 2.0 - 1.0;
    output.color = 0.39 + 0.72 * radius;
    float2 scale = float2(length(viewProjection[0].xyz), length(viewProjection[1].xyz));
    output.clip.xy += (vertex.uv - 0.5) * size * 3.85 * scale;
    return output;
}

Texture2D noiseMap : register(t0);
Texture2D shadowMap : register(t1);
Texture2D roomAtlas : register(t2);
Texture2D mirrorTexture : register(t3);
Texture2D spoonAtlas : register(t4);
SamplerState wrapSampler : register(s0);
SamplerState pointSampler : register(s1);
SamplerState linearSampler : register(s2);

// The 64 slices are stacked with one wrapped row on either side for bilinear Y filtering.
float3 Noise3(float3 p) {
    float z = p.z - 0.5;
    float2 uv = float2(p.x / 64.0, (frac(p.y / 64.0) * 64.0 + 1.0 + 66.0 * floor(z)) / (64.0 * 66.0));
    float3 a = noiseMap.SampleLevel(wrapSampler, uv, 0).rgb;
    float3 b = noiseMap.SampleLevel(wrapSampler, uv + float2(0, 1.0 / 64.0), 0).rgb;
    return lerp(a, b, frac(z));
}

// 3x2 cube atlas (+X,-X,+Y,-Y,+Z,-Z) with per-face mip footprints.
float3 SampleCubeAtlas(Texture2D atlas, float3 direction, float lod) {
    float3 magnitude = abs(direction);
    float2 uv;
    uint face;
    if (magnitude.x >= max(magnitude.y, magnitude.z)) {
        face = direction.x > 0 ? 0 : 1;
        uv = float2(sign(direction.x) * direction.z, -direction.y) / magnitude.x;
    } else if (magnitude.y >= magnitude.z) {
        face = direction.y > 0 ? 2 : 3;
        uv = float2(-direction.x, sign(direction.y) * direction.z) / magnitude.y;
    } else {
        face = direction.z > 0 ? 4 : 5;
        uv = float2(-sign(direction.z) * direction.x, -direction.y) / magnitude.z;
    }
    float margin = exp2(ceil(lod)) / 512.0;
    uv = clamp(0.5 + 0.5 * uv, margin, 1.0 - margin);
    return atlas.SampleLevel(linearSampler, (uv + float2(face % 3, face / 3)) / float2(3, 2), lod).rgb;
}

// Alpha holds eye-space depth in the main HDR pass and opacity in reflection passes.
// Derive distance from the interpolated world position, also used for foliage clipping.
float EyeDepth(float3 worldPos) {
    return dot(viewProjection[3], float4(worldPos, 1.0));
}

float4 SurfaceColor(float3 color, float depth) {
    return float4(color, mainPass != 0 ? depth : 1.0);
}

float ShadowPS(Pixel input) : SV_Target {
    return input.clip.z;
}

static const float PI = 3.14159265;
static const float3 worldUp = float3(0, 1, 0);
static const float3 keyLight = float3(-0.7400, 0.604, -0.296);
static const float3 rimLight = float3(0.673, 0.469, -0.572);

float Clamp01(float x) {
    return clamp(x, 0.0, 1.0);
}

float Square(float x) {
    return x * x;
}

float Pow5(float a) {
    float x = a * a;
    return x * x * a;
}

float Hash(float2 p) {
    float3 h = frac(p.xyx * float3(0.1031, 0.1030, 0.0973));
    h += dot(h, h.yzx + 33.33);
    return frac((h.x + h.y) * h.z);
}

float Noise(float3 p) {
    return Noise3(p).x;
}

float FractalNoise(float3 p) {
    return 0.52 * Noise(p) + 0.27 * Noise(p * 2.31) + 0.144 * Noise(p * 4.91) + 0.066 * Noise(p * 11.2);
}

float Pits(float3 position, float frequency, float width, float gate) {
    float3 scaled = position * frequency;
    float3 id = floor(scaled);
    float3 noise = Noise3(id + 0.5);
    float3 offset = frac(scaled) - 0.5 - (noise - 0.5) * 0.39;
    float distanceToCenter = length(offset);
    float radius = width * (0.5 + 0.5 * noise.z);
    return (1.0 - smoothstep(radius * 0.32, radius, distanceToCenter)) * smoothstep(gate, gate + 0.113, noise.x);
}

// Studio lighting and soft shadows.
float3 BoxLights(float3 worldPos, float3 reflectionDir, float blur) {
    float distanceToCard = (-4.9 - worldPos.z) / min(-0.0001, reflectionDir.z);
    float3 hit = worldPos + distanceToCard * reflectionDir;
    float2 cardPos = hit.xy;
    float cardOffset = cardPos.y - 3.33 + 0.19 * cardPos.x;
    float card = (1.0 - smoothstep(0.23 - blur, 0.23 + blur, abs(cardOffset)))
                 * (1.0 - smoothstep(1.38 - blur, 1.38 + blur, abs(cardPos.x + 2.05)));
    float glint = (1.0 - smoothstep(0.041 - blur * 0.32, 0.041 + blur * 0.32, abs(cardOffset - 0.291)))
                  * (1.0 - smoothstep(0.72 - blur, 0.72 + blur, abs(cardPos.x + 1.54)));
    float3 color = float3(1.18, 1.25, 1.34) * card + float3(1.76, 1.72, 1.58) * glint;
    if (reflectionDir.z >= -0.04) {
        color = (0.0).xxx;
    }
    float stripOffset = (worldPos.y - 1.0) * 0.055;
    float strip =
        (1.0 - smoothstep(0.042 - blur * 0.09, 0.042 + blur * 0.09, abs(reflectionDir.z + 0.296 - stripOffset)))
        * smoothstep(-0.17, 0.05, reflectionDir.y) * (1.0 - smoothstep(0.44, 0.57, reflectionDir.y));
    float strip2 =
        (1.0 - smoothstep(0.018 - blur * 0.07, 0.018 + blur * 0.07, abs(reflectionDir.z - 0.014 - stripOffset)))
        * smoothstep(-0.22, -0.07, reflectionDir.y) * (1.0 - smoothstep(0.53, 0.68, reflectionDir.y));
    color += float3(4.2, 4.3, 4.41) * (strip + strip2 * 0.79) * smoothstep(0.02, 0.41, -reflectionDir.x);
    float glow =
        exp(-Square((reflectionDir.z - 0.014 - stripOffset) * 6.2) - Square((reflectionDir.y - 0.122) * 3.6))
        * smoothstep(0.12, 0.94, -reflectionDir.x);
    color += float3(1.01, 1.02, 1.05) * glow;
    float warmGlint = exp(-Square((reflectionDir.z - 0.16) * 42.0) - Square((reflectionDir.y - 0.164) * 4.6))
                      * smoothstep(0.29, 0.96, reflectionDir.x);
    return color + float3(4.0, 2.9, 1.28) * warmGlint;
}

float LengthSquared(float3 x) {
    return dot(x, x);
}

float LengthSquared(float2 x) {
    return dot(x, x);
}

float3 DetailNormal(float3 normal, float3 position, float frequency, float amplitude) {
    return normalize(normal + (Noise3(position * frequency) - 0.5) * amplitude);
}

float3 PerturbNormal(float3 worldPos, float3 normal, float height) {
    float3 dx = ddx(worldPos);
    float3 dy = ddy(worldPos);
    float3 tangentX = cross(dy, normal);
    float3 tangentY = cross(normal, dx);
    float determinant = dot(dx, tangentX);
    float3 gradient = tangentX * ddx(height) + tangentY * ddy(height);
    return normalize(abs(determinant) * normal - sign(determinant) * gradient);
}

float ShadowAt(float2 pixel, float3 worldPos, float3 normal) {
    float4 clipPos = mul(shadowMatrix, float4(worldPos + normal * 0.005, 1.0));
    float3 shadowCoord = clipPos.xyz / clipPos.w * float3(0.5, -0.5, 1) + float3(0.5, 0.5, 0);
    if (any(abs(shadowCoord.xy - 0.5) > 0.499) || shadowCoord.z < 0.0 || shadowCoord.z > 1.0) {
        return 1.0;
    }
    float receiverDepth = shadowCoord.z - 0.0006;
    float blocker = 0.0;
    float blockerCount = 0.00001;
    // Seed the spiral relative to the bottom left of each cube face.
    // Sample the same spiral in the Y-down shadow texture.
    float2 fragCoord = (pixel - viewportBottomLeft) * float2(1, -1);
    float angle = Hash(fragCoord) * 6.283;
    float2 direction = float2(cos(angle), -sin(angle));

    for (int i = 0; i < 10; i++) {
        direction = -0.73737 * direction + 0.67549 * float2(direction.y, -direction.x);
        float sampleDepth =
            shadowMap.SampleLevel(pointSampler, shadowCoord.xy + 0.031 * direction * sqrt(float(i) * 0.1), 0.0).r;
        float blocked = step(sampleDepth + 0.0003, receiverDepth);
        blockerCount += blocked;
        blocker += (receiverDepth - sampleDepth) * blocked;
    }

    // The blocker distance determines the penumbra for the second sweep.
    float filterRadius = clamp(1.25 * (blocker / blockerCount), 0.0015, 0.077);
    float occlusion = 0.0;
    for (int i = 0; i < 22; i++) {
        direction = -0.73737 * direction + 0.67549 * float2(direction.y, -direction.x);
        float2 offset = filterRadius * direction * sqrt((float(i) + 0.5) / 22.0);
        float sampleDepth = shadowMap.SampleLevel(pointSampler, shadowCoord.xy + offset, 0.0).r;
        occlusion += smoothstep(0.0001, 0.002, receiverDepth - sampleDepth - length(offset) * 0.33);
    }
    return 1.0 - occlusion / 22.0;
}

float Fresnel(float cosi, float f0) {
    return f0 + (1.0 - f0) * Pow5(1.0 - Clamp01(cosi));
}

// Trowbridge-Reitz microfacets, correlated Smith masking and Fresnel.
float SpecularBRDF(float3 normal, float3 viewDir, float3 lightDir, float roughness, float f0) {
    float3 halfDir = normalize(viewDir + lightDir);
    float nDotLight = Clamp01(dot(normal, lightDir));
    float nDotView = max(0.05, dot(normal, viewDir));
    float nDotHalf = Clamp01(dot(normal, halfDir));
    float alpha = roughness * roughness;
    float alphaSquared = alpha * alpha;
    float distribution = alphaSquared / (PI * Square(nDotHalf * nDotHalf * (alphaSquared - 1.0) + 1.0));
    float visibility =
        0.5
        / (nDotLight * sqrt(nDotView * nDotView * (1.0 - alphaSquared) + alphaSquared)
           + nDotView * sqrt(nDotLight * nDotLight * (1.0 - alphaSquared) + alphaSquared) + 0.000001);
    return nDotLight * Fresnel(dot(viewDir, halfDir), f0) * visibility * distribution;
}

float Panel(float2 position, float2 halfSize, float softness) {
    float2 edge = abs(position) - halfSize;
    return 1.0 - smoothstep(-softness, softness, max(edge.x, edge.y));
}

float3 Studio(float3 direction) {
    float y = direction.y;
    float3 color = lerp(float3(0.034, 0.016, 0.009), float3(0.265, 0.189, 0.122), smoothstep(0.04, 0.75, y));
    color += float3(0.11, 0.135, 0.16) * smoothstep(0.24, 0.73, direction.z);
    float x = max(0.05, -direction.x);
    float2 uv = direction.zy / x;
    // Daylight panes, black flags and the linen bounce card.
    if (direction.x < 0.0) {
        float2 paneCenter = uv - float2(-0.38, 0.71);
        float2 bars = abs(frac((paneCenter + float2(0.7, 0.595)) / float2(0.465, 0.59)) - 0.5) * 2.0;
        float frame = 0.36 + 0.64 * (1.0 - smoothstep(0.90, 0.995, max(bars.x, bars.y)));
        color += float3(4.2, 4.5, 4.9) * Panel(paneCenter, float2(0.7, 0.595), 0.023) * frame;
        color += float3(5.5, 5.6, 5.9) * Panel(uv - float2(0.76, 0.57), float2(0.08, 0.42), 0.018);
    }
    if (direction.x > 0.0) {
        float2 u = direction.zy / direction.x;
        color += float3(0.95, 0.81, 0.68) * Panel(u - float2(0.96, 0.57), float2(0.54, 0.48), 0.075);
        color += float3(5.2, 3.55, 2.1) * Panel(u - float2(-0.92, 0.61), float2(0.14, 0.5), 0.055);
        color += float3(0.66, 0.65, 0.61) * Panel(u - float2(-0.39, 0.94), float2(0.18, 0.65), 0.14);
    }
    if (y > 0.0) {
        float2 t = direction.xz / y;
        color += float3(0.7, 0.77, 0.91) * Panel(t - float2(-0.21, 0.02), float2(0.42, 0.64), 0.08);
        color += float3(2.5, 1.55, 0.83) * Panel(t - float2(0.4, -1.38), float2(1.34, 0.14), 0.07);
    }
    if (direction.z > 0.0) {
        float2 t = direction.xy / direction.z;
        color += float3(0.44, 0.44, 0.4) * Panel(t - float2(-0.04, 0.35), float2(0.83, 0.41), 0.05);
        color -= (0.35).xxx * Panel(t - float2(0.02, 0.35), float2(0.187, 0.29), 0.03);
    }
    return max((0.006).xxx, color);
}

float3 RoomReflection(float3 direction, float roughness) {
    return SampleCubeAtlas(roomAtlas, direction, max(0.0, log2(1.0 + roughness * roughness * 165.0))).rgb;
}

float3 Glossy(float3 normal, float3 viewDir, float roughness, float f0, float visibility) {
    float3 reflectionDir = reflect(-viewDir, normal);
    float3 environment = RoomReflection(reflectionDir, roughness);
    float reflectance = Fresnel(dot(normal, viewDir), f0);
    float3 specular = environment * reflectance * (1.0 - roughness * 0.48);
    specular += float3(1.15, 1.13, 1.1)
                * SpecularBRDF(normal, viewDir, keyLight, sqrt(0.055 + roughness * roughness), f0) * visibility;
    specular +=
        float3(0.58, 0.35, 0.14) * SpecularBRDF(normal, viewDir, rimLight, sqrt(0.026 + roughness * roughness), f0);
    return specular;
}

float2 ProjectToAxes(float3 offset, float3 axis) {
    return float2(dot(offset.xz, axis.xz), dot(offset.xz, float2(-axis.z, axis.x)));
}

float SpoonOcclusion(float3 worldPos) {
    float3 delta = worldPos - bowlPosition;
    float2 offset = ProjectToAxes(delta, handleAxis);
    float height = max(0.0, -delta.y);
    float bowl = exp(-LengthSquared(offset / float2(0.63 + height * 0.18, 0.43 + height * 0.18)) * 1.6)
                 / (1.0 + 3.0 * height * height);
    float handle = exp(-Square(offset.y / (0.117 + height * 0.15))) * smoothstep(0.26, 0.8, offset.x)
                   * (1.0 - smoothstep(3.6, 4.4, offset.x)) / (1.0 + 7.0 * height * height);
    return Clamp01((bowl + handle) * smoothstep(-0.5, 0.03, -delta.y));
}

// Pudding and scooped bite. World coordinates track contact; local coordinates keep the glaze on the mesh.
float PuddingContactOcclusion(float3 worldPos, float localHeight) {
    float occlusion = 1.0 - 0.39 * SpoonOcclusion(worldPos);
    if (hasGarnish == 0) {
        return occlusion;
    }
    float skinAO = exp(-LengthSquared((worldPos - garnishPosition) / float3(0.40, 0.30, 0.32)) * 0.8);
    occlusion *= 1.0 - skinAO * 0.72;
    float2 berryOffset = worldPos.xz - garnishPosition.xz;
    float nearBerry = max(exp(-LengthSquared((berryOffset - float2(0.189, 0.051)) / float2(0.195, 0.162))),
                          exp(-LengthSquared((berryOffset + float2(0.204, -0.039)) / float2(0.217, 0.177))));
    occlusion *= 1.0 - 0.67 * nearBerry * smoothstep(1.41, 1.54, localHeight);
    return occlusion;
}

struct CustardDetail {
    float marbling;
    float micro;
    float spots;
    float pores;
};

CustardDetail SampleCustardDetail(float3 localPos, float glazeMask) {
    CustardDetail detail;
    detail.marbling = FractalNoise(localPos * float3(6, 2.5, 6));
    detail.micro = Noise(localPos * 122.0);
    detail.spots = Pits(localPos, 28.0, 0.187, 0.772) * (1.0 - glazeMask);
    detail.pores = Pits(localPos, 15.36, 0.217, 0.796) * (1.0 - glazeMask);
    return detail;
}

float3 CustardTint(float3 localPos, float freshCut, CustardDetail detail) {
    float3 tint = lerp(float3(1.0, 0.743, 0.377), float3(1.0, 0.807, 0.449), freshCut);
    tint *= 1.0 + (detail.marbling - 0.48) * 0.087 + (detail.micro - 0.5) * 0.03;
    tint *= 1.0 - detail.spots * 0.39 - detail.pores * 0.31;
    float fleck = Pits(localPos + 5.0, 27.0, 0.212, 0.839) + Pits(localPos - 7.0, 46.6, 0.201, 0.806);
    tint *= 1.0 - float3(0.32, 0.47, 0.58) * fleck * (0.55 + 0.28 * smoothstep(1.03, 1.52, localPos.y));
    return tint;
}

float3 GlazeTransmittance(float3 localPos, float angle, float marbling, float caramelDistance) {
    float y = localPos.y;
    float opticalDepth = lerp(1.62, 0.637, smoothstep(0.022, 0.25, 1.6 - y));
    opticalDepth +=
        0.45 * (marbling - 0.5) + 0.092 * sin(13.0 * angle) * smoothstep(0.84, 1.38, length(localPos.xz));
    opticalDepth *= 0.69 + 0.31 * smoothstep(0.006, 0.042, abs(caramelDistance));
    opticalDepth += 0.092 * smoothstep(-1.0, 1.0, localPos.z) + 0.076 * sin(localPos.x * 4.0 + localPos.z * 2.0);
    opticalDepth *= 1.0 - 0.124 * smoothstep(1.1, 1.48, length(localPos.xz));
    float glassPool = Noise(localPos * 12.0);
    opticalDepth += 0.02 * glassPool;
    opticalDepth *= 1.0 - 0.24 * smoothstep(0.023, 0.05, caramelDistance);
    return exp(-float3(0.988, 2.519, 6.31) * opticalDepth);
}

float4 PuddingPS(Pixel input, bool front : SV_IsFrontFace) : SV_Target {
    float3 worldPos = input.worldPos;
    float3 localPos = input.materialPos;
    float3 normal = normalize(front ? input.worldNormal : -input.worldNormal);
    float3 viewDir = normalize(cameraPosition - worldPos);
    float3 scatter = input.color;

    // The volume mesh stores caramel distance and cut depth in the two UV channels.
    float caramelDistance = input.uv.x;
    float cutDepth = input.uv.y;
    float angle = atan2(localPos.x, localPos.z);
    float y = localPos.y;
    float freshCut = smoothstep(0.003, 0.041, cutDepth);
    float glazeMask = 1.0 - smoothstep(-0.009, 0.008, caramelDistance);
    float caramelMask = Clamp01(1.0 - smoothstep(-0.072, 0.108, caramelDistance));
    float rimFilm = (1.0 - smoothstep(0.015, 0.16, caramelDistance)) * (1.0 - freshCut);

    // Pores and fresh-cut texture perturb the deformed normal.
    CustardDetail detail = SampleCustardDetail(localPos, glazeMask);
    float crag =
        Noise(localPos * 50.0) * 0.0032 + Noise(localPos * 132.0) * 0.0017 + Noise(localPos * 20.0) * 0.008;
    float height = freshCut * crag
                   + (0.00065 * Noise(localPos * 36.0) - 0.0081 * detail.pores - 0.00341 * detail.spots
                      + 0.0015 * Noise(localPos * 11.0))
                         * (1.0 - glazeMask * 0.9);
    normal = PerturbNormal(worldPos, normal, height);
    normal = DetailNormal(normal, localPos, 9.0, lerp(0.044, 0.011, glazeMask) + freshCut * 0.02);
    normal = DetailNormal(normal, localPos, 73.0, lerp(0.034, 0.005, glazeMask) + freshCut * 0.09);
    float roughness = lerp(0.17, 0.066, glazeMask) + 0.052 * (detail.micro - 0.48) + freshCut * 0.07;

    // Shadow, spoon and fruit contact, then self-occlusion at the cut.
    float nDotKey = Clamp01(dot(normal, keyLight));
    float nDotRim = Clamp01(dot(normal, rimLight));
    float nDotView = Clamp01(dot(normal, viewDir));
    float shade = ShadowAt(input.clip.xy, worldPos, normal);
    float occlusion = PuddingContactOcclusion(worldPos, y);
    float ambientOcclusion = 0.67 + 0.33 * smoothstep(0.01, 0.29, y);
    float cutAO = 1.0;
    if (isBite != 0) {
        ambientOcclusion = lerp(0.59, 1.0, smoothstep(-0.50, -0.17, y - pivot.y));
    } else {
        cutAO = 1.0 - freshCut * 0.35 * smoothstep(0.047, 0.39, cutDepth);
    }

    // Normalized finite-volume diffuse exitance, with the short-path
    // single-scatter lobe evaluated against the deformed normal.
    float3 tint = CustardTint(localPos, freshCut, detail);
    float3 diffuse = scatter * float3(0.95, 1.12, 1.27);
    float3 soft = float3(0.26, 0.239, 0.196) + float3(0.087, 0.085, 0.079) * normal.y;
    float3 direct = float3(1.05, 1.081, 1.137) * nDotKey * shade + float3(0.63, 0.42, 0.223) * nDotRim;
    float3 indirect = float3(0.194, 0.115, 0.051) * exp(-y * 2.4)
                      + float3(0.31, 0.35, 0.41) * Clamp01(dot(normal, float3(-0.7, 0.39, 0.62)));
    float3 puddingColor =
        tint * (diffuse * (0.68 + 0.32 * shade) + 0.54 * (direct + soft + indirect)) * ambientOcclusion * cutAO;
    puddingColor += float3(0.29, 0.201, 0.102) * pow(1.0 - nDotView, 2.0) * smoothstep(0.09, 0.75, y);
    puddingColor *= lerp((1.0).xxx, float3(1.0, 0.73, 0.34), rimFilm * 0.84);
    puddingColor *= lerp(float3(0.81, 0.49, 0.21), (1.0).xxx, smoothstep(0.03, 0.23, y));

    // Caramel absorption varies with the thickness of the glaze.
    float3 transmittance = GlazeTransmittance(localPos, angle, detail.marbling, caramelDistance);
    float3 caramelBase =
        (0.46 + 0.32 * shade + 0.30 * nDotKey + 0.24 * nDotRim) * transmittance * float3(1.09, 0.91, 0.61);
    caramelBase += float3(0.008, 0.001, 0.0004);
    caramelBase += float3(0.132, 0.052, 0.008) * (1.0 - nDotView) * smoothstep(0.04, 0.24, 1.6 - y);
    caramelBase *= 1.0 + 0.024 * (detail.micro - 0.5);
    caramelBase *= 1.0 - 0.5 * smoothstep(0.935, 0.984, Noise(localPos * 62.0));
    float shadowFactor = 1.0 - 0.64 * (1.0 - shade);
    float3 color = lerp(puddingColor, caramelBase * shadowFactor, lerp(caramelMask, glazeMask, 0.61)) * occlusion;

    // Reflections from the studio, plate and fruit.
    float baseReflectance = 0.037;
    float3 reflectionDir = reflect(-viewDir, normal);
    float3 specular = Glossy(normal, viewDir, roughness, baseReflectance, shade);
    if (reflectionDir.y < -0.02) {
        float distanceToTray = -(worldPos.y - trayPosition.y) / reflectionDir.y;
        float2 trayHit = worldPos.xz - trayPosition.xz + reflectionDir.xz * distanceToTray;
        float trayRadius = length(trayHit);
        float3 trayColor =
            lerp(float3(0.44, 0.12, 0.026), float3(0.74, 0.65, 0.51), smoothstep(2.1, 2.4, trayRadius));
        specular +=
            trayColor * (1.0 - smoothstep(3.15, 3.8, trayRadius)) * Fresnel(nDotView, baseReflectance) * 0.76;
    }
    float3 toGarnish = garnishPosition - worldPos;
    float garnishDistance = length(toGarnish - reflectionDir * max(0.0, dot(toGarnish, reflectionDir)));
    specular += BoxLights(worldPos, reflectionDir, 0.054 + roughness * 0.67) * Fresnel(nDotView, 0.044)
                * (0.59 + 0.41 * shade);

    // Combine the transmitted caustic with the specular layer.
    float thickSpot = smoothstep(0.06, 0.13, 1.6 - y) * glazeMask;
    float3 caustic = float3(0.27, 0.11, 0.019) * pow(Clamp01(dot(-normal, keyLight)), 2.0) * thickSpot;
    color += caustic * (1.0 - smoothstep(0.18, 0.57, 1.6 - y));
    if (hasGarnish != 0) {
        specular *= 1.0 - 0.79 * (1.0 - smoothstep(0.05, 0.38, garnishDistance));
        specular += float3(0.24, 0.009, 0.003) * exp(-garnishDistance * garnishDistance * 12.0)
                    * Fresnel(nDotView, baseReflectance);
    }
    color = color * (1.0 - 0.68 * Fresnel(nDotView, baseReflectance))
            + specular * (0.95 + 0.41 * glazeMask) * (0.58 + 0.42 * occlusion);
    return SurfaceColor(color, EyeDepth(input.worldPos));
}

// Tableware: the pool and porcelain both reflect the main scene.
float3 PlanarReflection(float3 worldPos, float3 normal, float3 viewDir, float roughness) {
    float3 reflectionDir = reflect(-viewDir, normal);
    float3 sky = RoomReflection(reflectionDir, roughness);
    if (reflectionDir.y < -0.04) {
        return sky;
    }
    float3 deviation = reflectionDir - reflect(-viewDir, worldUp);
    float3 reflectedPos =
        worldPos + float3(deviation.x, -worldPos.y + trayPosition.y, deviation.z) * float3(1.34, 0.0, 1.34);
    float4 mirrorClip = mul(mirrorMatrix, float4(reflectedPos, 1.0));
    float2 mirrorUV = mirrorClip.xy / mirrorClip.w * float2(0.5, -0.5) + 0.5;
    float4 mirrorSample = mirrorTexture.SampleLevel(linearSampler, mirrorUV, roughness * 10.0 + 0.15);
    float inside = 1.0 - smoothstep(0.44, 0.5, max(abs(mirrorUV.x - 0.5), abs(mirrorUV.y - 0.5)));
    return lerp(sky, mirrorSample.rgb + sky * (1.0 - mirrorSample.a), inside);
}

// The plate and caramel pool share contact shadows, but have different surface normals and reflections.
struct TableLighting {
    float shadow;
    float nDotKey;
    float occlusion;
    float flutedRadius;
    float contact;
    float poolLight;
    float castShadow;
};

TableLighting EvaluateTableLighting(Pixel input, float3 normal, float radius, float angle) {
    float3 worldPos = input.worldPos;
    float3 localPos = input.materialPos;
    TableLighting lighting;
    lighting.shadow = ShadowAt(input.clip.xy, worldPos, normal);
    lighting.nDotKey = Clamp01(dot(normal, keyLight));
    lighting.occlusion = 1.0 - 0.71 * SpoonOcclusion(worldPos);
    lighting.flutedRadius = radius - 0.074 * cos(angle * 14.0) + 0.017 * cos(angle * 28.0);
    lighting.contact = 1.0 - 0.77 * exp(-max(0.0, lighting.flutedRadius - 1.55) * 3.1);
    lighting.poolLight = lighting.shadow * 0.62 + 0.38;
    float closeToBowl =
        exp(-LengthSquared(ProjectToAxes(worldPos - bowlPosition, handleAxis) / float2(0.378, 0.304)) * 1.14)
        * exp(-Square(max(0.0, bowlPosition.y - worldPos.y) * 5.86));
    lighting.occlusion *= 1.0 - closeToBowl * 0.62;
    lighting.castShadow = exp(-Square((localPos.x - 1.96) * 1.28) - Square((localPos.z - 0.89) * 0.68));
    return lighting;
}

float4 CaramelPS(Pixel input, bool front : SV_IsFrontFace) : SV_Target {
    float3 worldPos = input.worldPos;
    float3 localPos = input.materialPos;
    float3 normal = normalize(front ? input.worldNormal : -input.worldNormal);
    float3 viewDir = normalize(cameraPosition - worldPos);
    float radius = length(localPos.xz);
    float angle = atan2(localPos.x, localPos.z);
    TableLighting lighting = EvaluateTableLighting(input, normal, radius, angle);

    float edge = input.uv.x;
    float damp = smoothstep(0.0, 0.4, edge);
    float rippleHeight =
        damp * (sin(angle * 4.0 + radius * 18.0 - now * 11.0) + sin(radius * 22.0 - now * 16.0 + angle * 2.0))
        * 0.006 * ripple;
    float meniscus = exp(-max(0.0, lighting.flutedRadius - 1.604) * 13.0);
    normal = PerturbNormal(worldPos, normal,
                           rippleHeight + 0.037 * meniscus + Noise(localPos * 13.0) * 0.00026
                               + 0.0012 * Noise(localPos * 3.0) + 0.011 * exp(-edge * 21.0));
    float reflectance = Fresnel(dot(normal, viewDir), 0.042);
    float thickness = 0.93 + 0.25 * smoothstep(2.19, 1.62, lighting.flutedRadius) + 0.047 * cos(5.0 * angle)
                      + 0.049 * sin(angle * 4.0 + 1.0);
    thickness *= 0.37 + 0.64 * smoothstep(0.002, 0.16, edge);
    thickness += 0.035 * sin(angle * 4.0) + 0.03 * cos(angle * 9.0) + 0.045 * Noise(localPos * 6.0);
    float3 transmittance = exp(-float3(0.765, 1.984, 4.52) * thickness * 1.425);

    float3 color = float3(1.21, 0.978, 0.7) * transmittance * lighting.poolLight * lighting.contact
                   * lighting.occlusion * (1.0 - 0.295 * lighting.castShadow);
    color += float3(0.13, 0.055, 0.01) * exp(-Square((edge - 0.027) * 40.0)) * lighting.poolLight;
    color *= 1.0 - 0.47 * meniscus;
    color += float3(0.077, 0.015, 0.003) * exp(-Square((lighting.flutedRadius - 1.927) * 5.0));
    color *= 1.0 - 0.59 * (1.0 - smoothstep(0.0, 0.011, edge));
    color += float3(0.04, 0.02, 0.002) * exp(-Square((edge - 0.09) * 14.0));

    color = color * (1.0 - reflectance) + PlanarReflection(worldPos, normal, viewDir, 0.082) * reflectance * 1.35;
    color += BoxLights(worldPos, reflect(-viewDir, normal), 0.15) * reflectance * 0.69;
    color += SpecularBRDF(normal, viewDir, keyLight, 0.15, 0.035) * lighting.shadow * float3(1.2, 1.17, 1.08)
             + SpecularBRDF(normal, viewDir, rimLight, 0.188, 0.037) * float3(0.85, 0.53, 0.28);
    return SurfaceColor(color, EyeDepth(worldPos));
}

float4 PorcelainPS(Pixel input, bool front : SV_IsFrontFace) : SV_Target {
    float3 worldPos = input.worldPos;
    float3 localPos = input.materialPos;
    float3 normal = normalize(front ? input.worldNormal : -input.worldNormal);
    float3 viewDir = normalize(cameraPosition - worldPos);
    float radius = length(localPos.xz);
    float angle = atan2(localPos.x, localPos.z);
    float grain = Noise(localPos * 105.0);
    TableLighting lighting = EvaluateTableLighting(input, normal, radius, angle);

    normal = DetailNormal(normal, localPos, 15.0, 0.012);
    float nDotView = Clamp01(dot(normal, viewDir));
    float3 dye = float3(1.0, 0.958, 0.89);
    float sunlight = lighting.nDotKey * 1.235 * lighting.shadow;
    float fill = 0.22 * Clamp01(dot(normal, rimLight));
    float3 white = dye
                   * (float3(0.234, 0.226, 0.21) + float3(0.135, 0.132, 0.115) * normal.y
                      + sunlight * float3(0.85, 0.885, 0.915) + fill * float3(1.0, 0.93, 0.82));
    white += float3(0.21, 0.078, 0.012) * exp(-max(radius - 2.1, 0.0) * 4.0);
    white *= 0.97 + 0.04 * grain;
    white *= lerp(0.53, 1.0, smoothstep(-0.18, 0.2, normal.y));
    white *= 1.0 - 0.25 * exp(-Square((radius - 2.06) * 2.14));
    white *= 1.0 - 0.23 * exp(-Square((radius - 2.65) * 3.7));
    white *= 0.96 + 0.17 * cos(angle * 2.0 - 1.45);
    white *= 0.95 + 0.097 * sin(angle * 5.0 + 0.5) * smoothstep(2.56, 3.55, radius);
    white += float3(0.38, 0.37, 0.365) * exp(-Square((angle + 0.91) * 6.7) - Square((radius - 2.87) * 8.1))
             * lighting.shadow;

    float3 reflectionDir = reflect(-viewDir, normal);
    float reflectance = Fresnel(nDotView, 0.049);
    float3 color = white * lighting.occlusion * lighting.contact * (1.0 - reflectance * 0.85)
                   * (1.0 - lighting.castShadow * 0.42);
    color += PlanarReflection(worldPos, normal, viewDir, 0.182) * reflectance * 0.88;
    color += BoxLights(worldPos, reflectionDir, 0.32) * reflectance * 0.45;
    color +=
        1.36 * float3(1.0, 0.95, 0.87) * SpecularBRDF(normal, viewDir, keyLight, 0.207, 0.043) * lighting.shadow;
    color += float3(0.88, 0.62, 0.35) * SpecularBRDF(normal, viewDir, rimLight, 0.22, 0.049);

    // Two narrow bands of gold around the lip.
    float edge = 1.0 - smoothstep(0.010, 0.016, abs(radius - 3.598));
    float goldMask = max(edge, 0.96 * (1.0 - smoothstep(0.004, 0.009, abs(radius - 3.492))));
    goldMask *= smoothstep(0.175, 0.208, localPos.y);
    float3 gilt = float3(1.0, 0.56, 0.192)
                  * (0.105 + RoomReflection(reflectionDir, 0.205) * 0.66
                     + 0.39 * SpecularBRDF(normal, viewDir, keyLight, 0.27, 0.73)
                     + 0.32 * SpecularBRDF(normal, viewDir, rimLight, 0.29, 0.62));
    color = lerp(color, gilt, goldMask);
    return SurfaceColor(color, EyeDepth(input.worldPos));
}

float4 SilverPS(Pixel input, bool front : SV_IsFrontFace) : SV_Target {
    float3 worldPos = input.worldPos;
    float3 localPos = input.materialPos;
    float3 viewDir = normalize(cameraPosition - worldPos);
    float3 normal = normalize(front ? input.worldNormal : -input.worldNormal);
    normal = DetailNormal(normal, localPos * float3(0.3, 1.0, 1.0), 228.0, 0.020);
    normal = DetailNormal(normal, localPos, 19.0, 0.007);
    float3 reflectionDir = reflect(-viewDir, normal);
    float scratches = Noise(localPos * float3(3.0, 140.0, 360.0));
    float roughness = 0.104 + 0.048 * scratches + 0.036 * smoothstep(0.6, 1.3, localPos.x);
    float3 environment = SampleCubeAtlas(spoonAtlas, reflectionDir, log2(1.0 + roughness * roughness * 116.0)).rgb;
    float reflectance = Fresnel(dot(normal, viewDir), 0.94);
    float3 color = (environment * reflectance + 0.018) * float3(0.848, 0.95, 1.102);
    color += reflectance * BoxLights(worldPos, reflectionDir, 0.21) * 0.79;
    color += SpecularBRDF(normal, viewDir, keyLight, 0.176, 0.93) * float3(0.4, 0.398, 0.385);
    color += SpecularBRDF(normal, viewDir, rimLight, 0.21, 0.94) * float3(0.25, 0.18, 0.109);
    color *= 0.92 + 0.08 * scratches;
    color *= 1.0 - 0.20 * smoothstep(0.31, 0.76, localPos.x);
    return SurfaceColor(color, EyeDepth(input.worldPos));
}

float3 ShadeBerry(Pixel input, float3 normal, float3 viewDir, float shade) {
    float micro = Noise(input.materialPos * 82.0);
    float variation = FractalNoise(input.materialPos * 5.0);
    float nDotKey = Clamp01(dot(normal, keyLight));
    float nDotView = Clamp01(dot(normal, viewDir));
    float nDotRim = Clamp01(dot(normal, rimLight));
    float red = 0.34 + 0.21 * variation + 1.13 * nDotKey * shade + 0.4 * nDotRim + 0.13 * pow(1.0 - nDotView, 1.6);
    float3 base = input.color * red * (0.71 + 0.41 * variation + 0.13 * micro);
    float3 color = base * (0.41 + 0.59 * smoothstep(-1.0, 0.38, normal.y));
    color += float3(0.41, 0.026, 0.004) * pow(1.0 - nDotView, 2.6) * (0.4 + 0.6 * nDotKey);
    color += Glossy(normal, viewDir, 0.217 + 0.11 * variation, 0.034, shade);
    return color * (0.46 + 0.54 * shade);
}

float3 ShadeMint(Pixel input, float3 normal, float3 viewDir, float shade) {
    float3 materialPos = input.materialPos;
    float variation = FractalNoise(materialPos * 5.0);
    float across = abs(input.uv.x);
    float along = input.uv.y;
    float distanceLine = abs(frac((along - 0.22 * across + 0.074 * across * across) * 8.5) - 0.5);
    float veins = 1.0 - smoothstep(0.002, 0.052, distanceLine);
    float smallVeins =
        1.0
        - smoothstep(0.015, 0.06, abs(frac(along * 48.0 - across * 6.0 + Noise(materialPos * 85.0) * 0.55) - 0.5));
    float ridge = (1.0 - smoothstep(0.007, 0.055, across)) * (1.0 - along);
    float veinsMask = 0.75 * veins * (1.0 - across) + ridge;
    float flecks = Noise(materialPos * 162.0);
    normal = PerturbNormal(input.worldPos, normal, 0.0025 * veinsMask + 0.001 * flecks + 0.001 * smallVeins);
    float3 leaf = lerp(float3(0.014, 0.086, 0.006), float3(0.127, 0.321, 0.020),
                       Clamp01(0.44 * variation + 0.38 * flecks + 0.54 * veinsMask + 0.08 * smallVeins));
    float3 color = leaf
                   * (0.37 + 0.72 * Clamp01(dot(keyLight, normal)) + 0.76 * Clamp01(-dot(keyLight, normal))
                      + 0.36 * Clamp01(dot(rimLight, normal)))
                   * (0.55 + 0.45 * shade);
    color += float3(0.114, 0.12, 0.037) * veinsMask * shade + 0.42 * Glossy(normal, viewDir, 0.45, 0.034, shade);
    return color;
}

float3 ShadeCalyx(float3 materialPos, float3 normal) {
    float variation = FractalNoise(materialPos * 5.0);
    return float3(0.054, 0.019, 0.005) * (0.6 + 0.54 * variation) * (0.3 + Clamp01(dot(normal, keyLight)));
}

float3 ShadeSugar(float3 normal, float3 viewDir, float shade) {
    return float3(0.925, 0.933, 0.86) * (0.38 + 0.91 * Clamp01(dot(normal, keyLight)) * shade)
           + Glossy(normal, viewDir, 0.243, 0.049, shade);
}

float3 ShadeGold(float3 normal, float3 viewDir, float shade) {
    return float3(1.0, 0.59, 0.13) * (0.14 + Glossy(normal, viewDir, 0.24, 0.81, shade));
}

float4 GarnishPS(Pixel input, bool front : SV_IsFrontFace) : SV_Target {
    float3 normal = normalize(front ? input.worldNormal : -input.worldNormal);
    float3 viewDir = normalize(cameraPosition - input.worldPos);
    float shade = ShadowAt(input.clip.xy, input.worldPos, normal);
    normal = DetailNormal(normal, input.materialPos, 22.0, 0.054);
    float3 color = 0;
    switch (garnishKind) {
    case garnishBerry:
        color = ShadeBerry(input, normal, viewDir, shade);
        break;
    case garnishMint:
        color = ShadeMint(input, normal, viewDir, shade);
        break;
    case garnishCalyx:
        color = ShadeCalyx(input.materialPos, normal);
        break;
    case garnishSugar:
        color = ShadeSugar(normal, viewDir, shade);
        break;
    case garnishGold:
        color = ShadeGold(normal, viewDir, shade);
        break;
    }
    return SurfaceColor(color, EyeDepth(input.worldPos));
}

// Background materials and string lights.
float4 WoodPS(Pixel input, bool front : SV_IsFrontFace) : SV_Target {
    float3 worldPos = input.worldPos;
    float3 normal = normalize(front ? input.worldNormal : -input.worldNormal);
    float3 viewDir = normalize(cameraPosition - worldPos);
    float along = 0.88 * worldPos.x - 0.48 * worldPos.z;
    float across = 0.88 * worldPos.z + 0.48 * worldPos.x;
    float plank = floor(across / 1.83);
    float seam = smoothstep(0.0, 0.005, abs(frac(across / 1.83) - 0.5));
    float3 uvw = float3(along * 0.4, plank * 37.0, across * 3.0);
    float grainWarp = FractalNoise(uvw);
    float grain = FractalNoise(float3(along * 0.79, plank * 23.0, across * 15.0 + grainWarp * 4.0));
    float fiber = Noise(float3(along * 4.5, plank * 17.0, (across + grainWarp * 0.083) * 119.0));
    float3 color = lerp(float3(0.053, 0.017, 0.006), float3(0.31, 0.113, 0.034),
                        Clamp01(grain * 1.25 + 0.6 * grainWarp + 0.30 * fiber - 0.53));
    color *= 0.61 + 0.5 * Noise((plank * 3.4).xxx);
    color *= seam * (0.87 + 0.21 * fiber);
    float trayDistance = length(worldPos.xz - trayPosition.xz);
    float contact = 0.24 + 0.76 * smoothstep(2.52, 4.04, trayDistance);
    float ambient = 0.175 + 0.53 * smoothstep(7.0, 2.8, trayDistance);
    color *= ambient * contact;
    color += float3(0.09, 0.056, 0.036) * SpecularBRDF(normal, viewDir, keyLight, 0.50, 0.09) * contact;
    return SurfaceColor(color, EyeDepth(input.worldPos));
}

float4 LinenPS(Pixel input, bool front : SV_IsFrontFace) : SV_Target {
    float3 worldPos = input.worldPos;
    // Linen vertices store the coordinates before each folded layer is transformed.
    float3 fabricPos = input.color;
    float3 normal = normalize(front ? input.worldNormal : -input.worldNormal);
    float3 viewDir = normalize(cameraPosition - worldPos);
    float band = abs(fabricPos.x);
    float weave = Noise(fabricPos * 143.0);
    float fine = 0.5 + 0.5 * sin(fabricPos.x * 610.0) * sin(fabricPos.z * 620.0);
    normal = DetailNormal(normal, fabricPos, 125.0, 0.13);
    float metallic = smoothstep(0.009, 0.006, abs(band - 1.225)) + smoothstep(0.019, 0.015, abs(band - 1.28));
    float shade = 0.25 + 0.84 * Clamp01(dot(normal, keyLight)) + 0.23 * normal.y;
    float3 color = lerp(float3(0.36, 0.0095, 0.02), float3(0.91, 0.49, 0.144), Clamp01(metallic));
    color *= 1.0 + 0.24 * (Noise(fabricPos * 41.0) - 0.5) + 0.25 * (fine - 0.5) + 0.22 * (weave - 0.5);
    color += float3(0.095, 0.048, 0.043) * pow(1.0 - Clamp01(dot(normal, viewDir)), 2.1);
    color *= shade * (0.17 + 0.83 * smoothstep(2.4, 3.83, length(worldPos.xz - trayPosition.xz)));
    return SurfaceColor(color, EyeDepth(input.worldPos));
}

float4 SkyPS(Pixel input, bool front : SV_IsFrontFace) : SV_Target {
    float3 worldPos = input.worldPos;
    float3 direction = normalize(worldPos - cameraPosition);
    float3 color = Studio(direction);
    if (environmentPass == 0) {
        float cloud = FractalNoise(direction * 4.0);
        color = float3(0.028, 0.009, 0.003) * (0.15 + cloud) * (0.6 + 0.7 * direction.y)
                + float3(0.011, 0.014, 0.004) * cloud;
    }
    return SurfaceColor(color, EyeDepth(input.worldPos));
}

float4 NeedlesPS(Pixel input, bool front : SV_IsFrontFace) : SV_Target {
    float3 worldPos = input.worldPos;
    float3 needleColor = input.color;
    if (length(cameraPosition) > 8.0 && EyeDepth(input.worldPos) < 7.96) {
        discard;
    }
    float3 normal = normalize(input.worldNormal);
    float3 viewDir = normalize(cameraPosition - worldPos);
    float3 needleLight = float3(-0.75, 0.56, -0.34);
    float lighting = 0.15 + 0.67 * abs(dot(normal, needleLight)) + 0.10 * normal.y;
    float glint = pow(max(0.0, abs(dot(normal, normalize(needleLight + viewDir)))), 32.0);
    float3 color = needleColor * lighting + float3(0.156, 0.19, 0.179) * glint * 0.42;
    color *= 0.43 + 0.37 * smoothstep(-0.25, 0.3, worldPos.y);
    return SurfaceColor(color, EyeDepth(input.worldPos));
}

float4 HollyPS(Pixel input, bool front : SV_IsFrontFace) : SV_Target {
    float3 worldPos = input.worldPos;
    if (length(cameraPosition) > 8.0 && EyeDepth(input.worldPos) < 8.04) {
        discard;
    }
    float3 normal = normalize(front ? input.worldNormal : -input.worldNormal);
    float3 viewDir = normalize(cameraPosition - worldPos);
    float nDotKey = Clamp01(dot(normal, keyLight));
    float3 color =
        float3(0.44, 0.003, 0.008) * (0.21 + 0.98 * nDotKey + 0.32 * normal.y + 0.09 * Noise(worldPos * 74.0));
    color += float3(0.09, 0.015, 0.005) * pow(1.0 - Clamp01(dot(viewDir, normal)), 2.0);
    color += 0.61 * SpecularBRDF(normal, viewDir, keyLight, 0.245, 0.053) * float3(1.0, 0.88, 0.8);
    color += 0.46 * SpecularBRDF(normal, viewDir, rimLight, 0.216, 0.049) * float3(1.0, 0.66, 0.33);
    return SurfaceColor(color, EyeDepth(input.worldPos));
}

float4 BranchPS(Pixel input) : SV_Target {
    if (length(cameraPosition) > 8.0 && EyeDepth(input.worldPos) < 8.04) {
        discard;
    }
    return SurfaceColor(input.color, EyeDepth(input.worldPos));
}

float4 BulbPS(Pixel input) : SV_Target {
    if (length(cameraPosition) > 8.0 && EyeDepth(input.worldPos) < 10.27) {
        discard;
    }
    return SurfaceColor(input.color, EyeDepth(input.worldPos));
}

float4 GlowPS(Pixel input) : SV_Target {
    float radius = length(input.uv);
    float core = 1.0 - smoothstep(0.42, 0.457, radius);
    float light = (core * (0.84 + 0.45 * smoothstep(0.361, 0.415, radius)) + 0.56 * exp(-radius * 4.65)
                   + 0.057 * exp(-radius * 1.92))
                  * (1.0 - smoothstep(0.71, 1.0, radius));
    return float4(float3(1.67, 0.681, 0.133) * input.color * light, 0);
}
