struct I {
    float4 position : SV_POSITION;
    float4 color : COLOR0;
};

float4 main(I i) : SV_TARGET {
    return i.color;
}
