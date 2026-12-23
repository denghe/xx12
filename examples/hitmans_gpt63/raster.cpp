#include "movie.h"
#include "gpu.h"
#include "xx_stbimage.h"
#include <TaskScheduler.h>
#include <algorithm>
#include <atomic>
#include <fstream>
#include <immintrin.h>

namespace hit {
uint32_t pixels[renderHeight][renderWidth];
namespace {
struct Mip {
    int w{},h{},stride{};
    std::vector<uint32_t> px;
};
struct Picture {
    float x,y,w,h,scale;
    int gpuIndex{-1};
    std::vector<Mip> mips;
};
std::unordered_map<int,std::map<int,Picture>> art;
std::vector<Picture*> gpuPictures;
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
// Per-channel tint lookup tables. Keeps the per-pixel colour transform free of
// divisions while matching the original SWF channel matrix math.
struct Tinter {
    bool plain{};
    float mult[4]{1,1,1,1},add[4]{};
    float invA[256]{};
    unsigned alphaOut[256]{};
    void init(Color const& c) {
        plain=true;
        for (int i=0;i<4;++i) {
            mult[i]=c.mult[i]; add[i]=c.add[i];
            plain&=c.mult[i]==1 && c.add[i]==0;
        }
        if (plain) return;
        for (int a=0;a<256;++a) {
            invA[a]=a?255.f/float(a):0.f;
            alphaOut[a]=unsigned(std::clamp(float(a)*mult[3]+add[3],0.f,255.f));
        }
    }
    inline uint32_t apply(uint32_t src) const {
        unsigned a=src>>24;
        if (!a) return 0;
        float inv=invA[a];
        unsigned alpha=alphaOut[a];
        auto ch=[&](int shift,int idx) {
            unsigned v0=unsigned(std::clamp(float((src>>shift)&255)*inv*mult[idx]+add[idx],0.f,255.f));
            return v0*alpha/255;
        };
        unsigned r=ch(0,0),g=ch(8,1),b=ch(16,2);
        return r|(g<<8)|(b<<16)|(alpha<<24);
    }
};
inline void blendOver(uint32_t& d,uint32_t src) {
    unsigned a=src>>24;
    auto back=lerp(d,0,a+(a>>7));
    d=(src+(back&0xffffff))|0xff000000;
}
#if defined(__AVX2__)
inline __m256i avxLerp(__m256i a,__m256i b,__m256i t) {
    const __m256i rb=_mm256_set1_epi32(0x00ff00ff);
    const __m256i full=_mm256_set1_epi32(256);
    __m256i w=_mm256_sub_epi32(full,t);
    __m256i lo=_mm256_add_epi32(_mm256_mullo_epi32(_mm256_and_si256(a,rb),w),
                                 _mm256_mullo_epi32(_mm256_and_si256(b,rb),t));
    lo=_mm256_and_si256(_mm256_srli_epi32(lo,8),rb);
    __m256i ahi=_mm256_and_si256(_mm256_srli_epi32(a,8),rb);
    __m256i bhi=_mm256_and_si256(_mm256_srli_epi32(b,8),rb);
    __m256i hi=_mm256_add_epi32(_mm256_mullo_epi32(ahi,w),_mm256_mullo_epi32(bhi,t));
    hi=_mm256_andnot_si256(rb,hi);
    return _mm256_or_si256(lo,hi);
}
inline void avxBlend(uint32_t* dst,__m256i src) {
    const __m256i rb=_mm256_set1_epi32(0x00ff00ff);
    __m256i d=_mm256_loadu_si256(reinterpret_cast<__m256i const*>(dst));
    __m256i a=_mm256_srli_epi32(src,24);
    __m256i t=_mm256_add_epi32(a,_mm256_srli_epi32(a,7));
    __m256i w=_mm256_sub_epi32(_mm256_set1_epi32(256),t);
    __m256i dlo=_mm256_srli_epi32(_mm256_mullo_epi32(_mm256_and_si256(d,rb),w),8);
    dlo=_mm256_and_si256(dlo,rb);
    __m256i dhi=_mm256_mullo_epi32(_mm256_and_si256(_mm256_srli_epi32(d,8),rb),w);
    dhi=_mm256_andnot_si256(rb,dhi);
    __m256i back=_mm256_or_si256(dlo,dhi);
    __m256i out=_mm256_or_si256(
        _mm256_add_epi32(src,_mm256_and_si256(back,_mm256_set1_epi32(0x00ffffff))),
        _mm256_set1_epi32(0xff000000));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst),out);
}
inline __m256i avxTint(__m256i src,Color const& color) {
    const __m256i zero=_mm256_setzero_si256();
    const __m256i m255=_mm256_set1_epi32(255);
    const __m256i one=_mm256_set1_epi32(1);
    __m256i a=_mm256_and_si256(_mm256_srli_epi32(src,24),m255);
    __m256i nz=_mm256_cmpgt_epi32(a,zero);
    __m256 af=_mm256_cvtepi32_ps(a);
    const __m256 zeroF=_mm256_setzero_ps(), maxF=_mm256_set1_ps(255.f);
    __m256i alpha=_mm256_cvttps_epi32(_mm256_min_ps(_mm256_max_ps(
        _mm256_add_ps(_mm256_mul_ps(af,_mm256_set1_ps(color.mult[3])),_mm256_set1_ps(color.add[3])),
        zeroF),maxF));
    alpha=_mm256_and_si256(alpha,nz);
    __m256i safeA=_mm256_max_epi32(a,one);
    __m256 inv=_mm256_div_ps(_mm256_set1_ps(255.f),_mm256_cvtepi32_ps(safeA));
    inv=_mm256_and_ps(inv,_mm256_castsi256_ps(nz));
    auto chan=[&](int shift,int idx) {
        __m256i c=_mm256_and_si256(_mm256_srli_epi32(src,shift),m255);
        __m256 vf=_mm256_add_ps(_mm256_mul_ps(_mm256_mul_ps(_mm256_cvtepi32_ps(c),inv),
                                                _mm256_set1_ps(color.mult[idx])),
                                 _mm256_set1_ps(color.add[idx]));
        __m256i v0=_mm256_cvttps_epi32(_mm256_min_ps(_mm256_max_ps(vf,zeroF),maxF));
        __m256i p=_mm256_mullo_epi32(v0,alpha);
        return _mm256_srli_epi32(_mm256_add_epi32(_mm256_add_epi32(p,one),_mm256_srli_epi32(p,8)),8);
    };
    __m256i r=chan(0,0),g=chan(8,1),b=chan(16,2);
    return _mm256_or_si256(_mm256_or_si256(r,_mm256_slli_epi32(g,8)),
                           _mm256_or_si256(_mm256_slli_epi32(b,16),_mm256_slli_epi32(alpha,24)));
}
#endif
inline int64_t ceilDivPos(int64_t n,int64_t d) {
    return n>=0?(n+d-1)/d:n/d;
}
// Restrict [0,n) to the indices whose sampled coordinate stays inside [0,upper).
inline void clipLinear(int64_t a,int64_t step,int64_t n,int64_t upper,int64_t& lo,int64_t& hi) {
    if (n<=0) { lo=hi=0; return; }
    if (step==0) {
        if (a>=0 && a<upper) { lo=0; hi=n; } else lo=hi=0;
        return;
    }
    if (step<0) {
        // Reverse the sequence so the step is positive.
        int64_t a2=a+(n-1)*step,s=-step,jlo=0,jhi=n;
        clipLinear(a2,s,n,upper,jlo,jhi);
        lo=n-jhi; hi=n-jlo;
        return;
    }
    lo=std::max<int64_t>(0,ceilDivPos(-a,step));
    hi=std::min<int64_t>(n,ceilDivPos(upper-a,step));
    if (hi<lo) hi=lo;
}
void paint(Picture const& p,Matrix m,Color const& color,Mask const* mask,Mask* write) {
    constexpr double s=renderPixelsPerUnit;
    m.x=(m.x+viewportMarginX)*s; m.y*=s;
    m.a*=s; m.b*=s; m.c*=s; m.d*=s;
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
        double lv=std::log2(std::max(ratio,1.0));
        level=std::min(int(std::floor(lv+.5)),int(mips.size())-1);
    }
    auto const& mip=mips[level];
    int iw=mip.w, ih=mip.h;
    auto const* img=mip.px.data();
    int stride=mip.stride;
    // Texture coordinates below are expressed in full-resolution texels, so
    // scale them into the selected mip level (odd mip sizes use exact ratio).
    double mipScaleX=double(iw)/double(mips[0].w);
    double mipScaleY=double(ih)/double(mips[0].h);
    double du=m.d*p.scale/det*mipScaleX,dv=-m.b*p.scale/det*mipScaleY;
    double urow=-m.c*p.scale/det*mipScaleX,vrow=m.a*p.scale/det*mipScaleY;
    Tinter tint;
    tint.init(color);
    bool plain=tint.plain;
    bool canFast=!write && !mask && !lowQuality;
    // When b == 0 the v coordinate is constant along each output row, so the
    // vertical mip blend can be precomputed once per row even with horizontal
    // shear (c != 0).
    bool axisAligned=canFast && m.b==0 && std::abs(du)<16 && std::abs(vrow)<16 && std::abs(urow)<16;
    bool affineVec=canFast && !axisAligned && std::abs(du)<1000 && std::abs(dv)<1000 &&
        std::abs(urow)<1000 && std::abs(vrow)<1000;
    bool fullInside=false;
    if (canFast && !axisAligned && !affineVec) {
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
        if (axisAligned) {
            // Row-constant v: pre-blending each source row vertically turns the
            // inner loop into a single horizontal lerp with no bounds checks.
            int64_t upperU=int64_t(iw)<<16, upperV=int64_t(ih)<<16;
            int32_t us32=int32_t(us);
            std::vector<uint32_t> vbuf(size_t(iw)+1);
            for (int y=ya;y<yb;++y) {
                double fy=y+.5-m.y;
                int64_t vf=std::llround((fy*vrow)*65536.0);
                if (vf<0 || vf>=upperV) continue;
                int64_t ufRow=std::llround((((l+.5-m.x)*du)+fy*urow)*65536.0);
                int64_t lo=0,hi=0;
                clipLinear(ufRow,us,r-l,upperU,lo,hi);
                int count=int(hi-lo);
                if (count<=0) continue;
                int xLo=l+int(lo);
                int32_t uStart=int32_t(ufRow+lo*us);
                int64_t pv=vf-32768;
                if (pv<0) pv=0;
                int iy=int(pv>>16), iy1=std::min(iy+1,ih-1);
                unsigned fv=unsigned((pv>>8)&255);
                auto const* r0=img+size_t(iy)*stride;
                auto const* r1=img+size_t(iy1)*stride;
                for (int tx=0;tx<iw;++tx) vbuf[tx]=lerp(r0[tx],r1[tx],fv);
                vbuf[iw]=vbuf[iw-1];
                auto const* vb=vbuf.data();
                auto* dst=pixels[y]+xLo;
                int i=0;
#if defined(__AVX2__)
                if (count>=8) {
                    const __m256i step=_mm256_set1_epi32(us32);
                    const __m256i lanes=_mm256_setr_epi32(0,1,2,3,4,5,6,7);
                    __m256i vu=_mm256_add_epi32(_mm256_set1_epi32(uStart),_mm256_mullo_epi32(step,lanes));
                    const __m256i step8=_mm256_set1_epi32(us32*8);
                    const __m256i bias=_mm256_set1_epi32(32768);
                    const __m256i m255=_mm256_set1_epi32(255);
                    const __m256i zero=_mm256_setzero_si256();
                    for (;i+8<=count;i+=8) {
                        __m256i pu=_mm256_max_epi32(_mm256_sub_epi32(vu,bias),zero);
                        __m256i ix=_mm256_srli_epi32(pu,16);
                        __m256i fu=_mm256_and_si256(_mm256_srli_epi32(pu,8),m255);
                        __m256i s0=_mm256_i32gather_epi32(reinterpret_cast<int const*>(vb),ix,4);
                        __m256i s1=_mm256_i32gather_epi32(reinterpret_cast<int const*>(vb+1),ix,4);
                        __m256i src=avxLerp(s0,s1,fu);
                        if (!plain) src=avxTint(src,color);
                        avxBlend(dst+i,src);
                        vu=_mm256_add_epi32(vu,step8);
                    }
                }
#endif
                int32_t u=uStart+int32_t(int64_t(i)*us32);
                if (plain) {
                    for (;i<count;++i,u+=us32) {
                        int32_t pu=u-32768;
                        if (pu<0) pu=0;
                        int ix=pu>>16;
                        unsigned fu=unsigned((pu>>8)&255);
                        uint32_t src=lerp(vb[ix],vb[ix+1],fu);
                        if (!(src>>24)) continue;
                        blendOver(dst[i],src);
                    }
                } else {
                    for (;i<count;++i,u+=us32) {
                        int32_t pu=u-32768;
                        if (pu<0) pu=0;
                        int ix=pu>>16;
                        unsigned fu=unsigned((pu>>8)&255);
                        uint32_t src=tint.apply(lerp(vb[ix],vb[ix+1],fu));
                        if (!(src>>24)) continue;
                        blendOver(dst[i],src);
                    }
                }
            }
            return;
        }
        if (affineVec) {
            int64_t upperU=int64_t(iw)<<16, upperV=int64_t(ih)<<16;
            int32_t us32=int32_t(us), vs32=int32_t(vs);
            for (int y=ya;y<yb;++y) {
                double fy=y+.5-m.y;
                double u=(l+.5-m.x)*du+fy*urow;
                double v=(l+.5-m.x)*dv+fy*vrow;
                int64_t ufRow=int64_t(std::llround(u*65536.0));
                int64_t vfRow=int64_t(std::llround(v*65536.0));
                int64_t ulo=0,uhi=0,vlo=0,vhi=0;
                clipLinear(ufRow,us,r-l,upperU,ulo,uhi);
                clipLinear(vfRow,vs,r-l,upperV,vlo,vhi);
                int64_t lo=std::max(ulo,vlo),hi=std::min(uhi,vhi);
                int count=int(hi-lo);
                if (count<=0) continue;
                int xLo=l+int(lo);
                int32_t uStart=int32_t(ufRow+lo*us);
                int32_t vStart=int32_t(vfRow+lo*vs);
                auto* dst=pixels[y]+xLo;
                int i=0;
#if defined(__AVX2__)
                if (count>=8) {
                    const __m256i duVec=_mm256_set1_epi32(us32);
                    const __m256i dvVec=_mm256_set1_epi32(vs32);
                    const __m256i lanes=_mm256_setr_epi32(0,1,2,3,4,5,6,7);
                    __m256i vu=_mm256_add_epi32(_mm256_set1_epi32(uStart),_mm256_mullo_epi32(duVec,lanes));
                    __m256i vv=_mm256_add_epi32(_mm256_set1_epi32(vStart),_mm256_mullo_epi32(dvVec,lanes));
                    const __m256i du8=_mm256_set1_epi32(us32*8);
                    const __m256i dv8=_mm256_set1_epi32(vs32*8);
                    const __m256i bias=_mm256_set1_epi32(32768);
                    const __m256i m255=_mm256_set1_epi32(255);
                    const __m256i zero=_mm256_setzero_si256();
                    const __m256i strideVec=_mm256_set1_epi32(stride);
                    for (;i+8<=count;i+=8) {
                        __m256i pu=_mm256_max_epi32(_mm256_sub_epi32(vu,bias),zero);
                        __m256i pv=_mm256_max_epi32(_mm256_sub_epi32(vv,bias),zero);
                        __m256i ix=_mm256_srli_epi32(pu,16);
                        __m256i iy=_mm256_srli_epi32(pv,16);
                        __m256i fu=_mm256_and_si256(_mm256_srli_epi32(pu,8),m255);
                        __m256i fv=_mm256_and_si256(_mm256_srli_epi32(pv,8),m255);
                        __m256i idx=_mm256_add_epi32(_mm256_mullo_epi32(iy,strideVec),ix);
                        __m256i s00=_mm256_i32gather_epi32(reinterpret_cast<int const*>(img),idx,4);
                        __m256i s01=_mm256_i32gather_epi32(reinterpret_cast<int const*>(img+1),idx,4);
                        __m256i s10=_mm256_i32gather_epi32(reinterpret_cast<int const*>(img+stride),idx,4);
                        __m256i s11=_mm256_i32gather_epi32(reinterpret_cast<int const*>(img+stride+1),idx,4);
                        __m256i top=avxLerp(s00,s01,fu);
                        __m256i bot=avxLerp(s10,s11,fu);
                        __m256i src=avxLerp(top,bot,fv);
                        if (!plain) src=avxTint(src,color);
                        avxBlend(dst+i,src);
                        vu=_mm256_add_epi32(vu,du8);
                        vv=_mm256_add_epi32(vv,dv8);
                    }
                }
#endif
                int32_t uc=uStart+int32_t(int64_t(i)*us32);
                int32_t vc=vStart+int32_t(int64_t(i)*vs32);
                for (;i<count;++i,uc+=us32,vc+=vs32) {
                    int32_t pu=uc-32768;
                    if (pu<0) pu=0;
                    int32_t pv=vc-32768;
                    if (pv<0) pv=0;
                    int ix=pu>>16, iy=pv>>16;
                    unsigned fu=unsigned((pu>>8)&255), fv=unsigned((pv>>8)&255);
                    auto const* r0=img+size_t(iy)*stride;
                    uint32_t src=lerp(lerp(r0[ix],r0[ix+1],fu),lerp(r0[stride+ix],r0[stride+ix+1],fu),fv);
                    if (!plain) src=tint.apply(src);
                    if (!(src>>24)) continue;
                    blendOver(dst[i],src);
                }
            }
            return;
        }
        for (int y=ya;y<yb;++y) {
            double fy=y+.5-m.y;
            double u=(l+.5-m.x)*du+fy*urow;
            double v=(l+.5-m.x)*dv+fy*vrow;
            int64_t uf=int64_t(std::llround(u*65536.0));
            int64_t vf=int64_t(std::llround(v*65536.0));
            auto* dst=pixels[y];
            if (fullInside) {
                if (plain) {
                    for (int x=l;x<r;++x,uf+=us,vf+=vs) {
                        int64_t pu=uf-32768, pv=vf-32768;
                        if (pu<0) pu=0;
                        if (pv<0) pv=0;
                        int ix=int(pu>>16), iy=int(pv>>16);
                        int ix1=std::min(ix+1,iw-1), iy1=std::min(iy+1,ih-1);
                        auto row=img+size_t(iy)*stride, next=img+size_t(iy1)*stride;
                        unsigned fu=unsigned((pu>>8)&255), fv=unsigned((pv>>8)&255);
                        auto src=lerp(lerp(row[ix],row[ix1],fu),lerp(next[ix],next[ix1],fu),fv);
                        if (!(src>>24)) continue;
                        blendOver(dst[x],src);
                    }
                } else {
                    for (int x=l;x<r;++x,uf+=us,vf+=vs) {
                        int64_t pu=uf-32768, pv=vf-32768;
                        if (pu<0) pu=0;
                        if (pv<0) pv=0;
                        int ix=int(pu>>16), iy=int(pv>>16);
                        int ix1=std::min(ix+1,iw-1), iy1=std::min(iy+1,ih-1);
                        auto row=img+size_t(iy)*stride, next=img+size_t(iy1)*stride;
                        unsigned fu=unsigned((pu>>8)&255), fv=unsigned((pv>>8)&255);
                        auto src=lerp(lerp(row[ix],row[ix1],fu),lerp(next[ix],next[ix1],fu),fv);
                        src=tint.apply(src);
                        if (!(src>>24)) continue;
                        blendOver(dst[x],src);
                    }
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
                    src=img[size_t(vf>>16)*stride+(uf>>16)];
                } else {
                    int64_t pu=uf-32768, pv=vf-32768;
                    if (pu<0) pu=0;
                    if (pv<0) pv=0;
                    int ix=int(pu>>16), iy=int(pv>>16);
                    int ix1=std::min(ix+1,iw-1), iy1=std::min(iy+1,ih-1);
                    auto row=img+size_t(iy)*stride, next=img+size_t(iy1)*stride;
                    unsigned fu=unsigned((pu>>8)&255), fv=unsigned((pv>>8)&255);
                    src=lerp(lerp(row[ix],row[ix1],fu),lerp(next[ix],next[ix1],fu),fv);
                }
                unsigned a=src>>24;
                if (!a) continue;
                if (wrow) { wrow[x]=1; continue; }
                if (!plain) src=tint.apply(src);
                if (!(src>>24)) continue;
                blendOver(dst[x],src);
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
void visit(Clip* c,Matrix const& parent,Color const& tint,Mask const* mask,Mask* write,float alpha);
void drawContent(Clip* c,Matrix const& m,Color const& color,Mask const* mask,Mask* write,float alpha) {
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
    bool rootChild=c->parent==root.obj;
    if (rootChild) {
        // Widescreen layout: pin edge HUD groups to the new viewport edges and
        // widen the screen-filling fade rectangles to cover the side margins.
        switch (c->id) {
        case 1842: case 1752: local.x-=viewportMarginX; break;
        case 1841: case 1857: local.x+=viewportMarginX; break;
        case 1859: case 1862: local.a*=1.2; local.c*=1.2; break;
        }
    }
    Matrix m=parent*local; auto color=tint*c->color;
    if (!write && color.mult[3]<=0 && color.add[3]<=0) return;
    if (rootChild && c->id==1400) {
        // World backdrop extends to the right of the original stage only.
        // Mirror it behind the left margin so gaps show the same backdrop.
        Matrix mirrored{-m.a,-m.b,m.c,m.d,-m.x+.5,m.y};
        drawContent(c,mirrored,color,mask,write,alpha);
    }
    drawContent(c,m,color,mask,write,alpha);
}
// ---- GPU scene traversal -------------------------------------------------
void emitGpuPicture(GpuFrame& f,Picture const& p,Matrix const& m,Color const& color,int target,int sampleMask) {
    if (p.gpuIndex<0) return;
    double ax=m.a*p.x+m.c*p.y+m.x, ay=m.b*p.x+m.d*p.y+m.y;
    double bx=m.a*(p.x+p.w)+m.c*p.y+m.x, by=m.b*(p.x+p.w)+m.d*p.y+m.y;
    double cx=m.a*p.x+m.c*(p.y+p.h)+m.x, cy=m.b*p.x+m.d*(p.y+p.h)+m.y;
    if (f.passes.empty() || f.passes.back().writeTarget!=target || f.passes.back().sampleMask!=sampleMask) {
        GpuPass pass;
        pass.writeTarget=target;
        pass.sampleMask=sampleMask;
        f.passes.push_back(std::move(pass));
    }
    GpuDraw d;
    d.texture=p.gpuIndex;
    d.x0=float(ax); d.y0=float(ay);
    d.x1=float(bx); d.y1=float(by);
    d.x2=float(cx); d.y2=float(cy);
    d.color=color;
    f.passes.back().draws.push_back(d);
}
void visitGpu(GpuFrame& f,Clip* c,Matrix const& parent,Color const& tint,int target,int sampleMask,float alpha);
void drawContentGpu(GpuFrame& f,Clip* c,Matrix const& m,Color const& color,int target,int sampleMask,float alpha) {
    if (auto it=art.find(c->id);it!=art.end()) {
        auto const& poses=it->second;
        auto pose=poses.find(c->ratio);
        emitGpuPicture(f,(pose==poses.end()?poses.begin():pose)->second,m,color,target,sampleMask);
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
            emitGpuPicture(f,glyph,m*offset,color,target,sampleMask);
            x+=glyph.w;
        }
    }
    int activeMask=-1;
    int until=0;
    bool hasMask=false;
    for (auto [depth,child]:c->children) {
        if (child->mask) {
            if (child->children.empty() && !art.contains(child->id)) continue;
            int maskTarget=f.maskCount++;
            visitGpu(f,child,m,color,maskTarget,sampleMask,alpha);
            activeMask=maskTarget;
            until=child->mask;
            hasMask=true;
        } else {
            int childMask=(hasMask && depth<=until)?activeMask:sampleMask;
            visitGpu(f,child,m,color,target,childMask,alpha);
        }
    }
}
void visitGpu(GpuFrame& f,Clip* c,Matrix const& parent,Color const& tint,int target,int sampleMask,float alpha) {
    auto m0 = previousStates.find(c);
    Matrix local = c->m;
    bool stable = m0 != previousStates.end();
    if (stable) {
        auto const& p = m0->second;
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
    bool rootChild=c->parent==root.obj;
    if (rootChild) {
        switch (c->id) {
        case 1842: case 1752: local.x-=viewportMarginX; break;
        case 1841: case 1857: local.x+=viewportMarginX; break;
        case 1859: case 1862: local.a*=1.2; local.c*=1.2; break;
        }
    }
    Matrix m=parent*local; auto color=tint*c->color;
    if (target<0 && color.mult[3]<=0 && color.add[3]<=0) return;
    if (rootChild && c->id==1400) {
        Matrix mirrored{-m.a,-m.b,m.c,m.d,-m.x+.5,m.y};
        drawContentGpu(f,c,mirrored,color,target,sampleMask,alpha);
    }
    drawContentGpu(f,c,m,color,target,sampleMask,alpha);
}
void buildMips(Picture& p) {
    for (;;) {
        auto const& src=p.mips.back();
        if (src.w<=1 && src.h<=1) break;
        Mip next;
        next.w=std::max(1,(src.w+1)/2);
        next.h=std::max(1,(src.h+1)/2);
        next.stride=next.w+1;
        next.px.resize(size_t(next.stride)*(next.h+1));
        for (int y=0;y<next.h;++y) {
            int y0=y*2, y1=std::min(y0+1,src.h-1);
            auto const* r0=src.px.data()+size_t(y0)*src.stride;
            auto const* r1=src.px.data()+size_t(y1)*src.stride;
            auto* d=next.px.data()+size_t(y)*next.stride;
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
            d[next.w]=d[next.w-1];
        }
        std::copy_n(next.px.data()+size_t(next.h-1)*next.stride,next.stride,
                    next.px.data()+size_t(next.h)*next.stride);
        p.mips.push_back(std::move(next));
    }
}
}
void collectGpuFrame(float alpha,GpuFrame& out) {
    out.passes.clear();
    out.maskCount=0;
    out.edgeFill=!root.obj || root.obj->frame!=3;
    if (root.obj) visitGpu(out,root.obj,{},Color{},-1,-1,std::clamp(alpha,0.f,1.f));
}
void parallelFor(int count, std::function<void(int)> const& fn) {
    if (count<=0) return;
    enki::TaskSet task(uint32_t(count),[&](enki::TaskSetPartition range,uint32_t) {
        for (uint32_t i=range.start;i<range.end;++i) fn(int(i));
    });
    task.m_MinRange=1;
    auto& sched=scheduler();
    sched.AddTaskSetToPipe(&task);
    sched.WaitforTask(&task);
}
int gpuPictureCount() { return int(gpuPictures.size()); }
bool gpuPictureBase(int index,GpuBaseImage& out) {
    if (index<0 || index>=int(gpuPictures.size())) return false;
    auto* p=gpuPictures[index];
    if (!p || p->mips.empty()) return false;
    auto& base=p->mips[0];
    out.w=base.w; out.h=base.h; out.stride=base.stride; out.px=base.px.data();
    return out.px!=nullptr;
}
void releaseCpuArtData() {
    for (auto* p:gpuPictures) for (auto& m:p->mips) std::vector<uint32_t>().swap(m.px);
}
void loadArt(std::filesystem::path const& path, bool buildCpuMips) {
    struct Header { int id,ratio; float x,y,w,h,scale; uint32_t bytes; };
    static_assert(sizeof(Header)==32);
    struct Record {
        Header h;
        std::vector<uint8_t> bytes;
    };
    std::vector<Record> records;
    {
        std::ifstream in(path,std::ios::binary);
        if (!in) throw std::runtime_error("Missing art");
        Record rec;
        while (in.read(reinterpret_cast<char*>(&rec.h),sizeof rec.h)) {
            rec.bytes.resize(rec.h.bytes);
            if (!in.read(reinterpret_cast<char*>(rec.bytes.data()),rec.h.bytes))
                throw std::runtime_error("Truncated art");
            records.push_back(std::move(rec));
            rec.h = {};
        }
    }
    std::unordered_map<uint64_t,int> lastRecord;
    lastRecord.reserve(records.size());
    for (int i=0;i<int(records.size());++i) {
        auto const& h=records[i].h;
        auto& p=art[h.id][h.ratio];
        if (p.gpuIndex<0) {
            p.gpuIndex=int(gpuPictures.size());
            gpuPictures.push_back(&p);
        }
        p.x=h.x;p.y=h.y;p.w=h.w;p.h=h.h;p.scale=h.scale;
        if (h.id<int(symbols.size())) symbols[h.id].bounds={p.x,p.y,p.x+p.w,p.y+p.h};
        lastRecord[(uint64_t(uint32_t(h.id))<<32)|uint32_t(h.ratio)]=i;
    }
    struct Job {
        Picture* pic;
        int id, record;
    };
    std::vector<Job> jobs;
    jobs.reserve(lastRecord.size());
    for (auto const& [key,i]:lastRecord) {
        auto const& h=records[i].h;
        jobs.push_back({&art[h.id][h.ratio],h.id,i});
    }
    // Decode larger images first so worker threads stay balanced.
    std::sort(jobs.begin(),jobs.end(),[&](Job const& a,Job const& b) {
        return records[a.record].bytes.size()>records[b.record].bytes.size();
    });
    std::atomic<int> failed{-1};
    parallelFor(int(jobs.size()),[&](int jobIndex) {
        auto const& job=jobs[jobIndex];
        auto& p=*job.pic;
        auto const& rec=records[job.record];
        try {
            xx::STBImage im;
            im.Fill(rec.bytes.data(),rec.bytes.size());
            if (!im.buf || im.comp!=4) {
                int expected=-1;
                failed.compare_exchange_strong(expected,job.id);
                return;
            }
            p.mips.clear();
            p.mips.resize(1);
            auto& base=p.mips[0];
            base.w=im.w; base.h=im.h; base.stride=im.w+1;
            base.px.resize(size_t(base.stride)*(im.h+1));
            for (int y=0;y<im.h;++y) {
                auto* dst=base.px.data()+size_t(y)*base.stride;
                auto const* src=im.buf+size_t(y)*im.w*4;
                for (int x=0;x<im.w;++x) {
                    auto* px=reinterpret_cast<uint8_t*>(dst+x);
                    auto const* s=src+size_t(x)*4;
                    auto a=s[3];
                    px[0]=(s[0]*a+127)/255;
                    px[1]=(s[1]*a+127)/255;
                    px[2]=(s[2]*a+127)/255;
                    px[3]=a;
                }
                dst[im.w]=dst[im.w-1];
            }
            std::copy_n(base.px.data()+size_t(im.h-1)*base.stride,base.stride,
                        base.px.data()+size_t(im.h)*base.stride);
            if (buildCpuMips) buildMips(p);
        } catch (...) {
            int expected=-1;
            failed.compare_exchange_strong(expected,-2);
        }
    });
    if (failed.load()==-2) throw std::runtime_error("Art decode failed");
    if (int id=failed.load(); id>=0) throw std::runtime_error("Bad image "+std::to_string(id));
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
    if (!root.obj || root.obj->frame!=3) {
        // Menus, ads, credits and endings are composed for the 640-wide stage.
        // Keep them centered and extend their edge pixels into the side bands.
        constexpr int stageLeft=int(viewportMarginX*renderPixelsPerUnit+.5);
        constexpr int stageRight=stageLeft+int(logicalWidth*renderPixelsPerUnit+.5);
        for (int y=0;y<renderHeight;++y) {
            uint32_t left=pixels[y][stageLeft];
            uint32_t right=pixels[y][stageRight-1];
            std::fill_n(pixels[y],stageLeft,left);
            std::fill_n(pixels[y]+stageRight,renderWidth-stageRight,right);
        }
    }
}
void render() { render(1.f); }
}
