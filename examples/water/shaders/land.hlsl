#include "lighting.hlsli"

// Individual mineral chips gather in short strips along the last high tide.
float chips(float2 q,float density){
    float2 id=floor(q);
    float seed=hash(id);
    float2 center=.22+.56*float2(hash(id+7.),hash(id-9.));
    float2 dv=(frac(q)-center)*float2(1.,1.37);
    float r=.065+.20*seed*seed;
    return step(1.-density,hash(id+14.))*(1.-smoothstep(r*.45,r+.073,length(dv)));
}
float4 SandPS(LandPixel i) : SV_Target {
    float3 p=i.local, NORMAL=normalize(i.normal);
    float3 ALBEDO;
    float ROUGHNESS,SPECULAR;
    float2 q=p.xz;
    float f=noise2d(q*107.);
    float detail=1.-smoothstep(.003,.014,length(fwidth(q)));
    float grain=lerp(.5,noise2d(q*214.)*.35+noise2d(q*63.)*.3+f*.35,.31+.69*detail);
    float2 wind=float2(sin(TIME*.73),cos(TIME*.51))*.027;
    float fringe=max(smoothstep(2.37,3.78,abs(q.x)),smoothstep(2.12,3.52,abs(q.y)));
    float patches=noise2d(q*3.35+noise2d(q*7.+wind)*.46+wind);
    float coast=beach_distance(q);
    float4 field=flow_map.SampleLevel(linearClamp,flow_uv(q),0);
    float lip=p.y-(field.r*.64-.48);
    float depth=-lip;
    float film=smoothstep(.04,.94,field.g);
    float wet=max(film,1.-smoothstep(-.014,.025,lip));

    // Low contrast, pale dune sand. Small wind ripples are interrupted
    // by smooth high spots instead of crossing the entire beach.
    float dune=noise2d(q*1.48);
    float ridge=sin(q.y*38.+6.*sin(2.*q.x+.7*q.y)+5.*dune);
    float grooves=smoothstep(.56,.85,dune)*ridge;
    float3 base=lerp(float3(.779,.662,.487),float3(.913,.827,.663),.16+.43*grain+.41*patches);
    base*=1.+.056*grooves-.07*fringe*(.28+.72*dune);
    base*=1.+clamp(bed_change(field.a)*3.,-.085,.065);
    float strand=1.-smoothstep(.027,.135,abs(coast+.023+.15*(patches-.5)));
    float cluster=smoothstep(.51,.81,patches);
    float fleck=chips(q*8.,.013+.24*strand+.15*cluster);
    fleck+=chips(q*22.,.019+.42*strand+.28*cluster)*.68;
    base*=1.-(tableau ? .43 : .68)*min(1.,fleck);
    // Narrow sky reflection on the film that remains behind the wave.
    float sheen=film*smoothstep(-.034,.01,lip);
    base+=float3(.067,.106,.145)*sheen*(.55+.45*patches);
    base*=1.-.092*film*smoothstep(.002,.06,lip);
    base*=lerp((1.).xxx,float3(.815,.749,.686),wet);
    float t=TIME*.39;
    // Sunlight focuses on the seabed, not on the dry lip of a sandbar.
    if(depth>0.){
        float2 w=q*13.+1.27*sin(q.yx*6.+float2(t,-t));
        float fold=sin(w.x+t)+sin(w.y*1.23-1.6*t)+sin(w.x*.86+w.y+t*.75);
        float caustic=1.-smoothstep(.02,.39,abs(fold));
        base+=float3(.34,.39,.25)*caustic*smoothstep(.0,.095,depth)*(storm ? .045 : .23);
    }
    ALBEDO=base;
    NORMAL=normalize(lerp(NORMAL,float3(0,1,0),.48)+mul(float3(ddx(grain),-ddy(grain),0.),transpose((float3x3)view))*.077);
    // Water owns the specular reflection once sand is submerged.
    SPECULAR=(.22+.09*wet)*(1.-smoothstep(-.015,.014,depth));
    ROUGHNESS=.91-.54*wet;
    return shade(i, NORMAL, ALBEDO, ROUGHNESS, SPECULAR, 0.);
}

float4 RockPS(LandPixel i) : SV_Target {
    float3 p=i.world, VERTEX=p, NORMAL=normalize(i.normal);
    float3 ALBEDO, pigment=float3(102,90,74)/255.;
    float ROUGHNESS,SPECULAR,METALLIC;
    float3 col=pigment;
    float2 uv=p.xz+p.y*.51;
    float f=noise2d(uv*12.)*.5+noise2d(uv*39.)*.22+noise2d(uv*3.)*.28;
    col=lerp(col*float3(.61,.77,.97),float3(.62,.58,.49),smoothstep(.29,.88,f));
    col=lerp(col,float3(.32,.44,.22),smoothstep(.61,.77,f+noise2d(uv*14.)*.16));
    float bump=f*.012+noise2d(uv*98.)*.001;
    if(dot(NORMAL,camera-p)<0.) NORMAL=-NORMAL;
    float3 dx=ddx(VERTEX),dy=ddy(VERTEX);
    float3 a=cross(dy,NORMAL),b=cross(NORMAL,dx);
    float det=dot(dx,a);
    float3 grad=sign(det)*(ddx(bump)*a+ddy(bump)*b);
    NORMAL=normalize(NORMAL-grad/max(.00000001,abs(det)));
    ALBEDO=col;
    ROUGHNESS=0.61;
    METALLIC=0.1;
    SPECULAR=.64;
    return shade(i, NORMAL, ALBEDO, ROUGHNESS, SPECULAR, METALLIC);
}
