// Local wave response on the wet shelf. Inputs come from the last complete
// flow step, so both sides of a meeting use the same velocities and depths.
static const float4 STILL=float4(128.,128.,0.,128.)/255.;
static const float REACH=.068;

float2 wet_velocity(float2 v){
    float2 uv=flow_uv(v);
    float4 field=history.SampleLevel(linearClamp,uv,0);
    float column=field.r*.64-.48-bottom_at(v)-bed_change(field.a);
    return flow_velocity(history.SampleLevel(linearClamp,uv+MOTION_OFFSET,0))*smoothstep(.002,.044,column);
}

float4 impact_step(float2 uv,float2 v,float elapsed){
    float d=beach_distance(v);
    if(fresh || stage || d<.045 || d>1.94) return STILL;
    float4 field=history.SampleLevel(linearClamp,uv,0);
    float column=field.r*.64-.48-bottom_at(v)-bed_change(field.a);
    if(column<=.003) return STILL;
    float wet=smoothstep(.003,.041,column)*smoothstep(.045,.23,d)*(1.-smoothstep(1.55,1.94,d));
    float2 e=float2(REACH,0.);
    float2 l=wet_velocity(v-e), r=wet_velocity(v+e);
    float2 b=wet_velocity(v-e.yx), f=wet_velocity(v+e.yx);
    float2 dx=r-l, dz=f-b;
    // Compression measures volume piling up. Opposite signs distinguish
    // a head-on collision from the back of a single slowing wave.
    float compression=max(0.,-dx.x-dz.y);
    float opposing=max(0.,max(min(l.x,-r.x),min(b.y,-f.y)));
    float curl=dx.y-dz.x;
    // A travelling face has high compression too. Air is mostly entrained
    // by different headings or by a rock directly in the path.
    float turning=max(length(l)*length(r)-dot(l,r),length(b)*length(f)-dot(b,f));
    float crossing=smoothstep(.075,.89,turning);
    float closing=wet*smoothstep(.21,1.22,compression+.9*opposing);
    float shear=wet*smoothstep(.29,1.38,abs(curl));
    float hit=closing*lerp(.12,.65,crossing)+.35*closing*smoothstep(.02,.46,opposing);

    // A damped wave equation for the disturbance above the driven swell.
    // The maximum Courant number is .52 * (.067 * 1.25) / .068 < .65.
    // Signed vertical speed allows a brief trough after the rebound.
    float4 prev=surge_state(history.SampleLevel(linearClamp,uv+SURGE_OFFSET,0));
    float2 c=uv+SURGE_OFFSET;
    float2 ex=float2(REACH*PANEL/FLOW_SPAN,0.);
    float2 ez=float2(0.,REACH/FLOW_SPAN);
    float lap=(history.SampleLevel(linearClamp,c+ex,0).r+history.SampleLevel(linearClamp,c-ex,0).r+
        history.SampleLevel(linearClamp,c+ez,0).r+history.SampleLevel(linearClamp,c-ez,0).r-4.*128./255.)*255.*.00042-4.*prev.x;
    float acceleration=(.52*.52/(REACH*REACH))*lap-33.*prev.x+3.95*hit;
    float speed=clamp((prev.y+elapsed*acceleration)*exp(-elapsed*4.25),-.60,.60);
    float rise=clamp(prev.x+speed*elapsed,-.035,.048);
    // Advect entrained air and the sign of the eddy past the collision.
    float2 drift=flow_velocity(history.SampleLevel(linearClamp,uv+MOTION_OFFSET,0));
    float4 from=surge_state(history.SampleLevel(linearClamp,flow_uv(v-drift*elapsed)+SURGE_OFFSET,0));
    float air=max(hit+.25*shear*crossing,from.z*exp(-3.65*elapsed));
    float spin=lerp(from.w,clamp(curl*1.64,-1.,1.),1.-exp(-elapsed*8.));
    float fade=exp(-elapsed*(1.-wet)*22.);
    return STILL+float4(rise/.00042,speed/.005,air*255.,spin*127.)*(fade/255.);
}

// R is launch height, GB horizontal velocity, A launch impulse. A drop
// keeps these initial conditions even if the crest recedes in mid-flight.
// A=1 switches to a short landing ring, with RG offset and B contact time.
float4 launch_step(float2 uv,float elapsed){
    if(fresh || stage) return (0.).xxxx;
    float4 site=sites.SampleLevel(nearestClamp,float2((uv.x-3.*PANEL)*8./PANEL,uv.y),0);
    float clock=spray_clock(seconds,site.a);
    if(floor(clock)==floor(spray_clock(seconds-elapsed,site.a))){
        float4 record=history.SampleLevel(linearClamp,uv,0);
        if(record.a<.01 || record.a>.99) return record;
        float age=frac(clock)*(.38+.12*site.a);
        float3 velocity=launch_velocity(site,record,clock,0.,0.);
        if(velocity.y>age*9.81) return record;
        float3 location=spray_position(site,record,velocity,age);
        float4 below=history.SampleLevel(linearClamp,flow_uv(location.xz),0);
        float bottom=bottom_at(location.xz)+bed_change(below.a);
        float water=below.r*.64-.48;
        if(location.y>max(water,bottom)) return record;
        if(water<bottom+.018 || record.a<.58) return (0.).xxxx;
        return float4((location.xz-site.xy)*.77+.5,age*2.,1.);
    }
    float2 dir=shore_direction(site.xy,false);
    float2 v=site.xy-dir*site.b*(.065+.095*site.a);
    float2 sample_uv=flow_uv(v);
    float4 field=history.SampleLevel(linearClamp,sample_uv,0);
    float4 motion=history.SampleLevel(linearClamp,sample_uv+MOTION_OFFSET,0);
    float column=field.r*.64-.48-bottom_at(v)-bed_change(field.a);
    if(column<.012) return (0.).xxxx;
    float2 flow=flow_velocity(motion);
    float speed=max(0.,dot(flow,dir));
    float toe=history.SampleLevel(linearClamp,flow_uv(v+dir*.105)+MOTION_OFFSET,0).b;
    float plunge=smoothstep(.15,.52,motion.b)*smoothstep(-.045,.25,motion.b-toe);
    float strike=site.b*smoothstep(.09,.48,motion.b);
    float4 collision=surge_state(history.SampleLevel(linearClamp,sample_uv+SURGE_OFFSET,0));
    float kick=collision.z*smoothstep(.0,.065,collision.y);
    float impulse=max(max(plunge,strike)*smoothstep(.26,.92,speed),kick);
    float random=hash(site.xy*53.+floor(clock));
    if(impulse<.08+.42*random) return (0.).xxxx;
    float2 tangent=float2(-dir.y,dir.x);
    // The thin lip throws forward. Rocks reflect some water back out and
    // a converging pair of currents fans out along its strand of contact.
    float2 travel=lerp(flow*.53+dir*.24,dir*(random-.59),site.b);
    travel+=tangent*(site.a-.5)*(.86+site.b+1.2*kick);
    return float4(field.r,(travel/.012+128.)/255.,min(.97,impulse*(.84+.32*site.b)));
}
