#include "scene.hlsli"
struct Drop {
    float4 clip : SV_Position;
    float2 uv : TEXCOORD;
    float3 params : TEXCOORD1;
};
Drop SprayVS(uint id : SV_VertexID, uint INSTANCE_ID : SV_InstanceID) {
    Drop o;
    static const float2 corners[6]={float2(0,0),float2(1,0),float2(1,1),float2(0,0),float2(1,1),float2(0,1)};
    o.uv=corners[id%6];
    float3 VERTEX=float3(o.uv-.5,id/6);
    float4 POSITION;
    float opacity,glint,ring;
    int2 dims=int2(56,448);
    int2 slot=int2(INSTANCE_ID%dims.x,INSTANCE_ID/dims.x);
    float4 record=flow_map.Load(int3(slot+int2(3*dims.y,0),0));
    POSITION=float4(2.,2.,2.,1.);
    opacity=0.;
    glint=0.;
    ring=0.;
    float bead=VERTEX.z;
    if(record.a>.99 && bead==0.){
        float4 site=sites.Load(int3(slot,0));
        float age=frac(spray_clock(wave_time,site.a))*(.38+.12*site.a)-record.b*.5;
        float k=clamp(age/.122,0.,1.);
        float2 at=site.xy+(record.rg-.5)/.77;
        float2 flow=flow_velocity(flow_map.SampleLevel(linearClamp,flow_uv(at)+MOTION_OFFSET,0.));
        at+=flow*age*.63+VERTEX.xy*(.021+.103*k);
        float surface=flow_map.SampleLevel(linearClamp,flow_uv(at),0.).r*.64-.48;
        POSITION=mul(float4(at.x,surface+.002,at.y,1.),viewProjection);
        ring=1.;
        opacity=.46*(1.-k)*(1.-k);
    }else if(record.a<.99 && record.a>bead*.23){
        float4 site=sites.Load(int3(slot,0));
        float cycle=spray_clock(wave_time,site.a);
        float t=frac(cycle)*(.38+.12*site.a);
        float mass=hash(site.yx*127.+floor(cycle)*.71+bead*3.);
        float3 velocity=launch_velocity(site,record,cycle,bead,mass);
        float3 centre=spray_position(site,record,velocity,t);
        float water=flow_map.SampleLevel(linearClamp,flow_uv(centre.xz),0.).r*.64-.48;
        float above=smoothstep(-.012,.019,centre.y-water);
        float fade=1.-smoothstep(.27,.377,t);
        opacity=above*fade*smoothstep(0.,.024,t)*(.42+.55*record.a)*lerp(1.,.79,min(bead,1.));
        glint=mass;
        // Short exposure streaks tilt with each bead's projected velocity.
        velocity.y-=9.81*t;
        float2 projected=(mul(mul(float4(velocity,0.),model),view)).xy;
        float2 axis=normalize(projected+(.0001).xx);
        float size=(.004+.010*mass*mass+.001*site.b)/(1.+.36*bead);
        // At a distance, a bead can be smaller than a pixel. Give
        // it a softer footprint to avoid isolated single-frame glints.
        float4 view_centre=mul(mul(float4(centre,1.),model),view);
        float pixel=-2.*view_centre.z/(projection[1][1]*viewport.y);
        float width=max(size,1.33*pixel);
        opacity*=sqrt(size/width);
        size=width;
        float2 quad=float2(axis.y,-axis.x)*VERTEX.x*size;
        quad+=axis*VERTEX.y*(size+.006*length(projected));
        POSITION=mul(view_centre+float4(quad,0.,0.),projection);
    }
    o.clip=POSITION;
    o.params=float3(opacity,glint,ring);
    return o;
}

float4 SprayPS(Drop i) : SV_Target {
    float glint=i.params.y, opacity=i.params.x, ring=i.params.z;
    float3 ALBEDO;
    float ALPHA;
    ALBEDO=lerp(lerp(float3(.76,.94,1.),(1.).xxx,glint),float3(.37,.55,.74),night);
    float r=length(i.uv-.5);
    ALPHA=opacity*(1.-lerp(smoothstep(.19,.5,r),smoothstep(.025,.094,abs(r-.37)),ring));
    return float4(ALBEDO,ALPHA);
}
