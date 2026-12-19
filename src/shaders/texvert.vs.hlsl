cbuffer View : register(b0) {
    float2 uCxy;
    float2 _pad;
}

Texture2D tex0 : register(t0);
Texture2D<float4> vertexData : register(t1);

struct I {
    float4 posScale : POS;
    int frameIndex : FRAME;
};

struct O {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
};

O main(I i, uint vertexId : SV_VertexID) {
    O o;
    int offset = int(vertexId) * 2;
    float4 xyuv = vertexData.Load(int3(offset, i.frameIndex, 0));
    o.color = vertexData.Load(int3(offset + 1, i.frameIndex, 0));
    uint w, h;
    tex0.GetDimensions(w, h);
    o.uv = xyuv.zw / float2(w, h);
    o.position = float4((i.posScale.xy + xyuv.xy * i.posScale.zw) * uCxy + float2(-1, 1), 0, 1);
    return o;
}
