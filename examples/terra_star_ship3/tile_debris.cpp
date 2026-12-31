#include "tile_debris.h"
#include "simulation_clock.h"
#include "tile_fracture.h"
#include "xx_gamebase.h"
#include "xx_rnd.h"
#include <algorithm>

namespace terra_star {
using xx::XY;

void TreasureFlight::Tick(BrokenTiles const& broken) {
    for (auto& p : pickups) ++p.age;
    std::erase_if(pickups, [](auto const& p) { return p.age >= p.duration; });
    if (pickups.size() + broken.treasureCount > maxPickups)
        pickups.erase(pickups.begin(), pickups.end() - (maxPickups - broken.treasureCount));
    for (int i=0; i<broken.treasureCount; ++i) {
        auto tile = broken.treasures[i];
        // Stagger neighboring pickups, independently of fracture playback speed.
        unsigned seed = tile.x*131u + tile.y*67u + tile.sprite%terra::variants*19u;
        pickups.push_back({tile, 0, SimulationClock::hz/2 + int(seed%23),
                           (seed&1 ? 1.f : -1.f)*(.28f+.035f*(seed%7))});
    }
}

void TreasureFlight::Prepare(xx::Camera const& camera, double fraction, xx::XYd shipPosition) {
    sprites.clear();
    float pixels = Universe::tile * camera.scale;
    if (pixels < 4) return;
    auto target = camera.ToScreenPos(shipPosition * Universe::tile);
    for (auto const& p : pickups) {
        auto [x,y,id] = p.tile;
        auto start = camera.ToScreenPos(XY{x+.5f,y+.5f} * Universe::tile);
        float t = std::clamp(float((p.age+fraction)/p.duration), 0.f, 1.f);
        float lift = 4*t*(1-t);
        auto delta = target-start;
        auto side = XY{-delta.y,delta.x} / std::max(pixels, std::hypot(delta.x,delta.y));
        // Lift off, then home in on the current interpolated pivot, including
        // when the camera follows a moving or resized ship.
        auto center = start + delta*(t*t) + (side*p.bend - XY{0,.22f})*(pixels*lift);
        float absorb = std::clamp((t-.62f)/.38f,0.f,1.f);
        auto pose = minerals::jewel::poses[id % terra::variants];
        float scale = pixels/minerals::jewel::size * pose.scale * (1+.18f*lift) * (1-absorb*absorb);
        auto color = terra::materials[id/terra::atlasCols].accent;
        auto glow = xx::Premultiply({uint8_t(color>>16),uint8_t(color>>8),uint8_t(color),255}, .58f*lift);
        sprites.push_back({{minerals::jewel::X(id),minerals::jewel::Y(id),minerals::jewel::size,minerals::jewel::size},
                           center,scale,pose.angle+p.bend*t*2.f,pixels*(.56f-.23f*absorb),glow});
    }
}

void TreasureFlight::Draw(xx::Texture& atlas) const {
    if (sprites.empty()) return;
    auto& q = xx::GameBase::instance->Quad();
    for (auto const& s : sprites) q.DrawGlow(s.center,s.glowRadius,s.glow,2.f,0.f,2.f);
    for (auto const& s : sprites) q.Draw(&atlas,s.uv,s.center,.5f,s.scale,s.angle,1.08f);
}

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
        b.uv = XY{minerals::X(id,x,y), minerals::Y(id,y)};
        auto cell = Cell(id / terra::atlasCols);
        auto color = HasTreasure(cell) ? terra::materials[14].accent : terra::materials[cell].accent;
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
                    auto uv = b.uv + tri[j]*minerals::size;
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
