#include "grass.h"
#include "xx_framebuffer.h"
#include "xx_spine38.h"
#include <random>

namespace snake {

// Sample the original weighted Spine meshes once, sharing one idle animation
// atlas across the entire meadow. Keep the root offset for each pose.
void Grass::Bake(int layer) {
    auto resource = [layer](int i) { return Resource(MAKEINTRESOURCEW(300+layer*3+i)); };
    auto text = resource(0), binary = resource(1);
    auto image = xx::LoadTexture(resource(2),true);
    image.SetParm(xx::TextureFilter::Linear);
    spine::Atlas atlas(reinterpret_cast<char const*>(text.buf),int(text.len),"",nullptr,false);
    if (atlas.getPages().size() != 1) throw std::runtime_error("Expected single-page plant atlas");
    atlas.getPages()[0]->setRendererObject(&image);
    spine::SkeletonBinary reader(&atlas);
    std::unique_ptr<spine::SkeletonData> data(reader.readSkeletonData(binary.buf,int(binary.len)));
    if (!data) throw std::runtime_error("Invalid plant skeleton");
    xx::SpinePlayer player(data.get());
    auto& skeleton = player.skeleton;
    auto idle = player.FindAnimation("idle");
    if (!idle || idle->getDuration() <= 0) throw std::runtime_error("Missing plant idle clip");
    Rig& r = rigs[layer];
    r.duration = idle->getDuration();
    skeleton.updateWorldTransform();
    spine::Vector<float> scratch;
    skeleton.getBounds(r.x,r.y,r.w,r.h,scratch);
    if (r.w <= 0 || r.h <= 0) throw std::runtime_error("Empty plant");
    r.center = {r.x+r.w*.5f,-r.y-r.h*.5f};
    float zoom = fit/std::max(r.w,r.h);
    player.SetUsePremultipliedAlpha(true).SetScale({zoom,-zoom});
    for (int i = 0; i < phases; ++i) {
        xx::XY center{(i+.5f)*tile,(layer+.5f)*tile};
        auto pos = center - r.center*zoom;
        player.SetPosition(pos);
        skeleton.setToSetupPose();
        idle->apply(skeleton,0,r.duration*i/phases,false,nullptr,1,spine::MixBlend_Replace,spine::MixDirection_In);
        skeleton.updateWorldTransform();
        r.root[i] = (skeleton.getBones()[0]->getWorldY()-pos.y)/zoom;
        player.Draw();
    }
    xx::GameBase::instance->ShaderEnd(); // submit before releasing the page
}

void Grass::Init(uint32_t seed) {
    frames = xx::FrameBuffer{}.Init().Draw({tile*phases,tile*species},true,xx::RGBA8_Zero,[&] {
        for (int i = 0; i < species; ++i) Bake(i);
    });
    frames->SetParm(xx::TextureFilter::Linear);
    std::mt19937 rng(seed);
    auto unit = [&] { return float(rng() >> 8)/16777216.f; };
    int layers[32];
    for (int i = 0; i < 32; ++i) layers[i] = i < 28 ? i%4 : 4+i%2;
    std::shuffle(std::begin(layers),std::end(layers),rng);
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
        float light = (.8f+.4f*unit())*124;
        float hue = (phase-.5f)*1.25f;
        xx::RGBA8 tint{uint8_t(light*(.94f-hue)),uint8_t(light),uint8_t(light*(.82f+hue)),235};
        plants.push_back({base,size,flip,phase,rate,layer,tint});
    }
}

void Grass::Prepare(int percent, uint64_t clock, xx::XY origin, float scale) {
    if (lastClock == clock && lastPercent == percent && lastOrigin == origin && lastScale == scale) return;
    lastClock = clock;
    lastPercent = percent;
    lastOrigin = origin;
    lastScale = scale;
    for (auto& list : buckets) list.clear();
    if (!percent) return;
    float elapsed = clock*.001f;
    for (auto& p : plants) {
        auto& r = rigs[p.layer];
        int frame = int((p.phase+elapsed*p.rate)*phases)%phases;
        float size = p.size * (percent*.01f);
        float zoom = size*std::max(r.w,r.h)/fit;
        xx::XY center = p.base + r.center*xx::XY{size*p.flip,size};
        float half = tile*.5f*zoom;
        if (center.x < -half || center.x >= cols*36+half || center.y < -half || center.y >= rows*36+half) continue;
        float root = p.base.y + r.root[frame]*size;
        int row = std::clamp(int(std::ceil(root/36))-1,0,rows);
        buckets[row].emplace_back().Fill({uint16_t(frame*tile),uint16_t(p.layer*tile),tile,tile},
            origin+center*scale,{zoom*scale*p.flip,zoom*scale},0,p.tint);
    }
}

void Grass::Draw(int row, xx::Shader_QuadExtra const* exposure) {
    auto& list = buckets[row];
    if (list.empty()) return;
    auto dst = xx::GameBase::instance->Quad().Alloc(frames.pointer,int(list.size()),xx::QuadMode::Normal,
                                                    xx::QuadAnchorMode::Center,exposure);
    std::copy(list.begin(),list.end(),dst);
}

} // namespace snake
