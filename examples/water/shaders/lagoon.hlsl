#include "scene.hlsli"

struct WaterPixel {
    float4 clip : SV_Position;
    float2 local : TEXCOORD;
    float eyeDepth : TEXCOORD1;
};

// Reserve the long run-up for the sloped perimeter. Inside the inlet the
// highest ripple is lower than the smallest clearance at a dry sandbar.
WaterPixel WaterVS(uint index : SV_VertexID) {
    WaterPixel o;
    float3 VERTEX=float3((int(index/322)-160.5)*42./321.,0.,(int(index%322)-160.5)*42./321.);
    // Spend most of the existing vertices in the breaker zone.
    float2 grid=VERTEX.xz;
    float2 far_grid=max(abs(grid)-(15.8).xx,(0.).xx);
    VERTEX.xz=grid*.327+sign(grid)*far_grid*far_grid*.151;
    // Stretch the outermost rings beyond the simulated area for oblique views.
    float2 skirt=max(abs(grid)-(18.).xx,(0.).xx);
    VERTEX.xz+=sign(grid)*skirt*skirt*1.75;
    float2 v=VERTEX.xz;
    o.local=VERTEX.xz;
    float h=flow_map.SampleLevel(linearClamp,flow_uv(v),0.).r*.64-.48;
    float4 state=flow_map.SampleLevel(linearClamp,flow_uv(v)+MOTION_OFFSET,0.);
    // The crest pitches shoreward. The foot stays put and the top
    // falls over it as the roller reaches shallower water.
    float2 dir=shore_direction(v,tableau);
    float roll=state.b;
    float2 along=dir*.036;
    float back=flow_map.SampleLevel(linearClamp,flow_uv(v-along)+MOTION_OFFSET,0.).b;
    float ahead=flow_map.SampleLevel(linearClamp,flow_uv(v+along)+MOTION_OFFSET,0.).b;
    roll=.54*roll+.23*(back+ahead);
    VERTEX.xz+=dir*roll*(.049+.105*roll);
    if(tableau){
        float near_float=1.-smoothstep(.095,.40,length(v-buoy));
        h=lerp(h,level+heave,near_float);
    }
    VERTEX.y=h;
    o.clip=mul(float4(VERTEX,1),viewProjection);
    o.eyeDepth=o.clip.w;
    return o;
}

// The opaque pass stores positive eye depth alongside refracted colour.
float behind(float2 uv) {
    return below.SampleLevel(nearestClamp,uv,0).a;
}

float rings(float2 v,float2 center,float t){
    float2 q=v-center;
    float r=length(q);
    return sin(r*70.-t*4.+.29*sin(q.x*23.+q.y*19.))*smoothstep(.07,.17,r)*(1.-smoothstep(.17,.51,r));
}

float rain_ring(float2 pnt,float t){
    float2 cell=floor(pnt);
    float seed=hash(cell);
    float age=frac(t+seed*13.);
    float2 center=.25+.5*float2(seed,hash(cell+21.));
    float r=length(frac(pnt)-center);
    return (1.-smoothstep(.004,.037,abs(r-.225*age)))*age*(1.-age)*step(.66,seed);
}

// Irregular holes in the aerated sheet. Use the two closest centres to
// form thin bubble walls. Fade before they shrink below a screen pixel.
float bubble_wall(float2 q){
    float2 cell=floor(q);
    float2 offset=frac(q);
    float nearest=4.,second=4.;
    for(int i=-1;i<=1;i++){
        for(int j=-1;j<=1;j++){
            float2 id=float2(float(i),float(j));
            float2 jitter=float2(hash(cell+id),hash(cell+id+17.));
            float2 delta=id+.11+.78*jitter-offset;
            float r=dot(delta,delta);
            second=min(second,max(nearest,r));
            nearest=min(nearest,r);
        }
    }
    return 1.-smoothstep(.041,.24,sqrt(second)-sqrt(nearest));
}

// The simulation transports foam. Split the sheet into individual threads
// at render resolution, leaving a clear waterline once it drains.
float foam_lace(float2 v,float2 slope,float depth,float trail,float t,float4 state,float2 dir,float4 impact){
    float2 drift=flow_velocity(state);
    float retreat=smoothstep(.12,.66,-dot(drift,dir))*state.a;
    // Stretch the sinking bubbles along the return current. Blend two
    // moving samples so the fine grain follows the travelling foam.
    float2 u=v+float2(.018*sin(5.*v.y+t),.016*cos(6.*v.x+t))+.028*slope;
    u+=float2(-slope.y,slope.x)*.08*impact.w;
    float age=frac(t*1.36);
    float other=frac(age+.5);
    float blend=abs(age*2.-1.);
    float2 transport=drift*.47;
    float a=noise2d((u-transport*(age-.5))*18.);
    float b=noise2d((u-transport*(other-.5))*18.);
    float clumps=lerp(a,b,blend);
    float salt=noise2d(u*64.+.2*t);
    float bubbles=noise2d(u*112.-.28*t);
    float fringe=clumps*.43+salt*.38+bubbles*.19;
    float film=trail+.34*(fringe-.5);
    float fine=1.-smoothstep(.009,.063,abs(film-.216));
    float strands=1.-smoothstep(.01,.069,abs(film-.49));
    float curl=smoothstep(.11,.26,trail)*(.42*fine+.34*strands);
    float cells=clumps*.39+salt*.26+bubbles*.35;
    float white=smoothstep(.19,.74,film)*(.14+.70*smoothstep(.27,.65,cells));
    float lip=(1.-smoothstep(.001,.027,depth))*smoothstep(.022,.28,trail);
    // Elongate the old foam along local paths, preserving bends in a
    // current as it splits around an obstacle and joins up downstream.
    float thread=(noise2d(u*23.+slope*.39)+noise2d((u+drift*.045)*23.)
        +noise2d((u-drift*.045)*23.))/3.;
    float streaks=retreat*smoothstep(.42,.76,thread)*smoothstep(.032,.29,trail);
    float froth=(curl+white)*(1.-.48*retreat)+(.32+.65*clumps)*lip+.39*streaks;
    float detail=1.-smoothstep(.007,.024,length(fwidth(v)));
    float aerated=smoothstep(.09,.49,trail+.24*impact.z)*detail;
    if(aerated>.01){
        float2 q=(u+.026*slope)*43.+.51*float2(clumps,salt);
        // Blend across the reset of the advected texture. Short backtraces
        // keep the cells coherent along the steep face of a breaking wave.
        float bubbles_a=bubble_wall(q-11.*transport*(age-.5));
        float bubbles_b=bubble_wall(q-11.*transport*(other-.5));
        float wall=lerp(bubbles_a,bubbles_b,blend);
        float patches=smoothstep(.23,.68,.56*clumps+.44*salt);
        froth+=aerated*((wall-.44)*(.12+.24*patches)+.21*(clumps-.5));
    }
    return clamp(froth,0.,1.);
}

float3 lagoon(float2 v,float depth,float3 bed,float2 slope,float ripple){
    float t=wave_time;
    float d=beach_distance(v);
    float2 uv=flow_uv(v+.025*slope);
    float2 offset=float2(.052/FLOW_SPAN,0.);
    float4 field=flow_map.SampleLevel(linearClamp,uv,0);
    float4 state=flow_map.SampleLevel(linearClamp,uv+MOTION_OFFSET,0);
    float4 impact=surge_state(flow_map.SampleLevel(linearClamp,uv+SURGE_OFFSET,0));
    float2 dir=shore_direction(v,tableau);
    float bend=flow_map.SampleLevel(linearClamp,uv+offset.yx,0).r-flow_map.SampleLevel(linearClamp,uv-offset.yx,0).r;
    float shelf=smoothstep(.66,2.81,d+.14*sin(v.x*2.4-v.y));
    float wet=smoothstep(.0,.093,depth);
    float current=noise2d(v*2.67+.27*slope-float2(.22,.31)*t);
    // Shallow water transmits ochre from the sand. Red attenuates first.
    // Looking out to sea, the view ray can skip the shelf and hit the deep
    // seabed. Use the vertical water column to soften that discontinuity.
    float floor_y=shore_bed.SampleLevel(linearClamp,v/bed_extent+.5,0).r+bed_change(field.a);
    float column=max(0.,field.r*.64-.48-floor_y);
    float shelf_edge=tableau ? 0. : smoothstep(.28,.84,d)*(1.-smoothstep(1.43,1.91,d));
    float path=lerp(depth,min(depth,column*1.17+.019),shelf_edge)*(.88+.22*current);
    // Fade the refracted colour towards submerged sand at the drop-off.
    // This hides the junction between the terrain mesh and the abyss.
    float3 sand=lerp(float3(.51,.53,.42),float3(.73,.69,.53),current);
    bed=lerp(bed,sand,shelf_edge*smoothstep(.13,.40,depth)*.86);
    float3 trans=exp(-path*float3(3.03,2.02,1.73));
    float pool=smoothstep(.045,.75,path);
    float3 shallows=storm ? float3(.31,.62,.69) : float3(.39,.802,.84);
    float3 channel=storm ? float3(.153,.417,.494) : float3(.166,.581,.691);
    float3 ocean=storm ? float3(.104,.263,.366) : float3(.094,.321,.49);
    float3 sea=lerp(lerp(shallows,channel,pool),bed,trans);
    float offshore=smoothstep(.66,1.64,d)*smoothstep(.125,.44,path);
    sea=lerp(sea,lerp(channel,ocean,shelf),offshore);
    // A broad sky reflection on the faces of the swell, fine sun facets
    // across the back of it. Keep the shallows clear enough to see the bed.
    float broad=noise2d(v*float2(1.91,4.7)+slope*.27-t*float2(.08,.49));
    float chop=noise2d(v*float2(6.4,19.)+slope*.43-float2(.49,1.45)*t)-.5;
    float capillary=noise2d(v*float2(14.,39.)+slope*.68+float2(.74,-1.86)*t)-.5;
    float facet=.59*slope.y+.53*chop+.29*slope.x+bend*1.8+.39*capillary;
    float sun=1.-smoothstep(.12,1.67,length((v-float2(-.96,-4.5))*float2(.93,.68)));
    float glitter=smoothstep(.38,.63,facet+.13*broad);
    float shine=glitter*(.15+.89*sun)+.104*sun*sun;
    float sky=.107+.13*broad+.055*slope.y;
    float skim=smoothstep(.002,.018,path)*(1.-smoothstep(.036,.09,path));
    sea=lerp(sea,float3(.72,.88,.94),skim*(.17+.32*smoothstep(.14,.43,chop+.12*broad)));
    sea=lerp(sea,float3(.59,.84,.88),.22*smoothstep(.002,.052,path)*(1.-smoothstep(.09,.34,path)));
    sea=lerp(sea,float3(.67,.824,.884),sky*wet*(1.-.54*shelf));
    sea+=float3(.105,.141,.146)*(.59*facet+.41*(current-.5)+.36*(broad-.5))*wet;
    sea+=float3(.98,.973,.915)*shine*wet*(storm ? .16 : 1.);
    sea+=float3(.091,.124,.105)*smoothstep(.39,.98,ripple);
    if(diving) sea=lerp(sea,channel,.21*(1.-smoothstep(.3,.59,length(v-wake))));
    float foam=foam_lace(v,slope,depth,field.b,t,state,dir,impact);
    float roll=state.b;
    float toe=flow_map.SampleLevel(linearClamp,flow_uv(v-dir*.094)+MOTION_OFFSET,0).b;
    float face=max(0.,toe-roll)*wet;
    sea*=1.-float3(.43,.26,.18)*face;
    sea=lerp(sea,float3(.46,.88,.89),roll*.47);
    foam*=1.-.63*face;
    foam+=smoothstep(.24,.82,roll)*(.26+.42*capillary);
    float pulse=impact.z*smoothstep(.008,.074,column);
    sea=lerp(sea,float3(.64,.91,.94),.36*pulse);
    foam+=pulse*(.12+.26*capillary);
    sea*=1.-.104*smoothstep(.025,.22,field.b);
    if(storm) foam+=rain_ring(v*2.45+slope*.055,t*1.34)*wet;
    float3 ambient=lerp((1.).xxx,float3(.37,.55,.74),night);
    sea=lerp(sea,float3(.966,.986,1.),min(.93,foam));
    return sea*lerp((1.).xxx,ambient,smoothstep(.0,.21,path));
}

float4 WaterPS(WaterPixel i) : SV_Target {
    float2 SCREEN_UV=i.clip.xy/viewport;
    float eyeDepth=i.eyeDepth;
    float2 v=i.local;
    float t=TIME*.72;
    float thickness=max(behind(SCREEN_UV)-eyeDepth,0.);
    float ripple=rings(v,buoy,t)+rings(v,wake,t);
    float2 impulse=(0.).xx;
    ripple*=.39;
    if(splash_age>0. && splash_age<1.4){
        float2 delta=v-splash_origin;
        float r=length(delta)-.12-.73*splash_age;
        float band=exp(-r*r*64.)*(1.-smoothstep(.13,1.4,splash_age));
        impulse=normalize(delta+.00001)*cos(38.*r)*band*.58;
        ripple+=sin(38.*r)*band;
    }
    float2 u=v*5.2;
    float2 slope=float2(noise2d(u+float2(.18*t,-.35*t)),noise2d(u.yx*.91+float2(0.,.4*t)))-.5;
    slope+=.31*(float2(noise2d(u*2.5+t*.29),noise2d(u*3.1-t*.38))-.5);
    float2 sweep=v*float2(3.7,9.4)-float2(.14,.73)*wave_time;
    slope*=float2(.44,.51);
    slope+=.40*(float2(noise2d(sweep),noise2d(sweep.yx+.43*wave_time))-.5);
    float2 e=float2(.055/FLOW_SPAN,0.);
    float2 map=flow_uv(v);
    slope+=2.45*float2(flow_map.SampleLevel(linearClamp,map+e*PANEL,0).r-flow_map.SampleLevel(linearClamp,map-e*PANEL,0).r,
        flow_map.SampleLevel(linearClamp,map+e.yx,0).r-flow_map.SampleLevel(linearClamp,map-e.yx,0).r);

    slope+=impulse+.19*ripple*normalize(v-(distance(v,wake)<distance(v,buoy) ? wake : buoy)+(.0001).xx);
    float2 shift=slope*float2(.017,.012)*smoothstep(.002,.29,thickness);
    float2 coord=SCREEN_UV+shift;
    if(behind(coord)-eyeDepth<.0) coord=SCREEN_UV;
    float3 bottom=below.SampleLevel(linearClamp,coord,0.).rgb;
    return float4(lagoon(v,thickness,bottom,slope,ripple),1.);
}
