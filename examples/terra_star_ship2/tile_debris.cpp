#include "tile_debris.h"
#include "simulation_clock.h"
#include "tile_fracture.h"
#include "xx_gamebase.h"
#include "xx_rnd.h"
#include <algorithm>

namespace terra_star {
using xx::XY;

void TileDebris::Tick(BrokenTiles const& broken) {
    float maxLife = std::max(.05f, settings.debrisLife);
    float playback = std::clamp(settings.debrisPlayback, .01f, 3.f);
    float delta = float(SimulationClock::step) * playback;
    for (auto& b : bursts) {
        ++b.ticks;
        b.age += delta;
    }
    std::erase_if(bursts,[](Burst const& b) { return b.age >= std::max(.05f, b.lifeLimit); });
    if (!broken.count) return;
    if (bursts.size()+broken.count > maxBursts)
        bursts.erase(bursts.begin(), bursts.end() - (maxBursts-broken.count));
    xx::Rnd rnd;
    for (int i=0; i<broken.count; ++i) {
        auto [x,y,id] = broken.tiles[i];
        auto& b = bursts.emplace_back();
        b.origin = XY{x,y} * Universe::tile;
        b.lifeLimit = maxLife;
        b.uv = XY{id % terra::atlasCols, id / terra::atlasCols} * terra::tilePixels;
        auto color = terra::materials[id / terra::atlasCols].accent;
        auto highlight = [](uint8_t channel) { return uint8_t(channel + (255-channel)/3); };
        b.accent = {highlight(color>>16),highlight(color>>8),highlight(color),255};

        // Split the whole square along the same complete fracture network
        // that was shown as cracks before the last hit. Each cell piece keeps
        // its original tile texture as it spins away.
        auto fracture = MakeTileFracture(x,y,settings);
        rnd.SetSeed(uint64_t(y)*Universe::width+x ^ 0x9e3779b97f4a7c15ull);
        b.pieces.reserve(fracture.shards.size());
        float minLife = std::min(.28f, maxLife*.7f);
        for (size_t j=0; j<fracture.shards.size(); ++j) {
            auto& s = b.pieces.emplace_back();
            s.triangles = fracture.shards[j].triangles;
            xx::XY sum{};
            int count = 0;
            for (auto const& tri : s.triangles) for (auto p : tri) {
                sum = sum + p;
                ++count;
            }
            s.pivot = count ? sum / float(count) : xx::XY{.5f,.5f};
            auto dir = s.pivot - xx::XY{.5f,.5f};
            if (dir.x*dir.x + dir.y*dir.y < 1e-8f) dir = {rnd.Next(-1.f,1.f), rnd.Next(-1.f,1.f)};
            s.velocity = dir.Normalize() * rnd.Next(4.f,9.f) * settings.debrisSpeed;
            s.spin = (j%2 ? 1 : -1) * rnd.Next(5.f,17.f) * settings.debrisSpin;
            s.lifetime = rnd.Next(minLife, maxLife);
        }
    }
}

void TileDebris::Prepare(xx::Camera const& camera, double fraction) {
    shadows.clear();
    faces.clear();
    facets.clear();
    flashes.clear();
    float pixels = Universe::tile * camera.scale;
    if (pixels < 4) return;
    for (auto const& b : bursts) {
        auto origin = camera.ToScreenPos(b.origin);
        float playback = std::clamp(settings.debrisPlayback, .01f, 3.f);
        float age = b.age + float(fraction)*float(SimulationClock::step)*playback;
        float flashTime = std::max(.01f, settings.debrisFlashTime);
        if (age < flashTime) {
            float light = 1.f-age/flashTime;
            float strength = std::clamp(light*light*settings.debrisFlash, 0.f, 1.f);
            flashes.push_back({origin+pixels*.5f,pixels*(1.45f-.8f*light),xx::Premultiply(b.accent,strength)});
        }
        float distance = (1.f-std::exp(-4.f*age))*.25f;
        for (auto const& s : b.pieces) {
            float t = age/s.lifetime;
            if (t >= 1) continue;
            float alpha = 1.f-t*t;
            auto center = origin + (s.pivot + s.velocity*distance)*pixels;
            float angle = age*s.spin;
            float shrink = std::max(0.f, 1.f - settings.debrisShrink*t);
            XY axis = XY{std::cos(angle),std::sin(angle)} * (pixels*shrink);
            XY side{-axis.y,axis.x};
            auto tint = xx::Premultiply(xx::RGBA8_White,alpha);
            auto shadowStrength = std::clamp(alpha*.76f*settings.debrisShadow, 0.f, 1.f);
            auto shadow = xx::Premultiply(xx::RGBA8_Black,shadowStrength);
            auto offset = XY{.025f,.05f} * (pixels*alpha);
            for (auto const& tri : s.triangles) {
                XY p[3];
                for (int j=0; j<3; ++j) {
                    auto r = tri[j]-s.pivot;
                    p[j] = center + axis*r.x + side*r.y;
                    auto uv = b.uv + 1.f + tri[j]*(terra::tilePixels-2);
                    shadows.push_back({p[j]+(p[j]-center)*.12f+offset,uv,shadow});
                    faces.push_back({p[j],uv,tint});
                }
                // Light one fresh edge and shade the other for contrast over
                // intact terrain of the same material.
                auto edge = [&](int j, xx::RGBA8 color) {
                    facets.push_back({p[0],.5f,color});
                    facets.push_back({p[j],.5f,color});
                    facets.push_back({p[j]+(center-p[j])*.85f,.5f,xx::RGBA8_Zero});
                };
                edge(1,xx::Premultiply(b.accent,alpha));
                edge(2,xx::Premultiply({12,9,20,220},alpha));
            }
        }
    }
}

void TileDebris::Draw(xx::Texture& atlas) const {
    if (faces.empty()) return;
    auto& game = *xx::GameBase::instance;
    for (auto const& f : flashes) game.Quad().DrawGlow(f.center,f.radius,f.tint,2.f,.1f,2.5f);
    auto& mesh = game.Spine();
    auto vertices = mesh.Alloc(&atlas,int(shadows.size()+faces.size()));
    vertices = std::copy(shadows.begin(),shadows.end(),vertices);
    std::copy(faces.begin(),faces.end(),vertices);
    std::copy(facets.begin(),facets.end(),mesh.Alloc(game.whiteTex.tex.pointer,int(facets.size())));
}

} // namespace terra_star
