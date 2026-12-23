#include "movie.h"
#include "xx_stbimage.h"
#include <fstream>

namespace hit {
uint32_t pixels[480][640];
namespace {
struct Picture {
    float x,y,w,h,scale;
    xx::STBImage image;
};
std::unordered_map<int,std::map<int,Picture>> art;
using Mask=std::vector<uint8_t>;

// Interpolate premultiplied samples to avoid dark outlines around the baked paths.
uint32_t lerp(uint32_t a,uint32_t b,unsigned t) {
    constexpr unsigned rb=0x00ff00ff;
    auto lo=((a&rb)*(256-t)+(b&rb)*t)>>8;
    auto hi=((a>>8&rb)*(256-t)+(b>>8&rb)*t);
    return (lo&rb)|(hi&~rb);
}
uint32_t sample(xx::STBImage const& im,double u,double v) {
    auto px=reinterpret_cast<uint32_t const*>(im.buf);
    if (lowQuality) return px[int(v)*im.w+int(u)];
    u=std::max(0.,u-.5); v=std::max(0.,v-.5);
    int x=int(u),y=int(v),x1=std::min(x+1,im.w-1),y1=std::min(y+1,im.h-1);
    auto row=px+y*im.w, next=px+y1*im.w;
    unsigned a=unsigned((u-x)*256);
    return lerp(lerp(row[x],row[x1],a),lerp(next[x],next[x1],a),unsigned((v-y)*256));
}
void paint(Picture const& p,Matrix m,Color const& color,Mask const* mask,Mask* write) {
    double det=m.a*m.d-m.b*m.c;
    if (std::abs(det)<1e-10) return;
    m.x+=m.a*p.x+m.c*p.y; m.y+=m.b*p.x+m.d*p.y;
    auto x1=m.a*p.w,x2=m.c*p.h,y1=m.b*p.w,y2=m.d*p.h;
    auto clip=[](double a,int max){return int(std::clamp(a,0.,double(max)));};
    int l=clip(m.x+std::min(0.,x1)+std::min(0.,x2),640);
    int r=clip(std::ceil(m.x+std::max(0.,x1)+std::max(0.,x2)),640);
    int t=clip(m.y+std::min(0.,y1)+std::min(0.,y2),480);
    int b=clip(std::ceil(m.y+std::max(0.,y1)+std::max(0.,y2)),480);
    if (l>=r || t>=b) return;
    double du=m.d*p.scale/det,dv=-m.b*p.scale/det;
    auto const& im=p.image;
    bool plain=true;
    for (int i=0;i<4;++i) plain&=color.mult[i]==1 && !color.add[i];
    for (int y=t;y<b;++y) {
        double u=(l+.5-m.x)*du-(y+.5-m.y)*m.c*p.scale/det;
        double v=(l+.5-m.x)*dv+(y+.5-m.y)*m.a*p.scale/det;
        for (int x=l;x<r;++x,u+=du,v+=dv) {
            if (u<0 || v<0 || u>=im.w || v>=im.h || (mask && !(*mask)[640*y+x])) continue;
            auto src=sample(im,u,v); unsigned a=src>>24;
            if (!a) continue;
            if (write) { (*write)[640*y+x]=1; continue; }
            auto& dst=pixels[y][x];
            if (plain && a==255) { dst=src; continue; }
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
            auto back=lerp(dst,0,a+(a>>7));
            dst=(src+(back&0xffffff))|0xff000000;
        }
    }
}
void visit(Clip* c,Matrix const& parent,Color const& tint,Mask const* mask,Mask* write) {
    Matrix m=parent*c->m; auto color=tint*c->color;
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
            layer.assign(640*480,0);
            visit(child,m,color,mask,&layer); until=child->mask;
        } else visit(child,m,color,(!layer.empty() && depth<=until)?&layer:mask,write);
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
        auto& im=p.image; im.Fill(buf.data(),buf.size());
        if (!im.buf || im.comp!=4) throw std::runtime_error("Bad image "+std::to_string(h.id));
        for (int i=0;i<im.len;i+=4) for (int j=i;j<i+3;++j) im.buf[j]=(im.buf[j]*im.buf[i+3]+127)/255;
    }
}
void render() {
    for (auto& row:pixels) std::fill_n(row,640,0xffcccccc);
    visit(root.obj,{},{},nullptr,nullptr);
}
}
