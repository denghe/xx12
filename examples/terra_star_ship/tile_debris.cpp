#include "tile_debris.h"
#include "simulation_clock.h"
#include "xx_gamebase.h"
#include "xx_rnd.h"

namespace terra_star {
using xx::XY;

void TileDebris::Tick(BrokenTiles const& broken) {
    constexpr float maxLife = .45f;
    for (auto& b : bursts) ++b.ticks;
    std::erase_if(bursts,[](Burst const& b) { return b.ticks >= int(maxLife*SimulationClock::hz); });
    if (!broken.count) return;
    if (bursts.size()+broken.count > maxBursts)
        bursts.erase(bursts.begin(), bursts.end() - (maxBursts-broken.count));
    xx::Rnd rnd;
    for (int i=0; i<broken.count; ++i) {
        auto [x,y,id] = broken.tiles[i];
        auto& b = bursts.emplace_back();
        b.origin = XY{x,y} * Universe::tile;
        b.uv = XY{id % terra::atlasCols, id / terra::atlasCols} * terra::tilePixels;
        auto color = terra::materials[id / terra::atlasCols].accent;
        auto highlight = [](uint8_t channel) { return uint8_t(channel + (255-channel)/3); };
        b.accent = {highlight(color>>16),highlight(color>>8),highlight(color),255};

        // Split the whole square along shared, uneven fracture lines. Each
        // triangle keeps its piece of the original tile as it spins away.
        rnd.SetSeed(uint64_t(y)*Universe::width+x);
        auto split = [&] { return rnd.Next(.28f,.72f); };
        XY hub{split(),split()};
        XY rim[]{{0,0},{split(),0},{1,0},{1,split()},{1,1},{split(),1},{0,1},{0,split()},{0,0}};
        for (size_t j=0; j<b.shards.size(); ++j) {
            auto& s = b.shards[j];
            s.corners = {hub,rim[j],rim[j+1]};
            s.pivot = (hub+rim[j]+rim[j+1])/3.f;
            s.velocity = (s.pivot-hub).Normalize() * rnd.Next(4.f,9.f);
            s.spin = (j%2 ? 1 : -1) * rnd.Next(5.f,17.f);
            s.lifetime = rnd.Next(.28f,maxLife);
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
        float age = float((b.ticks+fraction)*SimulationClock::step);
        if (age < .12f) {
            float light = 1.f-age/.12f;
            flashes.push_back({origin+pixels*.5f,pixels*(1.45f-.8f*light),xx::Premultiply(b.accent,light*light)});
        }
        float distance = (1.f-std::exp(-4.f*age))*.25f;
        for (auto const& s : b.shards) {
            float t = age/s.lifetime;
            if (t >= 1) continue;
            float alpha = 1.f-t*t;
            auto center = origin + (s.pivot + s.velocity*distance)*pixels;
            float angle = age*s.spin;
            XY axis = XY{std::cos(angle),std::sin(angle)} * (pixels*(1.f-.8f*t));
            XY side{-axis.y,axis.x};
            auto tint = xx::Premultiply(xx::RGBA8_White,alpha);
            auto shadow = xx::Premultiply(xx::RGBA8_Black,alpha*.76f);
            auto offset = XY{.025f,.05f} * (pixels*alpha);
            XY p[3];
            for (int j=0; j<3; ++j) {
                auto r = s.corners[j]-s.pivot;
                p[j] = center + axis*r.x + side*r.y;
                auto uv = b.uv + 1.f + s.corners[j]*(terra::tilePixels-2);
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
