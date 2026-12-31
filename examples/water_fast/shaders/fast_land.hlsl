#include "lighting.hlsli"

// Tile and shadow map use independent samplers. Four offset samples are
// enough for this small scene at the reduced shadow map resolution.
SamplerState shadowSampler : register(s4);
float visibility(float3 p,float3 normal) {
    float3 q=mul(float4(p+.007*normal,1.),lightProjection).xyz;
    float2 uv=q.xy*float2(.5,-.5)+.5;
    float4 z=shadows.GatherRed(shadowSampler,uv);
    float4 vis=1.-smoothstep(.00058,.00215,q.z-z);
    float2 t=frac(uv*1024.-.5);
    return lerp(lerp(vis.w,vis.z,t.x),lerp(vis.x,vis.y,t.x),t.y);
}
float3 illuminate(LandPixel i,float3 albedo,float3 normal,float spec) {
    float3 L=sunDirection;
    float sun=visibility(i.world,normal)*saturate(dot(normal,L));
    float3 ambient=ambientColor*(tableau ? .48 : .57)
                 +rimColor*rimEnergy*.44*saturate(dot(normal,float3(-.123,.469,.874)))
                 +float3(.16,.18,.20)*saturate(dot(normal,float3(.55,.407,.73)));
    float3 light=ambient+sqrt(sunEnergy*sun)*lerp(sunColor,(1.).xxx,.21)*.78;
    float3 lit=albedo*light+float3(.027,.036,.058);
    float3 h=normalize(L+normalize(camera-i.world));
    float nh=saturate(dot(normal,h));
    float s=nh*nh;
    s*=s;s*=s;s*=s;
    return lit+spec*s*sun*sunColor*sunEnergy;
}
float4 material(float2 uv) { return sites.SampleLevel(nearestClamp,uv,0); }

float4 FastSandPS(LandPixel i):SV_Target {
    float2 q=i.local.xz;
    float4 field=flow_map.SampleLevel(linearClamp,flow_uv(q),0);
    float depth=field.r*.64-.48-i.local.y;
    float film=smoothstep(.04,.94,field.g);
    float wet=max(film,smoothstep(-.025,.014,depth));
    float4 sand=material(q*.32);
    float4 grit=material(q*1.05);
    float grain=dot(grit.gba,float3(.23,.44,.09))+.24*sand.b;
    float ridge=sin(q.y*38.+6.*sin(2.*q.x+.7*q.y)+5.*sand.r);
    float3 base=lerp(float3(.779,.662,.487),float3(.913,.827,.663),.16+.43*grain+.41*sand.r);
    base*=1.+.056*smoothstep(.56,.85,sand.r)*ridge-.04*smoothstep(2.2,3.85,max(abs(q.x),abs(q.y)));
    base*=1.+clamp(bed_change(field.a)*3.,-.085,.065);
    float fleck=smoothstep(.88,.99,grit.r)*smoothstep(.25,.79,sand.g);
    base*=1.-.67*fleck;
    float sheen=film*smoothstep(-.01,.034,-depth);
    base+=float3(.067,.106,.145)*sheen*(.55+.45*sand.r);
    base*=1.-.092*film*smoothstep(.002,.06,-depth);
    base*=lerp((1.).xxx,float3(.815,.749,.686),wet);
    float t=TIME*.39;
    if(depth>0.){
        float2 w=q*13.+1.27*sin(q.yx*6.+float2(t,-t));
        float fold=sin(w.x+t)+sin(w.y*1.23-1.6*t)+sin(w.x*.86+w.y+t*.75);
        float caustic=1.-smoothstep(.02,.39,abs(fold));
        base+=float3(.34,.39,.25)*caustic*smoothstep(.0,.095,depth)*(storm ? .045 : .23);
    }
    float3 normal=normalize(lerp(i.normal,float3(0,1,0),.48));
    float3 sandLit=illuminate(i,base,normal,.17*sheen);
    sandLit*=tableau ? float3(1.09,1.11,1.08) : float3(1.,1.039,1.01);
    return float4(sandLit,1.);
}
float4 FastRockPS(LandPixel i):SV_Target {
    float2 uv=i.world.xz+i.world.y*.51;
    float4 m=material(uv*.76);
    float f=m.r*.5+m.g*.22+material(uv*.176).r*.28;
    float3 c=lerp(float3(.21,.205,.265),float3(.356,.342,.327),f);
    c=lerp(c,float3(.41,.53,.25),smoothstep(.53,.76,f+.14*(m.b-.5)));
    float3 n=normalize(i.normal+.24*(m.rgb-.5));
    if(dot(n,camera-i.world)<0.)n=-n;
    float rim=1.-saturate(dot(n,normalize(camera-i.world)));
    return float4(illuminate(i,c,n,.32)+float3(.065,.108,.133)+.064*rim,1.);
}
float4 FastSolidPS(LandPixel i):SV_Target {
    return float4(illuminate(i,i.tint,normalize(i.normal),.19),1.);
}
