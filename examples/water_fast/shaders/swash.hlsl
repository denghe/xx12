#include "grit.hlsli"

Texture2D<float4> history : register(t0);
Texture2D<float4> sites : register(t1);
Texture2D<float2> bed : register(t2);
SamplerState linearClamp : register(s0);
SamplerState nearestClamp : register(s1);
cbuffer Flow : register(b0) {
    float extent, tide, seconds, dt;
    bool fresh, stage, storm;
    float unused;
    float4 track;
};

float bottom_at(float2 xz){
    float2 uv=xz/extent+.5;
    float margin=max(abs(uv.x-.5),abs(uv.y-.5));
    return lerp(bed.SampleLevel(linearClamp,uv,0).r,-.72,smoothstep(.46,.5,margin));
}
// A high transport rate on the incoming side and a lower one on the lee
// side moves sand towards the obstruction. Deep or dry cells carry little.
float mobility(float depth){
    return smoothstep(-.008,.049,depth)*(1.-smoothstep(.055,.226,depth));
}

// Spread sub-code changes over consecutive frames instead of rounding a
// small infiltration or erosion rate to zero on high refresh rate displays.
float tick_loss(float rate,float step_seconds,float phase){
    return floor(seconds*rate+phase)-floor((seconds-step_seconds)*rate+phase);
}
#include "shore_impact.hlsli"

float4 swash_step(float2 uv,float2 v,bool motion,float dt_wave){
    float t=seconds;
    float d=beach_distance(v);
    float mouth=1.-smoothstep(.35,1.32,abs(v.x));
    float2 dir=shore_direction(v,stage);
    float2 tangent=float2(-dir.y,dir.x);
    float4 old=history.SampleLevel(linearClamp,uv,0);
    float4 momentum=history.SampleLevel(linearClamp,uv+MOTION_OFFSET,0);
    float prior=fresh ? 0. : bed_change(old.a);
    float base=bottom_at(v);
    float h=base+prior;
    float2 px=float2(.053,0.);
    float4 beds=float4(bottom_at(v+px),bottom_at(v-px),bottom_at(v+px.yx),bottom_at(v-px.yx));
    float2 grad=(beds.xz-beds.yw)/.106;
    float2 normal=grad/max(.01,length(grad));
    float slope=smoothstep(.19,.97,length(grad));
    float rough=noise2d(v*1.46+float2(.08*t,.02*t))-.5;
    // Refraction over the sandbars and a small cross swell separate each
    // front into lobes. A wave group alternates long and short run-ups.
    float travel=stage ? -.246*v.y+.11*v.x : .306*d+.068*v.x-.048*v.y;
    float shift=.038*sin(dot(v,float2(1.77,.93))-.56*t)+.044*rough;
    // The crest lags on the upstream side of rocks and the shallower banks.
    float shoal=smoothstep(-.48,-.095,lerp(h,dot(beds,(.25).xxxx),.66));
    // Only the broad rock profile bends the wave. Use the sharper local
    // normals for foam transport, otherwise neighbouring vertices kink.
    float obstruction=bottom_at(v+dir*.13)-bottom_at(v-dir*.13);
    float delay=.039*shoal+.024*smoothstep(.045,.34,obstruction);
    float cycle=travel+t*(stage ? .207 : .193)+shift+.048*sin(.79*t+.75*v.y)-delay;
    float group=.5+.5*sin(2.31*cycle+.56*v.x+1.3*cos(t*.32));
    float phase=frac(cycle+.25)-.25;
    float push=smoothstep(-.125,.018,phase)*(1.-smoothstep(.045,.56,phase));
    // A steep face catches up with the toe, followed by a slower collapse.
    // Deep waves are rounded, shoals pitch the lip forward, then the
    // remaining energy spreads into a shallow sheet across the sand.
    float bar=smoothstep(.075,.23,-h)*(1.-smoothstep(.31,.56,-h));
    float surf_zone=stage ? .48*bar : bar*smoothstep(.09,.49,d)*(1.-smoothstep(1.29,1.66,d));
    float seam=noise2d(v*3.7+float2(.31,-.56)*t);
    float comb=noise2d(v*8.6+t*float2(.26,.68));
    float front=phase+.012+.024*(seam-.5)+.008*(comb-.5)*surf_zone;
    float crest=smoothstep(-.058,.002,front)*(1.-smoothstep(.003,.082,front));
    float lip=surf_zone*crest*(.46+.48*seam+.22*comb);
    float energy=.68+.32*group;
    float gain=stage ? .086 : .242;
    float sea=stage ? tide-.017 : -.272+.46*(tide+.24);
    float run=sea+energy*gain*(.87*push+.16*crest);
    float coastal=beach_exposure(v,d)*(1.-smoothstep(1.25,2.28,d));
    float inlet=mouth*smoothstep(1.85,3.49,abs(v.y));
    float weight=stage ? 1. : max(coastal,inlet);
    float chop=sin(dot(v,float2(1.8,4.2))-t*1.67)+.58*sin(dot(v,float2(-3.5,4.6))-t*2.12);
    float outer=smoothstep(.57,1.91,d);
    float surface=lerp(tide,run,weight)+chop*(.005+outer*(storm ? .033 : .014));
    float pitch=lip*energy*weight*(storm ? 1.12 : 1.);
    surface+=pitch*(stage ? .042 : .101);
    // A shorter, oblique wave train sometimes meets the previous surge
    // on its way out. It is strongest in open gaps between the rocks.
    float2 bearing=float2(-.235,.276);
    float2 slant=normalize(.58*dir-bearing);
    float crossing=.58*d+dot(v,bearing)+.339*t+.086*sin(.48*t+1.7*v.x)+.071*rough-delay;
    float crest2=frac(crossing+.32)-.32;
    float packet=smoothstep(.22,.91,.5+.5*sin(.93*t+1.74*v.x+1.29*v.y));
    float open_shelf=stage ? 0. : smoothstep(.22,.56,d)*(1.-smoothstep(1.41,1.84,d));
    float shoulder=smoothstep(-.177,.012,crest2)*(1.-smoothstep(.03,.32,crest2));
    float secondary=packet*open_shelf*shoulder*smoothstep(.078,.22,-h);
    surface+=secondary*(storm ? .107 : .076)*(1.-.63*crest);
    float4 surge=fresh ? (0.).xxxx : surge_state(history.SampleLevel(linearClamp,uv+SURGE_OFFSET,0));
    surface+=surge.x;
    if(stage) surface=min(surface,-.026);
    // Leave a level surface in the hollows, capped by their lowest outlet.
    // Only the actual inundated area can retain water, never a dry tile.
    float beach=stage ? 1. : smoothstep(.015,.19,d)*(1.-smoothstep(1.,1.39,d));
    float spill=bed.SampleLevel(linearClamp,v/extent+.5,0).g;
    float capacity=clamp(spill-h,0.,.088)*beach;
    if(!fresh && capacity>.001){
        float retained=min(old.r*.64-.48,h+capacity);
        float loss=tick_loss(8.,dt_wave,0.)*.64/255.;
        if(retained>h+loss) surface=max(surface,retained-loss);
    }
    // Backtrace the last velocity before applying the incoming impulse.
    // After the crest passes, gravity drains the moving layer downhill.
    float advance=smoothstep(-.135,-.016,phase)*(1.-smoothstep(.027,.18,phase));
    float drain=smoothstep(.095,.244,phase)*(1.-smoothstep(.486,.692,phase));
    float2 prior_flow=fresh ? (0.).xx : flow_velocity(momentum);
    float4 up=history.SampleLevel(linearClamp,flow_uv(v-prior_flow*dt_wave)+MOTION_OFFSET,0);
    float2 carried=fresh ? (0.).xx : lerp(prior_flow,flow_velocity(up),.68);
    float2 drainage=float2(bottom_at(v+px*2.)-bottom_at(v-px*2.),
        bottom_at(v+px.yx*2.)-bottom_at(v-px.yx*2.))/.212;
    float2 downhill=-drainage/max(.74,length(drainage));
    float trapped=smoothstep(.005,.046,capacity);
    float banks=stage ? .58 : beach;
    float pull=drain*(1.-.86*trapped);
    float breaker=advance*(.83+.38*surf_zone)+.44*pitch;
    float2 target=dir*(breaker-.45*pull)+downhill*(.08*advance+.79*pull);
    target+=slant*secondary*(storm ? 1.25 : 1.06);
    target+=tangent*(rough*.24+.06*sin(v.y*4.+t));
    target+=tangent*sin(16.*h+rough*4.)*slope*.23;
    float2 side=float2(-normal.y,normal.x);
    float turning=dot(side,dir);
    target+=side*turning*slope*(advance*.46-pull*.30);
    float2 flow=lerp(carried,target,fresh ? 1. : 1.-exp(-dt_wave*(5.6+9.*advance)));
    if(!fresh && open_shelf>0.){
        // Pressure redistributes the colliding sheet out to both sides.
        // Confine the curl to short-lived eddies in the shear layer.
        float2 centre=uv+SURGE_OFFSET;
        float2 ex=float2(REACH*PANEL/FLOW_SPAN,0.);
        float2 ez=float2(0.,REACH/FLOW_SPAN);
        float4 l=surge_state(history.SampleLevel(linearClamp,centre-ex,0)), r=surge_state(history.SampleLevel(linearClamp,centre+ex,0));
        float4 b=surge_state(history.SampleLevel(linearClamp,centre-ez,0)), f=surge_state(history.SampleLevel(linearClamp,centre+ez,0));
        float2 pressure=float2(r.x-l.x,f.x-b.x)/(2.*REACH);
        float2 curl_grad=abs(float2(r.w,f.w))-abs(float2(l.w,b.w));
        float2 spin=float2(curl_grad.y,-curl_grad.x)*surge.w/max(.18,length(curl_grad));
        flow+=dt_wave*open_shelf*(spin*1.96-pressure*8.3);
    }
    flow-=normal*max(dot(normal,flow),0.)*slope;
    flow*=1.-.81*trapped*drain;
    float reverse_speed=max(0.,-dot(flow,dir));
    // A thin layer outlasts the main waterline. Only a previously flooded
    // patch can supply a rivulet. Limit upslope travel over dry ridges.
    float depth=surface-h;
    float feed=smoothstep(.006,.072,depth)*smoothstep(.0,.086,phase)*(1.-smoothstep(.31,.48,phase));
    float runoff=0.;
    if(banks>0. && !fresh){
        float lanes=noise2d(v*5.4+downhill*.32+rough);
        float released=lerp(momentum.a,up.a,.62);
        float cost=dt_wave*(.62+.94*lanes+.78*trapped);
        float downhill_only=1.-smoothstep(-.004,.033,h-bottom_at(v-prior_flow*dt_wave));
        float remaining=min(momentum.a,released)+max(0.,released-momentum.a)*downhill_only;
        runoff=max(feed,max(0.,remaining-cost));
        float sheet=runoff*pull*banks*smoothstep(.035,.15,-base)*smoothstep(-.17,-.086,depth);
        if(sheet>.03) surface=max(surface,h+sheet*(.047-.017*lanes));
    }
    depth=surface-h;
    float wet=smoothstep(-.014,.025,depth);
    pitch*=smoothstep(.008,.094,depth);

    // Local sediment balance from opposing fluxes. Limit changes to the
    // intertidal sand and let the slope settle before it becomes too steep.
    float change=0.;
    if(!motion && beach>0. && base<-.008 && base>-.42){
        float4 a=history.SampleLevel(linearClamp,flow_uv(v+px),0), b=history.SampleLevel(linearClamp,flow_uv(v-px),0);
        float4 c=history.SampleLevel(linearClamp,flow_uv(v+px.yx),0), f=history.SampleLevel(linearClamp,flow_uv(v-px.yx),0);
        float4 relief=fresh ? (0.).xxxx : (float4(a.a,b.a,c.a,f.a)*255.-128.)*.00032;
        float4 sheet=fresh ? surface.xxxx : float4(a.r,b.r,c.r,f.r)*.64-.48;
        float4 water=sheet-beds-relief;
        float2 loss=float2(mobility(water.x)-mobility(water.y),mobility(water.z)-mobility(water.w));
        float settle=dot(relief,(.25).xxxx)-prior;
        float soft=beach*(1.-smoothstep(.54,1.68,length(grad)))*smoothstep(.008,.082,-base);
        float load=-dot(flow,loss)*.053;
        float rate=(load+settle*3.8-prior*.66)*soft;
        float steps=tick_loss(32.,dt_wave,0.);
        change=clamp(prior+steps*(rate/32.),-.033*soft,.029*soft);
    }
    // A moving shell sheds a short wake on both flanks. The existing field
    // carries the bubbles after it has left, including the last step ashore.
    float wake=0.;
    if(track.x> -90.){
        float2 path=track.zw-track.xy;
        float2 vel=normalize(path);
        float2 rel=v-track.zw;
        float along=dot(rel,vel);
        float across=dot(rel,float2(-vel.y,vel.x));
        float wing=abs(across)-.23+.32*along;
        wake=(1.-smoothstep(.005,.062,abs(wing)))*(1.-smoothstep(.07,.28,abs(along)));
        wake*=smoothstep(.03,.12,depth)*smoothstep(.51,3.,length(path)/max(dt,.001));
        flow+=float2(-vel.y,vel.x)*sign(across)*wake*.52;
    }
    float2 last=flow_uv(v-flow*dt_wave);
    float trail=history.SampleLevel(linearClamp,last,0).b;
    float film=max(wet,fresh ? 0. : old.g-tick_loss(32.+18.*rough,dt_wave,rough)/255.);
    float flecks=noise2d(v*21.-flow*.11+float2(.12*t,-.16*t));
    float surf=weight*(1.-smoothstep(.79,1.53,d));
    float edge=(1.-smoothstep(.008,.065,depth))*wet;
    float froth=smoothstep(.23,.75,flecks+rough*.31);
    float shoaling=1.-smoothstep(.112,.47,depth);
    if(stage) shoaling*=.58*(1.-smoothstep(.07,.29,depth));
    float breaking=max(crest*shoaling,pitch)*smoothstep(.0,.064,depth)*(.35+.64*froth);
    float churn=surge.z*(.37+.48*froth+.29*abs(surge.w));
    breaking=max(breaking,secondary*shoaling*froth*.39);
    float spume=edge*(.35+.5*froth)*advance;
    if(stage) spume*=.73;
    float shear=slope*abs(turning)*mobility(depth);
    float retreat=smoothstep(.085,.53,reverse_speed)*pull*banks;
    float streamers=retreat*max(shear,runoff*mobility(depth))*smoothstep(.31,.76,flecks)*.45;
    float birth=max(surf*max(breaking,max(spume,streamers)),wake*(.29+.34*flecks));
    birth=max(birth,churn*smoothstep(.013,.083,depth)*smoothstep(.08,.25,surge.z));
    float decay=lerp(.34+.49*flecks,.107+.16*flecks,banks*surf);
    float left=fresh ? 0. : max(0.,trail-dt_wave*decay);
    float foam=max(birth,left)*smoothstep(-.004,.013,depth);
    if(motion) return float4((flow/.012+128.)/255.,pitch,runoff);
    return float4((surface+.48)/.64,film,foam,(128.+change/.00032)/255.);
}

float4 SwashPS(float4 pixel : SV_Position) : SV_Target {
    float2 UV = pixel.xy / float2(1400,448);
    float elapsed=dt*(storm ? 1.25 : 1.);
    float panel=floor(UV.x/PANEL);
    float2 uv=UV-panel*MOTION_OFFSET;
    float2 v=(uv*float2(1./PANEL,1.)-.5)*FLOW_SPAN;
    if(panel<2.) return swash_step(uv,v,panel>.5,elapsed);
    else if(panel<3.) return impact_step(uv,v,elapsed);
    else return launch_step(UV,elapsed);
}
