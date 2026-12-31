struct Screen {
    float4 clip : SV_Position;
    float2 uv : TEXCOORD;
};

Screen ScreenVS(uint id : SV_VertexID) {
    Screen o;
    o.uv=float2((id<<1)&2,id&2);
    o.clip=float4(o.uv*float2(2,-2)+float2(-1,1),0,1);
    return o;
}

Texture2D scene : register(t0);
Texture2D hud : register(t1);
SamplerState linearClamp : register(s0);
cbuffer Focus : register(b0) { bool board_view; float center_y; };

float4 FocusPS(Screen i) : SV_Target {
    float2 uv=i.uv;
    float2 d=uv-float2(.5,center_y);
    float falloff=length(d*float2(.74,1.1));
    float blur=smoothstep(.307,.69,falloff)*2.36;
    if(board_view){
        falloff=length(d*float2(.99,1.));
        blur=smoothstep(.473,.69,falloff)*1.65;
    }
    float3 c=scene.SampleLevel(linearClamp,uv,blur).rgb;
    float vig=1.-(board_view ? .12 : .29)*smoothstep(.25,.74,falloff);
    c=lerp(c,c*c*(3.-2.*c),board_view ? .12 : .19);
    c+=float3(.014,.028,.054)*(1.-c)*(1.-c);
    float4 overlay=hud.SampleLevel(linearClamp,uv,0);
    return float4(c*vig*(1.-overlay.a)+overlay.rgb,1.);
}
