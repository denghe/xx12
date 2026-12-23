cbuffer CompositeParams : register(b0) {
    uint left;
    uint right;
    uint pad0;
    uint pad1;
};

struct CompositeInput {
    float2 corner : POSITION;
};

struct CompositeOutput {
    float4 pos : SV_POSITION;
};

CompositeOutput CompositeVS(CompositeInput i) {
    CompositeOutput o;
    o.pos = float4(i.corner.x * 2.0 - 1.0, 1.0 - i.corner.y * 2.0, 0.0, 1.0);
    return o;
}

Texture2D source : register(t0);

float4 CompositePS(CompositeOutput i) : SV_TARGET {
    int x = clamp((int)i.pos.x, (int)left, (int)right - 1);
    return source.Load(int3(x, (int)i.pos.y, 0));
}
