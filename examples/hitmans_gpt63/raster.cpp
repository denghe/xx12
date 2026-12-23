#include "movie.h"
#include "xx_stbimage.h"
#include <TaskScheduler.h>
#include <fstream>

namespace hit {
uint32_t pixels[renderHeight][renderWidth];
namespace {
struct Mip {
    int w{},h{};
    std::vector<uint32_t> px;
};
struct Picture {
    float x,y,w,h,scale;
    std::vector<Mip> mips;
};
std::unordered_map<int,std::map<int,Picture>> art;
using Mask=std::vector<uint8_t>;

enki::TaskScheduler& scheduler() {
    static enki::TaskScheduler* instance=[] {
        auto* p=new enki::TaskScheduler();
        p->Initialize();
        return p;
    }();
    return *instance;
}

// Interpolate premultiplied samples to avoid dark outlines around the baked paths.
uint32_t lerp(uint32_t a,uint32_t b,unsigned t) {
    constexpr unsigned rb=0x00ff00ff;
    auto lo=((a&rb)*(256-t)+(b&rb)*t)>>8;
    auto hi=((a>>8&rb)*(256-t)+(b>>8&rb)*t);
    return (lo&rb)|(hi&~rb);
}
void paint(Picture const& p,Matrix m,Color const& color,Mask const* mask,Mask* write) {
    m.a*=renderScale; m.b*=renderScale; m.c*=renderScale; m.d*=renderScale;
    m.x*=renderScale; m.y*=renderScale;
    double det=m.a*m.d-m.b*m.c;
    if (std::abs(det)<1e-10) return;
    m.x+=m.a*p.x+m.c*p.y; m.y+=m.b*p.x+m.d*p.y;
    auto x1=m.a*p.w,x2=m.c*p.h,y1=m.b*p.w,y2=m.d*p.h;
    auto clip=[](double a,int max){return int(std::clamp(a,0.,double(max)));};
    int l=clip(m.x+std::min(0.,x1)+std::min(0.,x2),renderWidth);
    int r=clip(std::ceil(m.x+std::max(0.,x1)+std::max(0.,x2)),renderWidth);
    int t=clip(m.y+std::min(0.,y1)+std::min(0.,y2),renderHeight);
    int b=clip(std::ceil(m.y+std::max(0.,y1)+std::max(0.,y2)),renderHeight);
    if (l>=r || t>=b) return;
    auto const& mips=p.mips;
    int level=0;
    if (!lowQuality) {
        double ratio=p.scale/std::sqrt(std::abs(det));
        while (ratio>1.0 && level+1<int(mips.size())) { ratio*=.5; ++level; }
    }
    auto const& mip=mips[level];
    int iw=mip.w, ih=mip.h;
    auto const* img=mip.px.data();
    double du=m.d*p.scale/det,dv=-m.b*p.scale/det;
    double urow=-m.c*p.scale/det,vrow=m.a*p.scale/det;
    bool plain=true;
    for (int i=0;i<4;++i) plain&=color.mult[i]==1 && !color.add[i];
    bool fast=plain && !write && !mask && !lowQuality;
    bool fullInside=false;
    if (fast) {
        fullInside=true;
        for (double px:{l+.5,r-.5}) for (double py:{t+.5,b-.5}) {
            double fx=px-m.x, fy=py-m.y;
            double u=fx*du+fy*urow, v=fx*dv+fy*vrow;
            fullInside&=u>=.001 && u<double(iw)-.001 && v>=.001 && v<double(ih)-.001;
        }
    }
    auto work=[&](int ya,int yb) {
        int64_t us=int64_t(std::llround(du*65536.0));
        int64_t vs=int64_t(std::llround(dv*65536.0));
        for (int y=ya;y<yb;++y) {
            double fy=y+.5-m.y;
            double u=(l+.5-m.x)*du+fy*urow;
            double v=(l+.5-m.x)*dv+fy*vrow;
            int64_t uf=int64_t(std::llround(u*65536.0));
            int64_t vf=int64_t(std::llround(v*65536.0));
            auto* dst=pixels[y];
            if (fullInside) {
                for (int x=l;x<r;++x,uf+=us,vf+=vs) {
                    int64_t pu=uf-32768, pv=vf-32768;
                    if (pu<0) pu=0;
                    if (pv<0) pv=0;
                    int ix=int(pu>>16), iy=int(pv>>16);
                    int ix1=std::min(ix+1,iw-1), iy1=std::min(iy+1,ih-1);
                    auto row=img+size_t(iy)*iw, next=img+size_t(iy1)*iw;
                    unsigned fu=unsigned((pu>>8)&255), fv=unsigned((pv>>8)&255);
                    auto src=lerp(lerp(row[ix],row[ix1],fu),lerp(next[ix],next[ix1],fu),fv);
                    unsigned a=src>>24;
                    if (!a) continue;
                    auto& d=dst[x];
                    if (a==255) { d=src; continue; }
                    auto back=lerp(d,0,a+(a>>7));
                    d=(src+(back&0xffffff))|0xff000000;
                }
                continue;
            }
            auto const* mrow=mask?mask->data()+size_t(y)*renderWidth:nullptr;
            auto* wrow=write?write->data()+size_t(y)*renderWidth:nullptr;
            for (int x=l;x<r;++x,uf+=us,vf+=vs) {
                if (mrow && !mrow[x]) continue;
                if (uf<0 || vf<0 || uf>=int64_t(iw)<<16 || vf>=int64_t(ih)<<16) continue;
                uint32_t src;
                if (lowQuality) {
                    src=img[(vf>>16)*iw+(uf>>16)];
                } else {
                    int64_t pu=uf-32768, pv=vf-32768;
                    if (pu<0) pu=0;
                    if (pv<0) pv=0;
                    int ix=int(pu>>16), iy=int(pv>>16);
                    int ix1=std::min(ix+1,iw-1), iy1=std::min(iy+1,ih-1);
                    auto row=img+size_t(iy)*iw, next=img+size_t(iy1)*iw;
                    unsigned fu=unsigned((pu>>8)&255), fv=unsigned((pv>>8)&255);
                    src=lerp(lerp(row[ix],row[ix1],fu),lerp(next[ix],next[ix1],fu),fv);
                }
                unsigned a=src>>24;
                if (!a) continue;
                if (wrow) { wrow[x]=1; continue; }
                auto& d=dst[x];
                if (plain && a==255) { d=src; continue; }
                if (!plain) {
                    auto clamp=[](float f){return unsigned(std::clamp(f,0.f,255.f));};
                    auto alpha=clamp(a*color.mult[3]+color.add[3]);
                    uint32_t rgb=0;
                    for (int i=0;i<3;++i) {
                        auto v0=clamp(((src>>(i*8))&255)*255.f/a*color.mult[i]+color.add[i]);
                        rgb|=(v0*alpha/255)<<(i*8);
                    }
                    src=rgb; a=alpha;
                }
                auto back=lerp(d,0,a+(a>>7));
                d=(src+(back&0xffffff))|0xff000000;
            }
        }
    };
    if (int64_t(b-t)*(r-l)>=24*1024) {
        enki::TaskSet task(uint32_t(b-t),[&](enki::TaskSetPartition range,uint32_t) {
            work(t+int(range.start),t+int(range.end));
        });
        task.m_MinRange=4;
        auto& sched=scheduler();
        sched.AddTaskSetToPipe(&task);
        sched.WaitforTask(&task);
    } else work(t,b);
}
void visit(Clip* c,Matrix const& parent,Color const& tint,Mask const* mask,Mask* write,float alpha) {
    auto m0 = previousStates.find(c);
    Matrix local = c->m;
    bool stable = m0 != previousStates.end();
    if (stable) {
        auto const& p = m0->second;
        // Animated/morphing/effect clips must not be blended across states.
        // Their frame, ratio or tint can change independently of their motion.
        stable = p.frame == c->frame && p.generation == c->generation &&
            p.ratio == c->ratio && std::equal(std::begin(p.color.mult),std::end(p.color.mult),std::begin(c->color.mult)) &&
            std::equal(std::begin(p.color.add),std::end(p.color.add),std::begin(c->color.add));
    }
    if (stable) {
        auto const& p = m0->second;
        local.a = p.matrix.a + (c->m.a-p.matrix.a)*alpha; local.b = p.matrix.b + (c->m.b-p.matrix.b)*alpha;
        local.c = p.matrix.c + (c->m.c-p.matrix.c)*alpha; local.d = p.matrix.d + (c->m.d-p.matrix.d)*alpha;
        local.x = p.matrix.x + (c->m.x-p.matrix.x)*alpha; local.y = p.matrix.y + (c->m.y-p.matrix.y)*alpha;
    }
    Matrix m=parent*local; auto color=tint*c->color;
    if (!write && color.mult[3]<=0 && color.add[3]<=0) return;
    if (auto it=art.find(c->id);it!=art.end()) {
        auto const& poses=it->second;
        auto pose=poses.find(c->ratio);
        paint((pose==poses.end()?poses.begin():pose)->second,m,color,mask,write);
        return;
    }
    auto const& sym=symbols[c->id];
    if (!sym.field.empty()) {
        auto text=get(game,c->id==1751?"combo_count":sym.field).str();
        auto const& digits=art.at(c->id==1751?6751:6616);
        auto box=sym.bounds;
        double x=(box.x+box.r)/2;
        for (char k:text) if (k>='0' && k<='9') x-=digits.at(k-'0').w/2;
        for (char k:text) if (k>='0' && k<='9') {
            auto const& glyph=digits.at(k-'0');
            Matrix offset; offset.x=x; offset.y=box.y+2;
            paint(glyph,m*offset,color,mask,write); x+=glyph.w;
        }
    }
    Mask layer;
    int until=0;
    for (auto [depth,child]:c->children) {
        if (child->mask) {
            if (child->children.empty() && !art.contains(child->id)) continue;
            layer.assign(size_t(renderWidth)*renderHeight,0);
            visit(child,m,color,mask,&layer,alpha); until=child->mask;
        } else visit(child,m,color,(!layer.empty() && depth<=until)?&layer:mask,write,alpha);
    }
}
void buildMips(Picture& p) {
    for (;;) {
        auto const& src=p.mips.back();
        if (src.w<=1 && src.h<=1) break;
        Mip next;
        next.w=std::max(1,(src.w+1)/2);
        next.h=std::max(1,(src.h+1)/2);
        next.px.resize(size_t(next.w)*next.h);
        for (int y=0;y<next.h;++y) {
            int y0=y*2, y1=std::min(y0+1,src.h-1);
            auto const* r0=src.px.data()+size_t(y0)*src.w;
            auto const* r1=src.px.data()+size_t(y1)*src.w;
            auto* d=next.px.data()+size_t(y)*next.w;
            for (int x=0;x<next.w;++x) {
                int x0=x*2, x1=std::min(x0+1,src.w-1);
                uint32_t a=r0[x0], b=r0[x1], c=r1[x0], e=r1[x1];
                uint32_t out=0;
                for (int sh=0;sh<32;sh+=8) {
                    uint32_t sum=((a>>sh)&255)+((b>>sh)&255)+((c>>sh)&255)+((e>>sh)&255);
                    out|=((sum+2)>>2)<<sh;
                }
                d[x]=out;
            }
        }
        p.mips.push_back(std::move(next));
    }
}
}
void loadArt(std::filesystem::path const& path) {
    std::ifstream in(path,std::ios::binary);
    if (!in) throw std::runtime_error("Missing art");
    struct Header { int id,ratio; float x,y,w,h,scale; uint32_t bytes; } h;
    static_assert(sizeof(h)==32);
    std::vector<uint8_t> buf;
    while (in.read(reinterpret_cast<char*>(&h),sizeof h)) {
        buf.resize(h.bytes);
        if (!in.read(reinterpret_cast<char*>(buf.data()),h.bytes)) throw std::runtime_error("Truncated art");
        auto& p=art[h.id][h.ratio];
        p.x=h.x;p.y=h.y;p.w=h.w;p.h=h.h;p.scale=h.scale;
        if (h.id<int(symbols.size())) symbols[h.id].bounds={p.x,p.y,p.x+p.w,p.y+p.h};
        xx::STBImage im;
        im.Fill(buf.data(),buf.size());
        if (!im.buf || im.comp!=4) throw std::runtime_error("Bad image "+std::to_string(h.id));
        p.mips.resize(1);
        p.mips[0].w=im.w; p.mips[0].h=im.h;
        p.mips[0].px.resize(size_t(im.w)*im.h);
        auto* dst=p.mips[0].px.data();
        for (int i=0;i<im.len;i+=4) {
            auto* px=reinterpret_cast<uint8_t*>(dst+i/4);
            auto a=im.buf[i+3];
            px[0]=(im.buf[i]*a+127)/255;
            px[1]=(im.buf[i+1]*a+127)/255;
            px[2]=(im.buf[i+2]*a+127)/255;
            px[3]=a;
        }
        buildMips(p);
    }
}
void render(float alpha) {
    auto fillRows=[](int ya,int yb) {
        for (int y=ya;y<yb;++y) std::fill_n(pixels[y],renderWidth,0xffcccccc);
    };
    {
        enki::TaskSet task(uint32_t(renderHeight),[&](enki::TaskSetPartition range,uint32_t) {
            fillRows(int(range.start),int(range.end));
        });
        task.m_MinRange=32;
        auto& sched=scheduler();
        sched.AddTaskSetToPipe(&task);
        sched.WaitforTask(&task);
    }
    visit(root.obj,{},{},nullptr,nullptr,std::clamp(alpha,0.f,1.f));
}
void render() { render(1.f); }
}
