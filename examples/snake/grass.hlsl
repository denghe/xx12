struct Blade {
    float2 center, span;
    uint tile;
    float root, light, hue;
};
StructuredBuffer<Blade> blades : register(t0);
Texture2D atlas : register(t1);
SamplerState linearClamp : register(s1);

struct Vertex {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    nointerpolation float3 properties : TEXCOORD1;
};

Vertex vs(uint id : SV_VertexID, uint index : SV_InstanceID) {
    Blade b = blades[index];
    float2 corner = float2(id >> 1, id & 1);
    float2 p = b.center + (corner - .5) * b.span;
    Vertex v;
    v.position = float4(p * float2(2.0/1188, -2.0/612) + float2(-1,1), 0, 1);
    v.uv = float2(b.tile & 65535, b.tile >> 16) + 80 * corner;
    v.properties = float3(b.root, b.light, b.hue);
    return v;
}

float4 sampleBlade(Vertex v) {
    uint w,h;
    atlas.GetDimensions(w,h);
    return atlas.SampleLevel(linearClamp,v.uv / float2(w,h),0);
}

float depth(Vertex v) : SV_Target {
    return sampleBlade(v).a > .002 ? saturate(v.properties.x) : 0;
}

float4 ps(Vertex v) : SV_Target {
    float4 c = sampleBlade(v); // premultiplied by the Spine bake
    float high = max(c.r,max(c.g,c.b)), low = min(c.r,min(c.g,c.b));
    float chroma = high - low;
    if (chroma > 1e-5) {
        float hue = high == c.r ? (c.g - c.b)/chroma :
                    high == c.g ? (c.b - c.r)/chroma + 2 : (c.r - c.g)/chroma + 4;
        float3 h = frac(hue/6 + v.properties.z + float3(0,2.0/3,1.0/3));
        c.rgb = low + chroma * saturate(abs(h*6-3)-1);
    }
    return float4(c.rgb * v.properties.y, c.a);
}
