#include "ship.h"
#include <numbers>

namespace terraex {
namespace {
constexpr float dt = 1.f/SimulationClock::hz;
}

void Ship::Spawn() {
    pose = previous = {xx::XY{Terrain::landing}+xx::XY{5.585f,11.43f},2.24f};
    speed = 0;
    cooldown = 0;
    drilling = thrusting = false;
    particles.clear();
}

Ship::Pose Ship::Interpolate(float fraction) const {
    return {previous.position + (pose.position-previous.position)*fraction,
            previous.heading + (pose.heading-previous.heading)*fraction};
}

float Ship::Random() {
    seed = 1664525u*seed + 1013904223u;
    return (seed >> 8)*(1.f/16777216);
}

void Ship::Emit(xx::XY p, xx::XY velocity, Particle::Kind kind) {
    if (particles.size() >= 768) return;
    bool dust = kind == Particle::Debris;
    float spread = dust ? 4.f : kind == Particle::Spark ? 8.f : 2.1f;
    velocity += (xx::XY{Random(),Random()}-.5f)*spread;
    particles.push_back({p,velocity,Random()*6.28f,(dust ? .14f : .052f)*(.6f+Random()),
                         int((dust ? 47 : 25)*(.5f+Random())),kind});
}

void Ship::Hit(Terrain& world, int x, int y, xx::XY point, int damage) {
    auto material = world.Get(x,y).type;
    bool broken = world.Damage(x,y,damage);
    for (int i = 0; i < 4; ++i) Emit(point,{},Particle::Spark);
    if (!broken) return;
    ++mined;
    minerals += material != Material::Rock;
    for (int i = 0; i < 9; ++i) Emit(point,{},Particle::Debris);
}

void Ship::Dig(Terrain& world, xx::XYi from, xx::XYi to, int radius) {
    auto d = to-from;
    int steps = std::max(std::abs(d.x),std::abs(d.y));
    for (int i = 0; i <= steps; ++i) {
        auto p = xx::XY{from} + xx::XY{d}*(float(i)/std::max(steps,1));
        int cx = int(std::round(p.x)), cy = int(std::round(p.y));
        for (int y = -radius; y <= radius; ++y) for (int x = -radius; x <= radius; ++x) {
            if (x*x+y*y > radius*radius || !world.Solid(cx+x,cy+y)) continue;
            if (world.Get(cx+x,cy+y).type != Material::Bedrock)
                Hit(world,cx+x,cy+y,{cx+x+.5f,cy+y+.5f},255);
        }
    }
    world.Refresh();
}

bool Ship::Resolve(Terrain const& world) {
    auto dir = pose.Forward();
    for (int pass = 0; pass < 10; ++pass) {
        Contact deepest;
        for (auto body : hull) {
            auto center = pose.position + dir*body.offset;
            world.Contacts(center,body.radius,[&](int, int, Contact const& hit) {
                if (hit.depth > deepest.depth) deepest = hit;
            });
        }
        if (deepest.depth < .00003f) return true;
        pose.position += deepest.normal*(deepest.depth+.00002f);
    }
    return false;
}

void Ship::Tick(Terrain& world, Input input) {
    previous = pose;
    ++ticks;
    for (auto& p : particles) {
        p.position += p.velocity*dt;
        p.velocity *= .982f;
        p.rotation += .08f;
        --p.life;
    }
    std::erase_if(particles, [](auto& p) { return p.life <= 0; });

    pose.heading += input.turn * (1.1f*std::numbers::pi_v<float>*dt);
    auto dir = pose.Forward();
    float target = input.thrust*(input.thrust < 0 ? 4.f : 7.f);
    speed += std::clamp(target-speed,-18*dt,18*dt);
    pose.position += dir*(speed*dt);
    pose.position.x = std::clamp(pose.position.x,1.5f,Terrain::width-1.5f);
    pose.position.y = std::clamp(pose.position.y,1.5f,Terrain::width-1.5f);
    // Resolve all three circles before querying the wider cutting head. The
    // normal correction preserves tangential motion on an oblique approach.
    if (!Resolve(world)) { pose = previous; dir = pose.Forward(); speed = 0; }
    drilling = input.drill || input.thrust > 0;
    thrusting = input.thrust > 0 && speed > 0;
    if (cooldown) --cooldown;
    if (drilling && !cooldown) {
        auto center = pose.position + dir*cutter.offset;
        world.Contacts(center,cutter.radius,[&](int x, int y, Contact const& hit) {
            Hit(world,x,y,hit.point,1);
            cooldown = hitInterval;
        });
        if (world.Refresh()) Resolve(world);
    }
    if (thrusting || ticks%4 == 0) {
        auto nozzle = pose.position - dir*1.12f;
        Emit(nozzle,-dir*(thrusting ? 6.f : 1.7f),Particle::Exhaust);
        if (thrusting) Emit(nozzle,-dir*8.f,Particle::Exhaust);
    }
}

} // namespace terraex
