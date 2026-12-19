struct Output { float4 position : SV_POSITION; float2 uv : TEXCOORD; };
Output main(uint id : SV_VertexID) {
    float2 positions[3] = { float2(-1, -1), float2(-1, 3), float2(3, -1) };
    Output o;
    o.position = float4(positions[id], 0, 1);
    o.uv = positions[id] * float2(0.5, -0.5) + 0.5;
    return o;
}
