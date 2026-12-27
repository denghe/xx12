#include "ship.h"
#include <numbers>

namespace terraex {
namespace {
constexpr float dt = 1.f / SimulationClock::hz;
constexpr float tau = std::numbers::pi_v<float> * 2;
auto const rigs = [] {
    constexpr std::array<Circle, 4> hull{{
        {{-.56f, 0}, .64f}, {{.25f, 0}, .55f},
        {{.92f, 0}, .46f}, {{1.38f, 0}, .30f}
    }};
    std::array<Ship::Rig, Ship::angles> result{};
    for (int i = 0; i < Ship::angles; ++i) {
        float a = tau * i / Ship::angles;
        xx::XY d{std::cos(a), std::sin(a)};
        auto& rig = result[i];
        rig.forward = d;
        for (size_t j = 0; j < hull.size(); ++j) {
            auto c = hull[j];
            rig.hull[j] = {d * c.center.x, c.radius};
        }
    }
    return result;
}();
}

Ship::Rig const& Ship::Pose::Circles() const {
    int i = int(std::round(heading * (angles / tau))) % angles;
    return rigs[i < 0 ? i + angles : i];
}

void Ship::SetFeedback(Feedback mode) {
    feedback = mode;
    shakes.clear();
    std::erase_if(particles, [](auto& p) { return p.kind == Particle::Dust; });
}

xx::XY Ship::ShakeOffset(xx::XYi cell) const {
    constexpr xx::XY offsets[]{{-1, 0}, {1, -1}, {1, 0}, {0, 1}, {-1, 0}, {0, -1}, {1, 0}, {0, 0}};
    static_assert(std::size(offsets) == hitInterval);
    for (auto& s : shakes) if (s.cell == cell) return offsets[ticks - s.start] * .027f;
    return {};
}

void Ship::Spawn(Terrain const& world) {
    // Start at the landing slope and settle against the circle lattice so the
    // first simulation step does not nudge the ship.
    pose = previous = {xx::XY{Terrain::landing} + xx::XY{5.433f, 10.623f}, 2.24f};
    Resolve(world);
    previous = pose;
    speed = 0;
    cooldown = 0;
    drilling = thrusting = false;
    particles.clear();
    shakes.clear();
}

Ship::Pose Ship::Interpolate(float fraction) const {
    return {previous.position + (pose.position - previous.position) * fraction,
            previous.heading + (pose.heading - previous.heading) * fraction};
}

float Ship::Random() {
    seed = 1664525u * seed + 1013904223u;
    return (seed >> 8) * (1.f / 16777216);
}

void Ship::Emit(xx::XY p, xx::XY velocity, Particle::Kind kind) {
    if (particles.size() >= 1024) return;
    bool debris = kind == Particle::Debris, dust = kind == Particle::Dust;
    float spread = debris ? 4.f : dust ? 1.45f : 2.8f;
    velocity += (xx::XY{Random(), Random()} - .5f) * spread;
    float size = debris ? .14f * (.6f + Random()) : dust ? .115f * (.6f + Random()) :
                 .075f * (.5f + 1.1f * Random());
    particles.push_back({p, velocity, Random() * tau, size,
                         int((debris ? 47 : dust ? 36 : 34) * (.5f + Random())), kind});
}

void Ship::Hit(Terrain& world, int x, int y, xx::XY point, int damage, int zone) {
    auto& tile = world.Get(x, y);
    auto material = tile.type;
    int result = world.Damage(x, y, damage, zone);
    if (feedback == Feedback::Dust || feedback == Feedback::Both) {
        for (int i = 0; i < 5; ++i) {
            auto jitter = (xx::XY{Random(), Random()} - .5f) * .32f;
            Emit(point + jitter, {0, -.55f}, Particle::Dust);
        }
    }
    bool cleared = (result & DamageCleared) != 0;
    if (!cleared && (feedback == Feedback::Shake || feedback == Feedback::Both)) {
        std::erase_if(shakes, [&](auto& s) { return s.cell == xx::XYi{x, y}; });
        shakes.push_back({{x, y}, ticks});
    }
    if (!(result & DamageBroke)) return;
    int debris = cleared ? 9 : 6;
    for (int i = 0; i < debris; ++i) Emit(point, {}, Particle::Debris);
    if (cleared) {
        ++mined;
        minerals += material != Material::Rock;
    }
}

void Ship::Strike(Terrain& world, xx::XY point) {
    xx::XYi cell = point.Floor();
    if (!world.Solid(cell.x, cell.y)) return;
    auto local = point - xx::XY{cell};
    int zone = HitZone(world.Get(cell.x, cell.y), local);
    if (!zone) return;
    Hit(world, cell.x, cell.y, xx::XY{cell} + ZoneCenter(zone), 1, zone);
    world.Refresh();
}

void Ship::ClearTile(Terrain& world, int x, int y) {
    auto material = world.Get(x, y).type;
    auto ground = world.Get(x, y).ground;
    world.Set(x, y, Material::Cave);
    world.Get(x, y).ground = ground; // keep the site-granular asteroid edge
    ++mined;
    minerals += material != Material::Rock;
    auto point = xx::XY{x + .5f, y + .5f};
    if (feedback == Feedback::Dust || feedback == Feedback::Both) {
        for (int i = 0; i < 5; ++i) {
            auto jitter = (xx::XY{Random(), Random()} - .5f) * .32f;
            Emit(point + jitter, {0, -.55f}, Particle::Dust);
        }
    }
    for (int i = 0; i < 9; ++i) Emit(point, {}, Particle::Debris);
}

void Ship::Dig(Terrain& world, xx::XYi from, xx::XYi to, int radius) {
    auto d = to - from;
    int steps = std::max(std::abs(d.x), std::abs(d.y));
    for (int i = 0; i <= steps; ++i) {
        auto p = xx::XY{from} + xx::XY{d} * (float(i) / std::max(steps, 1));
        int cx = int(std::round(p.x)), cy = int(std::round(p.y));
        for (int y = -radius; y <= radius; ++y) for (int x = -radius; x <= radius; ++x) {
            if (x * x + y * y > radius * radius || !world.Solid(cx + x, cy + y)) continue;
            ClearTile(world, cx + x, cy + y);
        }
    }
    world.Refresh();
}

bool Ship::Resolve(Terrain const& world) {
    auto& hull = pose.Circles().hull;
    auto deepestContact = [&] {
        Contact deepest;
        for (auto body : hull) {
            auto center = pose.position + body.center;
            world.Contacts(center, body.radius, [&](int, int, Contact const& hit) {
                if (hit.depth > deepest.depth) deepest = hit;
            });
        }
        return deepest;
    };
    for (int pass = 0; pass < 10; ++pass) {
        auto deepest = deepestContact();
        if (deepest.depth < .00003f) return true;
        pose.position += deepest.normal * (deepest.depth + .00002f);
    }
    // Tight circle-lattice channels can pinch two hull circles from opposite sides:
    // single-contact relaxation then leaves a tiny residual. Do not freeze the ship
    // for a negligible overlap; only reject a deep penetration.
    return deepestContact().depth < .01f;
}

void Ship::Drill(Terrain& world) {
    // Resolve leaves a small separation. Allow for that and floating point
    // rounding when testing the same circles at the resolved position.
    constexpr float skin = .05f;
    struct Strike { int x, y; uint8_t zone; Contact hit; };
    // Every remaining circle is its own collision/damage zone.
    std::array<Strike, 32> strikes;
    int count{};
    for (auto& cutter : pose.Circles().Cutters()) {
        auto center = pose.position + cutter.center;
        world.Contacts(center, cutter.radius + skin, [&](int x, int y, Contact hit) {
            for (int i = 0; i < count; ++i) {
                auto& s = strikes[i];
                if (s.x != x || s.y != y || s.zone != hit.zone) continue;
                if (hit.depth > s.hit.depth) s.hit = hit;
                return;
            }
            if (count < int(strikes.size())) strikes[count++] = {x, y, hit.zone, hit};
        });
    }
    if (!count) return;
    cooldown = hitInterval;
    for (int i = 0; i < count; ++i) {
        auto& [x, y, zone, hit] = strikes[i];
        Hit(world, x, y, hit.point, 1, zone);
    }
    if (world.Refresh()) Resolve(world);
}

void Ship::Tick(Terrain& world, Input input) {
    previous = pose;
    ++ticks;
    std::erase_if(shakes, [&](auto& s) { return ticks - s.start >= hitInterval; });
    for (auto& p : particles) {
        if (p.kind == Particle::Dust) {
            auto swirl = xx::XY{-p.velocity.y, p.velocity.x};
            p.velocity += swirl * (p.size < .11f ? -.067f : .067f);
            p.size += .0018f;
        }
        p.position += p.velocity * dt;
        p.velocity *= .982f;
        p.rotation += .08f;
        --p.life;
    }
    std::erase_if(particles, [](auto& p) { return p.life <= 0; });

    pose.heading += input.turn * (1.1f * std::numbers::pi_v<float> * dt);
    auto dir = pose.Forward();
    float target = input.thrust * (input.thrust < 0 ? 4.f : 7.f);
    speed += std::clamp(target - speed, -18 * dt, 18 * dt);
    pose.position += dir * (speed * dt);
    pose.position.x = std::clamp(pose.position.x, 1.5f, Terrain::width - 1.5f);
    pose.position.y = std::clamp(pose.position.y, 1.5f, Terrain::width - 1.5f);
    // Normal correction preserves tangential motion on an oblique approach.
    if (!Resolve(world)) { pose = previous; dir = pose.Forward(); speed = 0; }
    drilling = input.drill || input.thrust > 0;
    thrusting = input.thrust > 0 && speed > 0;
    if (cooldown) --cooldown;
    if (drilling && !cooldown) Drill(world);
    if (thrusting) {
        auto nozzle = pose.position - dir * 1.12f;
        xx::XY side{-dir.y, dir.x};
        for (int i = 0; i < 4; ++i) {
            float fan = (Random() - .5f) * 2.f;
            xx::XY velocity = -dir * (2.6f + 6.5f * Random()) + side * (fan * 5.2f);
            Emit(nozzle - dir * (.05f + .28f * Random()), velocity, Particle::Exhaust);
        }
        if (ticks % 3 == 0) {
            xx::XY velocity = -dir * (1.4f + 2.2f * Random()) + xx::XY{Random() - .5f, Random() - .5f} * 1.6f;
            Emit(nozzle, velocity, Particle::Dust);
        }
    } else if (ticks % 4 == 0) {
        Emit(pose.position - dir * 1.12f, -dir * 1.5f, Particle::Exhaust);
    }
}

} // namespace terraex
