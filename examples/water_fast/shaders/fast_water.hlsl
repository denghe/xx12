// Fast path. Preserve the displaced mesh, swash solver and spray of the reference.
// The material tile is generated once. The surface then needs only the live
// fields, tile, bed height and an existing depth attachment.
#include "lagoon.hlsl"

// A periodic lattice keeps all four channels seamless under linear filtering.
float tile_noise(float2 uv, float period) {
    float2 p=uv*period, i=floor(p), f=frac(p);
    f=f*f*(3.-2.*f);
    float2 j=i+1.;
    j-=step(period.xx,j)*period;
    return lerp(lerp(hash(i),hash(float2(j.x,i.y)),f.x),
                lerp(hash(float2(i.x,j.y)),hash(j),f.x),f.y);
}

float4 MaterialPS(float4 pos:SV_Position) : SV_Target {
    float2 uv=pos.xy/512.;
    float2 q=uv*28., cell=floor(q), f=frac(q);
    float d0=4., d1=4.;
    [unroll] for(int i=-1;i<=1;i++){
        [unroll] for(int j=-1;j<=1;j++){
            float2 off=float2(i,j);
            float2 key=floor(frac((cell+off+.5)/28.)*28.);
            float2 delta=off+.11+.78*float2(hash(key),hash(key+17.))-f;
            float d=dot(delta,delta);
            d1=min(d1,max(d0,d));
            d0=min(d,d0);
        }
    }
    float wall=1.-smoothstep(.04,.24,sqrt(d1)-sqrt(d0));
    float a=tile_noise(uv,16.), b=tile_noise(uv.yx,37.);
    float c=tile_noise(uv,71.), d=tile_noise(uv.yx,123.);
    float fine=tile_noise(uv,175.);
    return saturate(float4(.5+(a-.5)*.91+(c-.5)*.35,
                           .5+(b-.5)*.93+(d-.5)*.32,
                           .5+(fine-.5)*.8+(c-.5)*.5,wall));
}

struct FastPixel {
    float4 clip : SV_Position;
    float2 local : TEXCOORD;
    float4 surface : TEXCOORD1; // slope, offshore distance, sun glitter
    float4 wave : TEXCOORD2;    // roller, impact, wet face, projected thickness scale
};

FastPixel FastWaterVS(uint id:SV_VertexID) {
    WaterPixel w=WaterVS(id);
    FastPixel o;
    o.clip=w.clip;
    o.local=w.local;
    float2 v=w.local, uv=flow_uv(v);
    float2 du=float2(.055/FLOW_SPAN*PANEL,0.),dv=float2(0.,.055/FLOW_SPAN);
    float2 slope=float2(flow_map.SampleLevel(linearClamp,uv+du,0).x-flow_map.SampleLevel(linearClamp,uv-du,0).x,
                       flow_map.SampleLevel(linearClamp,uv+dv,0).x-flow_map.SampleLevel(linearClamp,uv-dv,0).x);
    float sun=1.-smoothstep(.12,1.67,length((v-float2(-.96,-4.5))*float2(.93,.68)));
    o.surface=float4(2.45*slope,beach_distance(v),sun);
    float roll=flow_map.SampleLevel(linearClamp,uv+MOTION_OFFSET,0).b;
    float toe=flow_map.SampleLevel(linearClamp,flow_uv(v-shore_direction(v,tableau)*.094)+MOTION_OFFSET,0).b;
    float impact=flow_map.SampleLevel(linearClamp,uv+SURGE_OFFSET,0).b;
    float3 world=mul(float4(v.x,level,v.y,1.),model).xyz;
    float3 up=normalize(model[1].xyz);
    float ray=max(.40,abs(dot(normalize(camera-world),up)));
    o.wave=float4(roll,impact,max(toe-roll,0.),1./ray);
    return o;
}

// t1 and s1 hold the repeating material tile here. Spray rebinds launch sites.
float4 tile(float2 uv) {
    return sites.SampleLevel(nearestClamp,uv,0);
}

float4 FastWaterPS(FastPixel i):SV_Target {
    float2 v=i.local;
    float t=wave_time, anim=TIME*.72;
    float4 n=tile((v*5.2+float2(.18,-.35)*anim)/16.);
    float4 waves=tile((v*float2(3.7,9.4)-float2(.14,.73)*t)/16.);
    float2 slope=i.surface.xy+(.46*(n.rg-.5)+.39*(waves.rg-.5));
    float ripple=0.;
    [branch] if(buoy.x>-90. || wake.x>-90. || splash_age<1.4){
        float2 p=distance(v,wake)<distance(v,buoy) ? wake : buoy;
        ripple=.39*(rings(v,buoy,anim)+rings(v,wake,anim));
        slope+=.19*ripple*normalize(v-p+.0001);
        if(splash_age>0. && splash_age<1.4){
            float2 delta=v-splash_origin;
            float r=length(delta)-.12-.73*splash_age;
            float band=exp(-r*r*64.)*(1.-smoothstep(.13,1.4,splash_age));
            slope+=normalize(delta+.00001)*cos(38.*r)*band*.58;
            ripple+=sin(38.*r)*band;
        }
    }
    float2 uv=flow_uv(v+.025*slope);
    float4 field=flow_map.SampleLevel(linearClamp,uv,0);
    float bed=shore_bed.SampleLevel(linearClamp,(v+.014*slope)/bed_extent+.5,0).r+bed_change(field.a);
    float depth=max(0.,field.r*.64-.48-bed);
    float path=depth*i.wave.w*(.86+.25*n.r);
    float d=i.surface.z;
    float shelf=smoothstep(.66,2.81,d+.13*(waves.r-.5));
    float open=smoothstep(.67,1.64,d)*smoothstep(.115,.44,path);
    float wet=smoothstep(0.,.093,path);
    float pool=smoothstep(.045,.75,path);
    float3 shallows=storm ? float3(.31,.62,.69) : float3(.39,.802,.84);
    float3 channel=storm ? float3(.153,.417,.494) : float3(.166,.581,.691);
    float3 ocean=storm ? float3(.104,.263,.366) : float3(.094,.321,.49);
    float alpha=lerp(1.-exp2(-3.3*path),1.,open);
    // Approximate wavelength-dependent transmission with a cyan bias.
    float3 sea=lerp(lerp(shallows,channel,pool),lerp(channel,ocean,shelf),open);
    sea+=float3(-.06,.035,.04)*(1.-alpha);
    float4 cap=tile((v*float2(6.4,19.)+slope*.43-float2(.49,1.45)*t)/16.);
    float facet=.59*slope.y+.53*(cap.r-.5)+.29*slope.x+.39*(cap.g-.5);
    float sun=i.surface.w;
    float shine=smoothstep(.38,.63,facet+.13*waves.r)*(.15+.89*sun)+.104*sun*sun;
    float sky=(.107+.13*waves.r+.055*slope.y)*wet*(1.-.54*shelf);
    sea=lerp(sea,float3(.67,.824,.884),sky);
    sea+=float3(.105,.141,.146)*(.59*facet+.41*(n.r-.5)+.36*(waves.r-.5))*wet;
    sea*=1.-float3(.43,.26,.18)*i.wave.z*wet;
    sea=lerp(sea,float3(.46,.88,.89),i.wave.x*.47);
    if(diving) sea=lerp(sea,channel,.21*(1.-smoothstep(.3,.59,length(v-wake))));
    float pulse=i.wave.y*smoothstep(.008,.074,depth);
    sea=lerp(sea,float3(.64,.91,.94),.36*pulse);
    sea*=1.-.104*smoothstep(.025,.22,field.b);
    // Shallow, un-refracted rocks need a little aerial perspective.
    float haze=smoothstep(.0,.106,depth)*(1.-smoothstep(.18,.57,depth));
    float dusk=night*smoothstep(.0,.21,path);
    sea=lerp(sea,float3(.64,.82,.72),.36*haze);
    sea*=lerp((1.).xxx,float3(.37,.55,.74),dusk);
    alpha=lerp(alpha,1.,.20*haze+.66*dusk);
    float foam=0.;
    float detail=1.-smoothstep(.007,.024,length(fwidth(v)));
    [branch] if(field.b>.018 || pulse>.06){
        float2 drift=flow_velocity(flow_map.SampleLevel(linearClamp,uv+MOTION_OFFSET,0));
        float2 q=(v+.035*slope+.016*(n.rg-.5))*1.45;
        float age=frac(t*1.36);
        float4 a=tile(q-drift*.61*(age-.5));
        float4 b=tile(q-drift*.61*(frac(age+.5)-.5));
        float4 cloud=lerp(a,b,abs(age*2.-1.));
        float fringe=dot(cloud.rgb,float3(.43,.38,.19));
        float film=field.b+.34*(fringe-.5);
        float fine=1.-smoothstep(.009,.063,abs(film-.216));
        float strands=1.-smoothstep(.01,.069,abs(film-.49));
        foam=smoothstep(.11,.26,field.b)*(.42*fine+.34*strands)
            +smoothstep(.19,.74,film)*(.14+.70*smoothstep(.27,.65,fringe))
            +(.32+.65*cloud.r)*(1.-smoothstep(.001,.027,path))*smoothstep(.022,.28,field.b);
        foam+=smoothstep(.09,.49,field.b+.24*pulse)*detail*((cloud.a-.44)*.31+.18*(cloud.r-.5));
        foam=saturate(foam)*(1.-.63*i.wave.z*wet);
    }
    foam+=smoothstep(.24,.82,i.wave.x)*(.26+.42*cap.g)+pulse*(.12+.26*cap.g);
    if(storm) foam+=rain_ring(v*2.45+slope*.055,t*1.34)*wet;
    foam=min(.93,foam);
    float3 glint=float3(.98,.973,.915)*shine*wet*(storm ? .16 : 1.)+.109*smoothstep(.39,.98,ripple);
    float3 white=float3(.966,.986,1.)*lerp((1.).xxx,float3(.37,.55,.74),night*smoothstep(0.,.21,path));
    return float4(lerp(sea*alpha+glint,white,foam),lerp(alpha,1.,foam));
}
