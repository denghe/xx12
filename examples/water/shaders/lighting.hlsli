#include "scene.hlsli"

struct Vertex {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float3 color : COLOR;
    float deform : TEXCOORD;
};
struct LandPixel {
    float4 clip : SV_Position;
    float3 world : TEXCOORD;
    float3 normal : NORMAL;
    float3 tint : COLOR;
    float3 local : TEXCOORD1;
};
float3 positionAt(Vertex i) {
    if(i.deform>0.)
        i.position.y+=bed_change(flow_map.SampleLevel(linearClamp,flow_uv(i.position.xz),0).a);
    return i.position;
}
LandPixel LandVS(Vertex i){
    LandPixel o;
    o.local=positionAt(i);
    o.world=mul(float4(o.local,1),model).xyz;
    o.clip=mul(float4(o.local,1),viewProjection);
    o.normal=mul(i.normal,(float3x3)normalMatrix);
    o.tint=i.color;
    return o;
}
float4 ShadowVS(Vertex i) : SV_Position {
    return mul(mul(float4(positionAt(i),1),model),lightProjection);
}
float ShadowPS(float4 i : SV_Position) : SV_Target {return i.z;}

// Project a normal-offset receiver into the sun's orthographic depth map.
float shadow(float3 world,float3 N) {
    float3 p=mul(float4(world+N*.002,1),lightProjection).xyz;
    float2 uv=p.xy*float2(.5,-.5)+.5;
    if(any(uv<0.) || any(uv>1.)) return 1.;
    float light=0.;
    [unroll] for(int j=-2;j<=2;j++) {
        [unroll] for(int i=-2;i<=2;i++) {
            float z=shadows.SampleLevel(nearestClamp,uv+float2(i,j)*(1.6/2048.),0);
            light+=step(p.z-.00022,z);
        }
    }
    float fade=1.-smoothstep(shadowDistance*.9,shadowDistance,length(world-camera));
    return 1.-.89*fade*(1.-light/25.);
}

float pow5(float x) {float x2=x*x; return x2*x2*x;}
float3 direct(float3 N,float3 V,float3 L,float3 base,float3 f0,float r){
    float3 H=normalize(L+V);
    float nl=saturate(dot(N,L)),nv=saturate(dot(N,V));
    float nh=saturate(dot(N,H)),lh=saturate(dot(L,H));
    // Burley diffuse, Schlick Fresnel and GGX with correlated Smith visibility.
    float fd90=2.*lh*lh*r-.5;
    float diffuse=(1.+fd90*pow5(1.-nl))*(1.+fd90*pow5(1.-nv));
    float a=max(r*r,.002),a2=a*a;
    float d=1.+(a2-1.)*nh*nh;
    float distribution=a2/(d*d);
    float visibility=.5/max(.0001,lerp(2.*nv*nl,nv+nl,a));
    float3 fresnel=lerp(f0,1.,pow5(1.-lh));
    return nl*(base*diffuse+distribution*visibility*fresnel);
}
float3 sky(float3 dir) {
    float3 top=float3(103,159,210)/255.,skyHorizon=float3(255,247,230)/255.;
    float3 ground=float3(119,97,78)/255.,groundHorizon=float3(225,194,151)/255.;
    float3 result=dir.y>=0.?lerp(skyHorizon,top,pow(saturate(dir.y),.52)):
                              lerp(groundHorizon,ground,pow(saturate(-dir.y),.52));
    return result+sunColor*sunEnergy*smoothstep(.951057,1.,dot(dir,sunDirection));
}
float3 linearize(float3 c){
    return lerp(c/12.92,pow((c+.055)/1.055,2.4),step(.04045,c));
}
float3 srgb(float3 c){
    return lerp(c*12.92,1.055*pow(max(c,0.),1./2.4)-.055,step(.0031308,c));
}
float4 shade(LandPixel i,float3 N,float3 albedo,float roughness,float specular,float metal){
    float3 V=normalize(camera-i.world);
    albedo=linearize(albedo);
    float3 f0=lerp(.16*specular*specular,albedo,metal);
    float3 base=albedo*(1.-metal);
    float3 result=base*linearize(ambientColor)*(tableau?.28:.43);
    float3 sunLight=linearize(sunColor)*sunEnergy*shadow(i.world,N)*direct(N,V,sunDirection,base,f0,roughness);
    result+=linearize(float3(183,221,255)/255.)*.32*direct(N,V,float3(.54979,.40674,.72959),base,f0,roughness);
    result+=linearize(rimColor)*rimEnergy*direct(N,V,float3(-.12288,.46947,.87435),base,f0,roughness);
    float3 reflection=linearize(sky(reflect(-V,N)));
    float3 fresnel=lerp(f0,max(1.-roughness,f0),pow5(1.-saturate(dot(V,N))));
    result+=reflection*fresnel*(1.-.6*roughness);
    // GL Compatibility adds the shadow-casting light in a separate sRGB pass.
    return float4(saturate(srgb(result)+srgb(sunLight)),-mul(float4(i.world,1),view).z);
}

float4 SolidPS(LandPixel i) : SV_Target {
    return shade(i,normalize(i.normal),i.tint,i.local.y<-.65?.39:.49,.5,0.);
}
