#include "grass.h"
#include "xx_framebuffer.h"
#include "xx_spine.h"
#include "grass.vs.h"
#include "grass.ps.h"
#include "grass.depth.h"
#include <random>

namespace snake {

void Grass::Bake() {
    // Keep all six pages alive until the shared render target has been flushed.
    struct Source {
        xx::Texture image;
        std::unique_ptr<spine::Atlas> page;
        std::unique_ptr<spine::SkeletonData> data;
        spine::Animation* idle{};
    } sources[species];
    int columns{};
    for (int i = 0; i < species; ++i) {
        auto& s = sources[i];
        auto resource = [i](int n) { return Resource(MAKEINTRESOURCEW(300+i*3+n)); };
        auto text = resource(0), binary = resource(1);
        s.image = xx::LoadTexture(resource(2),true);
        s.image.SetParm(xx::TextureFilter::Linear);
        s.page = std::make_unique<spine::Atlas>(reinterpret_cast<char const*>(text.buf),int(text.len),"",nullptr,false);
        if (s.page->getPages().size() != 1) throw std::runtime_error("Expected single-page plant atlas");
        s.page->getPages()[0]->setRendererObject(&s.image);
        spine::SkeletonBinary reader(s.page.get());
        s.data.reset(reader.readSkeletonData(binary.buf,int(binary.len)));
        if (!s.data) throw std::runtime_error("Invalid plant skeleton");
        s.idle = s.data->findAnimation("idle");
        if (!s.idle || s.idle->getDuration() <= 0) throw std::runtime_error("Missing plant idle clip");
        auto& r = rigs[i];
        r.duration = s.idle->getDuration();
        int count = int(std::ceil(r.duration*sampleRate)); // [0, duration), no repeated endpoint
        r.frames.resize(count);
        columns = std::max(columns,count);
    }
    atlas.Emplace()->Make({tile*columns,tile*species});
    xx::FrameBuffer{}.Init().DrawTo(atlas,xx::RGBA8_Zero,[&] {
        for (int i = 0; i < species; ++i) {
            auto& r = rigs[i];
            xx::SpinePlayer player(sources[i].data.get());
            auto& skeleton = player.skeleton;
            skeleton.updateWorldTransform();
            spine::Vector<float> scratch;
            skeleton.getBounds(r.x,r.y,r.w,r.h,scratch);
            if (r.w <= 0 || r.h <= 0) throw std::runtime_error("Empty plant");
            r.center = {r.x+r.w*.5f,-r.y-r.h*.5f};
            float zoom = fit/std::max(r.w,r.h);
            player.SetUsePremultipliedAlpha(true).SetScale({zoom,-zoom});
            xx::SpineToFrames(r.frames,player,*sources[i].idle,sampleRate,atlas,
                              {0,uint16_t(i*tile),tile,tile},-r.center*zoom);
            // All six idle clips keep root Y fixed, but flower_2 differs from its setup pose.
            r.root = (skeleton.getRootBone()->getWorldY()-skeleton.getY())/zoom;
        }
    });
    atlas->SetParm(xx::TextureFilter::Linear);
}

void Grass::Init(uint32_t seed) {
    Bake();
    // Resolve four samples per design pixel. The two passes share the same
    // instance buffer; a MAX pass keeps the frontmost root through overlaps.
    color.Make({cols*72,rows*72});
    depth.texture.Init(cols*72,rows*72,DXGI_FORMAT_R16_UNORM,true);
    depth.size = color.size;
    auto init = [&](xx::DXPipeline& pipeline, xx::DX12Bytecode ps) {
        pipeline.Init(grass_vs,ps,{xx::DX12Binding::SRV(0),xx::DX12Binding::Texture(1),xx::DX12Binding::Sampler(1)});
    };
    init(foliage,grass_ps);
    init(roots,grass_depth);
    instances.Init(20000*sizeof(Blade));
    lastPercent = -1;
    std::mt19937 rng(seed);
    auto unit = [&] { return float(rng() >> 8)/16777216.f; };
    int layers[32];
    for (int i = 0; i < 32; ++i) layers[i] = i < 28 ? i%4 : 4+i%2;
    std::shuffle(std::begin(layers),std::end(layers),rng);
    plants.clear();
    plants.reserve(20000);
    for (int i = 0; i < 20000; ++i) {
        int layer = layers[i%32];
        auto& r = rigs[layer];
        // Include a one-cell apron so clipped plants can grow into the board.
        int cell = rng()%((cols+2)*(rows+2));
        float jitter = .5f+.5f*unit();
        float size = 36*(.06f+.05f*unit())*jitter/std::max(r.w,r.h);
        float flip = unit() < .5f ? -1.f : 1.f;
        auto place = [&](int index, float span, int count) {
            return std::clamp(index*36-18+unit()*(72-span),0.f,count*36-span)-36;
        };
        float x = place(cell%(cols+2),r.w*size,cols+2);
        float y = place(cell/(cols+2),r.h*size,rows+2);
        xx::XY base{x+(flip < 0 ? r.w*size : 0)-r.x*size*flip,y+(r.y+r.h)*size};
        float phase = unit(), rate = (.65f+.55f*unit())/r.duration;
        plants.push_back({base,size,flip,{phase,rate,layer},.8f+.4f*unit()});
    }
}

void Grass::Layout(int percent) {
    lastPercent = percent;
    blades.clear();
    animations.clear();
    if (!percent) return;
    for (auto const& p : plants) {
        auto const& r = rigs[p.animation.layer];
        float size = p.size * (percent*.01f);
        float zoom = size*std::max(r.w,r.h)/fit;
        xx::XY center = p.base + r.center*xx::XY{size*p.flip,size};
        float half = tile*.5f*zoom;
        if (center.x < -half || center.x >= cols*36+half || center.y < -half || center.y >= rows*36+half) continue;
        float root = p.base.y + r.root*size;
        animations.push_back(p.animation);
        blades.push_back({center,{tile*zoom*p.flip,tile*zoom},0,(root+36)/((rows+2)*36),
                          p.light,(p.animation.phase-.5f)*.2f});
    }
}

void Grass::Prepare(int percent, uint64_t clock) {
    if (lastPercent != percent) Layout(percent);
    else if (lastClock == clock) return;
    lastClock = clock;
    if (!percent) return;
    double elapsed = clock*.001;
    for (size_t i = 0; i < animations.size(); ++i) {
        auto const& a = animations[i];
        auto const& r = rigs[a.layer];
        double cycle = a.phase + elapsed*a.rate;
        size_t frame = size_t((cycle-std::floor(cycle))*(r.duration*sampleRate));
        auto uv = r.frames[frame].uvRect;
        blades[i].tile = uv.x | (uint32_t(uv.y)<<16);
    }
}

void Grass::Draw() {
    auto& game = *xx::GameBase::instance;
    auto target = xx::DX12GetRenderTarget();
    D3D12_RECT rect{};
    D3D12_VIEWPORT viewport{};
    bool scissor = xx::DX12GetScissor(rect,viewport);
    if (!blades.empty()) instances.Upload(blades.data(),UINT(blades.size()*sizeof(Blade)));
    auto pass = [&](xx::Texture& output, xx::DXPipeline& pipeline, xx::BlendState blend) {
        xx::DX12BindRenderTarget(output.texture);
        xx::DX12Clear(xx::RGBA8_Zero);
        if (blades.empty()) return;
        xx::DX12SetBlend(blend);
        pipeline.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        pipeline.SetBuffer(0,instances);
        xx::DXBindTexture(1,*atlas);
        pipeline.Draw(4,UINT(blades.size()));
        ++game.drawCall;
        game.drawVerts += int(blades.size())*6;
    };
    pass(color,foliage,{});
    pass(depth,roots,{xx::BlendFactor::One,xx::BlendFactor::One,xx::BlendOp::Max});
    xx::DX12SetBlend(game.blend);
    xx::DX12BindRenderTarget(target);
    xx::DX12Viewport(viewport);
    xx::DX12SetScissorRect(rect.left,rect.top,rect.right-rect.left,rect.bottom-rect.top);
    xx::DX12SetScissorEnabled(scissor);
}

} // namespace snake
