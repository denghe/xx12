#include "gpu.h"
#include "xx_dx12.h"
#include "SceneVS.h"
#include "ScenePS.h"
#include "CompositeVS.h"
#include "CompositePS.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace hit {
namespace {
using namespace xx;

struct SceneParams {
    float sx, sy, ox, oy;
    uint32_t maskSrv;
    uint32_t flags;
    uint32_t pad0, pad1;
};
static_assert(sizeof(SceneParams) == 32);

struct CompositeParams {
    uint32_t left, right, pad0, pad1;
};
static_assert(sizeof(CompositeParams) == 16);

struct alignas(16) Instance {
    float p00[2];
    float p10[2];
    float p01[2];
    uint32_t srv, samp;
    float mult[4];
    float add[4];
};
static_assert(sizeof(Instance) == 64);

struct GpuTexture {
    Texture texture;
    uint64_t page{};
    uint32_t srv{}, samp{};
};

struct State {
    bool ready{};
    DX12Pipeline scenePipe, compositePipe;
    std::vector<GpuTexture> textures;
    Texture sceneTarget;
    std::vector<Texture> maskTargets;
    int sceneW{}, sceneH{};
    D3D12_SAMPLER_DESC linearSampler{}, nearestSampler{};
    std::vector<Instance> instances;
};

State& S() {
    static State* state=[] { return new State(); }();
    return *state;
}

D3D12_SAMPLER_DESC MakeSampler(D3D12_FILTER filter) {
    D3D12_SAMPLER_DESC d{};
    d.Filter=filter;
    d.AddressU=d.AddressV=d.AddressW=D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    d.MipLODBias=0.f;
    d.MaxAnisotropy=1;
    d.ComparisonFunc=D3D12_COMPARISON_FUNC_NEVER;
    d.BorderColor[0]=d.BorderColor[1]=d.BorderColor[2]=d.BorderColor[3]=0.f;
    d.MinLOD=0.f;
    d.MaxLOD=D3D12_FLOAT32_MAX;
    return d;
}
}

bool gpuInit() {
    auto& s=S();
    if (s.ready) return true;
    if (!DX12GetDevice()) return false;
    s.linearSampler=MakeSampler(D3D12_FILTER_MIN_MAG_MIP_LINEAR);
    s.nearestSampler=MakeSampler(D3D12_FILTER_MIN_MAG_MIP_POINT);

    constexpr XY corners[4]={{0,0},{0,1},{1,0},{1,1}};
    s.scenePipe.Init(shaderSceneVS,shaderScenePS,{
        DX12Binding::CBV(0,D3D12_SHADER_VISIBILITY_ALL),
        DX12Binding::BindlessTextures(0,1,D3D12_SHADER_VISIBILITY_ALL),
        DX12Binding::BindlessSamplers(0,1,D3D12_SHADER_VISIBILITY_PIXEL),
    },{
        {"POSITION",0,DXGI_FORMAT_R32G32_FLOAT,0,0,false,0},
        {"QTOPLEFT",0,DXGI_FORMAT_R32G32_FLOAT,1,offsetof(Instance,p00),true,1},
        {"QTOPRIGHT",0,DXGI_FORMAT_R32G32_FLOAT,1,offsetof(Instance,p10),true,1},
        {"QBOTLEFT",0,DXGI_FORMAT_R32G32_FLOAT,1,offsetof(Instance,p01),true,1},
        {"TEXINFO",0,DXGI_FORMAT_R32G32_UINT,1,offsetof(Instance,srv),true,1},
        {"MULT",0,DXGI_FORMAT_R32G32B32A32_FLOAT,1,offsetof(Instance,mult),true,1},
        {"ADD",0,DXGI_FORMAT_R32G32B32A32_FLOAT,1,offsetof(Instance,add),true,1},
    },sizeof(XY),sizeof(Instance));
    s.scenePipe.UpdateVertices(corners,4);

    s.compositePipe.Init(shaderCompositeVS,shaderCompositePS,{
        DX12Binding::CBV(0,D3D12_SHADER_VISIBILITY_ALL),
        DX12Binding::Texture(0,D3D12_SHADER_VISIBILITY_PIXEL),
    },{
        {"POSITION",0,DXGI_FORMAT_R32G32_FLOAT,0,0,false,0},
    },sizeof(XY),0);
    s.compositePipe.UpdateVertices(corners,4);

    int count=gpuPictureCount();
    struct Prep {
        uint32_t* px;
        int w,h,stride;
    };
    std::vector<Prep> preps;
    preps.reserve(count);
    for (int i=0;i<count;++i) {
        GpuBaseImage img;
        if (!gpuPictureBase(i,img) || img.w<=0 || img.h<=0) continue;
        preps.push_back({img.px,img.w,img.h,img.stride});
    }
    // FFDec shape exports can contain a few columns/rows of transparent
    // padding outside the painted content. Extending content into that
    // padding (up to a few texels) closes seams between overlapping tiles
    // without shifting or rescaling the artwork. Mutate the base pixels in
    // place; CPU art data is released right after GPU initialization.
    parallelFor(int(preps.size()),[&](int index) {
        auto const& q=preps[index];
        int minX=q.w,maxX=-1,minY=q.h,maxY=-1;
        for (int y=0;y<q.h;++y) {
            auto const* row=q.px+size_t(y)*q.stride;
            for (int x=0;x<q.w;++x) if (row[x]>>24) {
                minX=std::min(minX,x); maxX=std::max(maxX,x);
                minY=std::min(minY,y); maxY=std::max(maxY,y);
            }
        }
        if (maxX<minX || maxY<minY) return;
        constexpr int bleed=4;
        for (int y=0;y<q.h;++y) {
            int sy=std::clamp(y,minY,maxY);
            auto* row=q.px+size_t(sy)*q.stride;
            auto* dst=q.px+size_t(y)*q.stride;
            for (int x=0;x<q.w;++x) {
                int sx=std::clamp(x,minX,maxX);
                if (std::abs(sx-x)<=bleed && std::abs(sy-y)<=bleed) dst[x]=row[sx];
            }
        }
    });

    s.textures.resize(count);
    for (int i=0;i<count;++i) {
        GpuBaseImage img;
        if (!gpuPictureBase(i,img) || img.w<=0 || img.h<=0) continue;
        int w=img.w,h=img.h;
        int levels=int(std::bit_width(unsigned(std::max(w,h))));
        if (levels<1) levels=1;
        auto& gt=s.textures[i];
        gt.texture.texture.Init(UINT(w),UINT(h),DXGI_FORMAT_R8G8B8A8_UNORM,true,1,{},UINT(levels));
        gt.texture.texture.Upload(img.px,UINT(img.stride*4),0);
        if (levels>1) gt.texture.TryGenerateMipmap(UINT(levels));
    }
    s.ready=true;
    return true;
}

void gpuEnsureTargets(int width,int height,int maskCount) {
    auto& s=S();
    if (!s.ready || width<=0 || height<=0) return;
    if (s.sceneW!=width || s.sceneH!=height) {
        s.sceneTarget.texture.Init(UINT(width),UINT(height),DXGI_FORMAT_R8G8B8A8_UNORM,
            true,1,RGBA8{204,204,204,255},1);
        s.sceneTarget.size={float(width),float(height)};
        s.sceneTarget.SetParm(TextureFilter::Nearest,TextureWrap::Clamp);
        s.sceneW=width;
        s.sceneH=height;
        s.maskTargets.clear();
    }
    if (int(s.maskTargets.size())<maskCount) {
        size_t old=s.maskTargets.size();
        s.maskTargets.resize(size_t(maskCount));
        for (size_t i=old;i<s.maskTargets.size();++i) {
            auto& t=s.maskTargets[i];
            t.texture.Init(UINT(width),UINT(height),DXGI_FORMAT_R8G8B8A8_UNORM,
                true,1,RGBA8{0,0,0,0},1);
            t.size={float(width),float(height)};
        }
    }
}

void gpuSubmit(GpuFrame const& frame,float windowW,float windowH,float scale) {
    auto& s=S();
    if (!s.ready || s.sceneW<=0 || s.sceneH<=0 || windowW<=0.f || windowH<=0.f) return;
    int w=s.sceneW;

    float logicalW=float(renderWidth/renderPixelsPerUnit);
    float originX=(windowW-logicalW*scale)*0.5f;
    float originY=(windowH-float(logicalHeight)*scale)*0.5f;
    SceneParams sp{};
    sp.sx=2.f*scale/windowW;
    sp.sy=-2.f*scale/windowH;
    sp.ox=(originX+float(viewportMarginX)*scale)*2.f/windowW-1.f;
    sp.oy=1.f-originY*2.f/windowH;

    CompositeParams cp{};
    if (frame.edgeFill) {
        long l=std::lround(originX+float(viewportMarginX)*scale);
        long r=std::lround(originX+(float(viewportMarginX)+logicalWidth)*scale);
        cp.left=uint32_t(std::clamp<long>(l,0,w));
        cp.right=uint32_t(std::clamp<long>(r,long(cp.left),w));
        if (cp.right<=cp.left) { cp.left=0; cp.right=uint32_t(w); }
    } else {
        cp.left=0;
        cp.right=uint32_t(w);
    }

    DX12BindRenderTarget(s.sceneTarget.texture);
    DX12Clear(RGBA8{204,204,204,255});
    DX12SetBlend({BlendFactor::One,BlendFactor::OneMinusSrcAlpha});
    DX12SetRasterizer(D3D12_CULL_MODE_NONE);
    DX12BeginBindlessBatch(0);
    uint64_t pageId=DX12GetBindlessPageId();
    int bound=-1;
    std::vector<uint8_t> cleared;
    if (frame.maskCount>0) cleared.assign(size_t(frame.maskCount),0);

    for (auto const& pass:frame.passes) {
        if (pass.draws.empty()) continue;
        if (pass.writeTarget>=0) {
            int target=pass.writeTarget;
            if (target>=int(s.maskTargets.size())) continue;
            DX12BindRenderTarget(s.maskTargets[target].texture);
            if (target>=int(cleared.size())) cleared.resize(size_t(target)+1,0);
            if (!cleared[target]) {
                DX12Clear(RGBA8{0,0,0,0});
                cleared[target]=1;
            }
            bound=target;
        } else if (bound!=-1) {
            DX12BindRenderTarget(s.sceneTarget.texture);
            bound=-1;
        }

        sp.maskSrv=0;
        sp.flags=pass.writeTarget>=0?1u:0u;
        if (pass.sampleMask>=0 && pass.sampleMask<int(s.maskTargets.size())) {
            auto idx=DX12RegisterBindlessTexture(s.maskTargets[pass.sampleMask].texture,s.nearestSampler);
            sp.maskSrv=idx.srv;
            sp.flags|=2u;
        }

        s.instances.resize(pass.draws.size());
        for (size_t i=0;i<pass.draws.size();++i) {
            GpuDraw const& d=pass.draws[i];
            if (d.texture<0 || d.texture>=int(s.textures.size())) continue;
            auto& gt=s.textures[d.texture];
            if (gt.page!=pageId || gt.page==0) {
                auto idx=DX12RegisterBindlessTexture(gt.texture.texture,s.linearSampler);
                gt.srv=idx.srv;
                gt.samp=idx.sampler;
                gt.page=pageId;
            }
            auto& in=s.instances[i];
            in.p00[0]=d.x0; in.p00[1]=d.y0;
            in.p10[0]=d.x1; in.p10[1]=d.y1;
            in.p01[0]=d.x2; in.p01[1]=d.y2;
            in.srv=gt.srv;
            in.samp=gt.samp;
            for (int k=0;k<4;++k) {
                in.mult[k]=d.color.mult[k];
                in.add[k]=d.color.add[k];
            }
        }
        s.scenePipe.SetConstants(0,&sp,sizeof(sp));
        s.scenePipe.UpdateInstances(s.instances.data(),UINT(s.instances.size()));
        s.scenePipe.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        s.scenePipe.Draw(4,UINT(s.instances.size()));
    }

    DX12BindBackBuffer();
    DX12SetBlend({BlendFactor::One,BlendFactor::Zero});
    DX12SetRasterizer(D3D12_CULL_MODE_NONE);
    s.compositePipe.SetConstants(0,&cp,sizeof(cp));
    DX12BindTexture(0,s.sceneTarget);
    s.compositePipe.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    s.compositePipe.Draw(4);
    DX12UnbindShaderResources();
    DX12SetBlend({BlendFactor::One,BlendFactor::OneMinusSrcAlpha});
}

}
