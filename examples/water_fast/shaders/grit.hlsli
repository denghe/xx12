float hash(float2 x){
    float3 v=frac(x.xyx*float3(.1031,.1030,.0973));
    v+=dot(v,v.yzx+33.33);
    return frac((v.x+v.y)*v.z);
}
float noise2d(float2 v){
    float2 i=floor(v), f=frac(v);
    f=f*f*(3.-2.*f);
    return lerp(lerp(hash(i),hash(i+float2(1,0)),f.x),lerp(hash(i+float2(0,1)),hash(i+1.),f.x),f.y);
}
float bank(float2 v){
    float z=v.y;
    float island=min(abs(v.x+.12*sin(z*2.4)+.042*sin(z*5.5))-.55+.05*cos(z*4.),3.89-abs(z)+.22*cos(v.x*3.2));
    return island+.083*(noise2d(v*8.)-.5)+.026*sin(v.x*24.+z*17.);
}

// Shared by the sand and water materials. Negative distance is inland.
float beach_distance(float2 v){
    float2 d=abs(v)-float2(2.54,2.26);
    return length(max(d,(0.).xx))+min(max(d.x,d.y),0.)-.84;
}
static const float FLOW_SPAN=12.;
// A midpoint of 128 encodes the undisturbed bed exactly in RGBA8.
float bed_change(float a){
    return (a*255.-128.)*.00032;
}
// One atlas, three square fields and a 1/8-width strip of launch records.
// The pitch is 1 / (3 + 1/8). Keep stencil samples inside their own tile.
static const float PANEL=.32;
static const float2 MOTION_OFFSET=float2(PANEL,0.);
static const float2 SURGE_OFFSET=float2(2.*PANEL,0.);
float2 flow_uv(float2 v){
    return clamp(v/FLOW_SPAN+.5,(.01).xx,(.99).xx)*float2(PANEL,1.);
}
float2 flow_velocity(float4 state){
    return (state.rg*255.-128.)*.012;
}
// Signed height, vertical speed, entrained air, signed circulation.
float4 surge_state(float4 encoded){
    return (encoded*255.-float4(128.,128.,0.,128.))*float4(.00042,.005,1./255.,1./127.);
}
float spray_clock(float t,float seed){
    return t/(.38+.12*seed)+seed*13.;
}
float2 shore_direction(float2 v,bool stage){
    if(stage) return float2(.09,.996);
    float2 coast=max(abs(v)-float2(2.54,2.26),(.001).xx)*sign(v);
    float2 dir=-normalize(coast+(.00001).xx);
    float inlet=(1.-smoothstep(.35,1.32,abs(v.x)))*smoothstep(1.6,2.8,abs(v.y));
    return lerp(dir,float2(.04,-sign(v.y)),inlet);
}
// Both the launch-record update and the billboard use this trajectory.
float3 launch_velocity(float4 site,float4 record,float cycle,float bead,float mass){
    float2 dir=shore_direction(site.xy,false);
    float seed=hash(site.xy*29.+floor(cycle)+bead*13.);
    float2 speed=(record.gb*255.-128.)*.012;
    float spread=bead==0. ? 0. : (bead-1.5)*(.32+.83*mass);
    speed+=spread*float2(-dir.y,dir.x)+dir*(.31*seed-.25);
    float up=(.64+seed+.32*site.b)*sqrt(record.a);
    return float3(speed.x,up,speed.y);
}
float3 spray_position(float4 site,float4 record,float3 velocity,float t){
    float2 dir=shore_direction(site.xy,false);
    float2 origin=site.xy+dir*(.055*record.a*(1.-site.b));
    return float3(origin.x,record.r*.64-.48,origin.y)+t*velocity-float3(0.,4.905*t*t,0.);
}
float beach_exposure(float2 v,float d){
    // Keep the channel mouths connected when the outer wave recedes.
    float mouth=1.-smoothstep(1.08,1.72,abs(v.x+.32));
    return smoothstep(-.24,.09,d)*lerp(1.,smoothstep(.13,.74,d),mouth);
}
