Texture2D<float4> source : register(t0);

// Exact box coverage for odd dimensions. For 2n+1 -> n the first texel
// contributes (n-i), the middle n and the last (i+1), out of 2n+1.
float3 weights(uint size, uint i) {
    if (size == 1) return float3(1, 0, 0);
    if ((size & 1) == 0) return float3(0.5, 0.5, 0);
    uint n = size / 2;
    return float3(n - i, n, i + 1) / float(size);
}

float4 main(float4 position : SV_POSITION) : SV_TARGET {
    uint w, h;
    source.GetDimensions(w, h);
    uint2 dst = uint2(position.xy);
    uint2 base = dst * 2;
    float3 wx = weights(w, dst.x);
    float3 wy = weights(h, dst.y);
    float4 result = 0;
    [unroll] for (uint y = 0; y < 3; ++y) {
        if (wy[y] == 0) continue;
        [unroll] for (uint x = 0; x < 3; ++x) {
            if (wx[x] != 0)
                result += source.Load(int3(base + uint2(x, y), 0)) * (wx[x] * wy[y]);
        }
    }
    return result;
}
