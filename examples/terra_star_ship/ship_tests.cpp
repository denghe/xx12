#include "ship.h"
#include <cmath>
#include <cstdio>
#include <numbers>
#include <sstream>

using namespace terra_star;

namespace {
constexpr double pi = std::numbers::pi;
void Check(bool ok, char const* name) {
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s\n", name);
        std::exit(1);
    }
}

// Feed the same clock as the game without a renderer or a wall-clock delay.
struct TestShip : Ship {
    SimulationClock clock;
    int ticks{};
    bool movedThisFrame{};

    void Reset() {
        Ship::Reset();
        clock = {};
        ticks = 0;
    }

    void Advance(Universe& world, xx::XY input, bool drill, double elapsed) {
        movedThisFrame = false;
        for (int n = clock.Advance(elapsed); n > 0; --n) {
            Tick(world,input,drill);
            ++ticks;
            movedThisFrame |= movedThisTick;
        }
    }
};

void Steering(Universe& world) {
    Check(Ship::StickInput({.10f, .10f}).IsZeroSimple(), "radial dead zone");
    auto half = Ship::StickInput({.58f, 0});
    Check(std::abs(half.Mag() - .5f) < 1e-5f, "analog throttle");
    TestShip s;
    s.Reset();
    for (int i = 0; i < 240; ++i) s.Advance(world, half, false, 1.f/120);
    auto start = s.position;
    for (int i = 0; i < 120; ++i) s.Advance(world, half, false, 1.f/120);
    Check(std::abs(s.position.x - start.x - Ship::speed*.5) < .001, "subcell speed");
    auto shallow = Ship::StickInput({.95f, -.03f});
    s.Advance(world, shallow, false, .05f);
    Check(std::abs(s.heading - std::atan2(-.03, .95)) < 1e-6, "shallow stick direction");
    s.Reset();
    start = s.position;
    for (int i = 0; i < 6; ++i) {
        s.Advance(world, {-1, 0}, false, .05f);
        Check(std::abs(std::abs(s.heading) - (i+1)*pi/12) < 1e-6, "angular speed limit");
        Check(!s.movedThisFrame && s.position == start, "reverse without sliding");
    }
    s.heading = pi - .04;
    s.Advance(world, {-1, -.1f}, false, .05f);
    Check(std::abs(s.heading - std::atan2(-.1, -1.)) < 1e-6, "short turn across angle wrap");
    for (int fps : {20, 60, 120}) {
        s.Reset();
        for (int i = 0; i < fps*2; ++i) s.Advance(world, {1, -1}, false, 1.f/fps);
        auto before = s.position;
        for (int i = 0; i < fps; ++i) s.Advance(world, {1, -1}, false, 1.f/fps);
        auto d = s.position - before;
        Check(std::abs(d.x + d.y) < .001 && std::abs(std::hypot(d.x,d.y) - Ship::speed) < .001,
              "normalized diagonal motion");
        for (int i = 0; i < fps; ++i) s.Advance(world, {}, false, 1.f/fps);
        Check(!s.drilling && !s.movedThisFrame && std::abs(s.heading + pi/4) < 1e-6, "idle heading");
    }
}

void Acceleration(Universe& world) {
    for (int fps : {20, 60, 120, 144, 240}) {
        TestShip s;
        s.Reset();
        auto start = s.position;
        double dt = 1. / fps;
        for (int i = 1; i <= fps*2; ++i) {
            s.Advance(world, {1,0}, false, dt);
            Check(s.ticks == i*120/fps, "whole 120 Hz ticks only");
            Check(std::abs(s.forwardSpeed - s.ticks*Ship::speed/240.) < .0001, "two second ramp");
            Check(std::abs(s.exhaust.power - s.forwardSpeed/Ship::speed) < .00001, "throttle tracks motion");
        }
        Check(std::abs(s.position.x - start.x - 18.) < .001, "acceleration distance");
        Check(s.exhaust.power > .95f, "full thrust");
        auto release = s.position;
        int frames = 0;
        while (s.forwardSpeed > 0 && frames < fps) {
            double previous = s.forwardSpeed;
            s.Advance(world, {}, false, dt);
            Check(s.movedThisFrame ? s.forwardSpeed < previous : s.forwardSpeed == previous, "coasting with drag");
            ++frames;
        }
        double distance = s.position.x - release.x;
        Check(std::abs(distance - 2.51) < .01 && s.forwardSpeed == 0, "finite braking distance");
        std::printf("%d fps: full speed 2s, stop %.3fs, coast %.4f cells\n", fps, frames*dt, distance);
        auto stopped = s.position;
        Check(s.exhaust.power < .01f, "exhaust follows speed and fades");
        s.Advance(world, {}, false, SimulationClock::step);
        Check(!s.drilling && !s.movedThisFrame && s.position == stopped, "no residual drift");
        s.Advance(world, {1,0}, false, dt);
        s.Reset();
        Check(s.forwardSpeed == 0 && !s.exhaust.power, "reset clears momentum and exhaust");
        s.Advance(world, {}, true, SimulationClock::step);
        Check(s.drilling && !s.exhaust.power, "stationary drilling does not ignite exhaust");
    }
}

void Put(Universe& world, int x, int y, terra::Cell kind = terra::Dirt) {
    auto& c = world.chunks[Universe::Id(x,y)];
    if (!c.cells) c.cells = std::make_unique<Universe::Cells>();
    (*c.cells)[Universe::Index(x,y)] = kind;
    ++c.occupied;
}

void Mining(Universe& world) {
    for (int fps : {10, 20, 60, 144, 240}) {
        double dt = 1./fps;
        for (int tier = 1; tier <= 5; ++tier) {
            constexpr int ids[]{0, terra::Dirt, terra::firstRock, terra::firstMetal, terra::firstGem, terra::firstCrystal};
            auto cell = terra::Cell(ids[tier]);
            Put(world,130,128,cell);
            TestShip s;
            s.position = {128.5, 128.5};
            for (int i = 1; i <= fps*2; ++i) {
                s.Advance(world,{},false,dt);
                Check(std::abs(s.RotationSpeed() - 50.*s.ticks/240) < .0001, "idle drill ramps for two seconds");
            }
            Check(world.GetHealth(130,128) == 10*tier, "idle spin does no damage");
            s.tuning.drill = {80,1,10};
            for (int i = 1; i <= fps*tier; ++i) {
                s.Advance(world,{1,0},false,dt);
                Check(s.RotationSpeed() == 80, "new spin setting independent of damage");
                Check(world.GetHealth(130,128) == 10*tier-i*10/fps, "one hit per tick at every frame rate");
                Check(!s.movedThisFrame && !s.forwardSpeed && !s.exhaust.power, "drill stays flush and exhaust is off");
            }
            Check(world.Get(130,128) == vacuum, "tile broke on schedule");
            s.Advance(world,{1,0},false,SimulationClock::step);
            Check(s.position.x > 128.5 && s.forwardSpeed < 1., "accelerate again after breakthrough");
        }
        std::printf("%d fps: drill ramp 2s, five terrain tiers 1/2/3/4/5s\n", fps);
    }
}

void Collision(Universe& world) {
    TestShip s;
    auto& chunk = world.chunks[0];
    chunk = {};
    Put(world,130,128);
    Put(world,131,128);
    s.position = {126.7, 128.5};
    s.forwardSpeed = Ship::speed;
    s.Advance(world,{1,0},false,.15f);
    Check(s.position.x <= 128.500001 && s.position.x > 128.49999, "high speed contact at tip");
    Check(!s.forwardSpeed && world.GetHealth(130,128) == 10, "no charge banked during flight");
    s.Advance(world,{},false,.1f);
    s.tuning.drill = {50, 3, 20};
    s.Advance(world,{},true,.15f);
    Check(world.GetHealth(130,128) == 1 && world.GetHealth(131,128) == 10, "tuned damage and no hit behind wall");
    s.Advance(world,{},true,.05f);
    Check(world.Get(130,128) == vacuum && world.GetHealth(131,128) == 10, "stationary drill breaks one layer");

    chunk = {};
    Put(world,130,128);
    s.Reset();
    s.position = {128.51,128.5};
    s.heading = -pi/24;
    s.Advance(world,{-1,1},false,.05f);
    Check(!s.movedThisFrame && s.heading < 0 && s.heading > -pi/24, "rotation stops at intermediate impact");
    s.Advance(world,{},true,.05f);
    Check(world.GetHealth(130,128) < 10, "rotating cutting edge makes contact");

    chunk = {};
    Put(world,127,127);
    s.Reset();
    s.position = {128.5,128.6};
    s.Advance(world,{-1,1},false,.2f);
    Check(s.heading > 0 && s.heading < .15 && !s.movedThisFrame, "tail fin blocks turn");
    Check(world.GetHealth(127,127) == 10, "hull cannot mine");
    s.Advance(world,{1,0},false,.15f);
    Check(!s.heading && s.position.x > 128.5, "turn away from hull contact");

    chunk = {};
    for (int y = 126; y <= 135; ++y) Put(world,130,y);
    s.Reset();
    s.position = {128.5,128.5};
    s.heading = pi/4;
    s.forwardSpeed = Ship::speed;
    s.Advance(world,{1,1},false,.15f);
    Check(std::abs(s.position.x+1.5/std::sqrt(2.)-130.) < .00001 && s.position.y > 130.3, "slide along wall");
    Check(std::abs(s.exhaust.power-.7071f) < .001f, "slide speed scales exhaust");

    chunk = {};
    s.Reset();
    s.position = {1.5, 1.5};
    s.heading = -3*pi/4;
    s.forwardSpeed = Ship::speed;
    s.Advance(world, {-1, -1}, false, .2f);
    Check(std::abs(s.position.x-1.5/std::sqrt(2.)) < .00001 && !s.forwardSpeed, "solid world boundary");
}

void Health() {
    Check(Universe::MaxHealth(terra::Dirt) == 10, "weak terrain health");
    Check(Universe::MaxHealth(terra::Cell(48)) == 50, "strong terrain health");
    Universe world;
    auto& chunk = world.chunks[0];
    chunk.cells = std::make_unique<Universe::Cells>();
    chunk.cells->fill(terra::Dirt);
    chunk.health.reset();
    chunk.occupied = Universe::side * Universe::side;
    Check(world.GetHealth(128,128) == 10 && !chunk.health, "implicit full terrain health");
    for (int i = 0; i < 9; ++i) Check(!world.Damage(128,128,1), "partial terrain damage");
    Check(world.GetHealth(128,128) == 1, "remaining terrain health");
    Check(world.Damage(128,128,1) && world.Get(128,128) == vacuum, "terrain destruction");
    world.chunks[1].renderDirty = false;
    Check(world.Damage(255,128,10) && world.chunks[1].renderDirty, "refresh neighboring chunk");
    world.bodies.push_back({128,128,1600,0,1});
    world.IndexGiants();
    Check(world.Damage(129,128,10) && world.Get(129,128) == terra::Cave, "giant surface survives");
    Check(!world.Damage(129,128,10) && !world.GetHealth(129,128), "surface is passable");
}

void Spawn() {
    Universe world;
    constexpr int c = Universe::width/2;
    for (int y=c-3; y<=c+3; ++y) for (int x=c-3; x<=c+3; ++x) Put(world,x,y);
    TestShip s;
    s.Spawn(world);
    s.Advance(world,{},true,.1f);
    Check(world.GetHealth(c+2,c-1) == 9 && world.GetHealth(c+2,c) == 9, "spawn tip at two-tile seam");
    s.Advance(world,{-1,0},false,.2f);
    Check(std::abs(s.heading) > .99, "spawn leaves room to pivot");
    s.Spawn(world);
    Check(world.GetHealth(c+2,c) == 9, "Home preserves wall damage");
}

void Tunnel() {
    Universe world;
    for (xx::XY input : {xx::XY{1,0}, {1,1}, {0,-1}, {-1,1}, {-1,0}, {.8f,.35f}}) {
        auto& chunk = world.chunks[0];
        chunk = {};
        chunk.cells = std::make_unique<Universe::Cells>();
        chunk.cells->fill(terra::Dirt);
        chunk.occupied = Universe::side * Universe::side;
        for (int y=126; y<130; ++y) for (int x=126; x<130; ++x) world.Dig({x,y,0});
        TestShip s;
        s.position = {128.5,128};
        s.tuning.drill = {50,10,30};
        for (int i=0; i<240; ++i) {
            s.Advance(world,input,false,1.f/60);
            Check(terra::Empty(world.Get(int(s.position.x),int(s.position.y))), "tunnel stays open under hull");
        }
        double progress = (s.position.x-128.5)*input.x + (s.position.y-128)*input.y;
        if (progress < 3.) std::printf("input %.2f,%.2f at %.5f,%.5f heading %.4f\n", input.x,input.y,s.position.x,s.position.y,s.heading);
        Check(progress >= 3., "sustained mining in solid terrain");
    }
}

void Settings() {
    std::istringstream legacy("length 1.2345\nunknown 4\nwidth 9\nfade_start 0.92\nfade_end 0.45\n");
    auto s = ShipSettings::Read(legacy);
    Check(s.drill.rotationFramesPerSecond == 50 && s.drill.damage == 1 && s.drill.hitsPerSecond == 10,
          "missing drill settings use defaults");
    Check(s.exhaust.length == 1.2345f && s.exhaust.width == 2.2f, "legacy precision and limits");
    Check(s.exhaust.tailFadeEnd >= s.exhaust.tailFadeStart + .01f, "load repairs reversed fade");
    s.exhaust.tailFadeEnd = .45f;
    s.FixFadeRange(true);
    Check(std::abs(s.exhaust.tailFadeStart - .44f) < 1e-6f, "fade end moves start");
    std::istringstream limits("drill_speed 201\ndrill_damage 4.7\ndrill_hps 0\n");
    auto d = ShipSettings::Read(limits).drill;
    Check(d.rotationFramesPerSecond == 180 && d.damage == 5 && d.hitsPerSecond == 1, "integer drill controls");
    for (auto& def : settings) {
        auto r = def.range;
        Check(std::abs(r.FromSlider(-1)-r.min) < 1e-6f && std::abs(r.FromSlider(2)-r.max) < 1e-6f,
              "slider endpoints");
        def.get(s) = r.FromSlider(.37);
        Check(r.FromSlider(r.Normalize(def.get(s))) == def.get(s), "slider quantization stable");
    }
    s.FixFadeRange();
    std::stringstream data;
    s.Write(data);
    auto loaded = ShipSettings::Read(data);
    for (auto& def : settings) Check(def.get(s) == def.get(loaded), "all tuning fields round-trip");
    std::puts("PASS settings: legacy files, slider ranges, fade constraints and round-trip");
}

void LabEstimates() {
    Universe world;
    for (int rate : {1,7,10,23,30}) {
        for (auto id : {int(terra::Dirt), terra::firstRock, terra::firstMetal, terra::firstGem, terra::firstCrystal}) {
            Put(world,130,128,terra::Cell(id));
            Ship s;
            s.position = {128.5,128.5};
            s.tuning.drill = {50,4,float(rate)};
            int ticks = s.tuning.drill.TicksToBreak(world.GetHealth(130,128));
            for (int i = 1; i < ticks; ++i) s.Tick(world,{},true);
            Check(world.GetHealth(130,128) > 0, "lab estimate: still intact a tick before");
            s.Tick(world,{},true);
            Check(world.Get(130,128) == vacuum, "lab estimate: break on predicted tick");
        }
    }
    std::puts("PASS lab estimates: all five tiers at 1, 7, 10, 23 and 30 hits/s");
}

void FixedStep() {
    SimulationClock clock;
    Check(clock.Advance(1./240) == 0 && clock.fraction == .5, "high refresh retains partial tick");
    Check(clock.Advance(1./240) == 1 && clock.fraction == 0, "partial ticks combine");
    Check(clock.Advance(5.) == 30, "bounded catch-up after suspension");

    Universe world;
    Ship s;
    s.position = {128,128};
    s.heading = pi-.01;
    s.Tick(world,{-1,-.1f},false);
    auto pose = s.Interpolate(.5);
    Check(pose.heading > pi && std::abs(pose.position.x-(128+s.position.x)*.5) < 1e-10,
          "interpolate position and short turn through angle wrap");

    // Mixed render intervals sum to one second. Compare every tick against
    // a run with no rendering, including a turn, a wall and a 7 Hz drill.
    Universe reference;
    for (auto* w : {&world,&reference}) for (int y=117; y<=139; ++y) Put(*w,132,y,terra::Cell(48));
    TestShip a;
    Ship b;
    a.position = b.position = {128.5,128.5};
    a.tuning.drill = b.tuning.drill = {92,2,7};
    for (int second=0; second<3; ++second) {
        xx::XY input = second < 2 ? xx::XY{1,0} : xx::XY{1,1};
        for (int ms : {1,3,4,9,16,20,37,60,75,100,125,150,180,220}) {
            int before = a.ticks;
            a.Advance(world,input,false,ms*.001);
            a.PrepareRotation(a.clock.fraction);
            for (int i=before; i<a.ticks; ++i) b.Tick(reference,input,false);
            Check(a.position == b.position && a.heading == b.heading && a.forwardSpeed == b.forwardSpeed &&
                  a.RotationSpeed() == b.RotationSpeed() && world.GetHealth(132,128) == reference.GetHealth(132,128),
                  "jittered frame pacing equals logic-only run");
        }
        Check(a.ticks == (second+1)*120, "no lost time on uneven render frames");
        if (second == 1) Check(world.GetHealth(132,128) == 32, "seven hits per second after impact");
    }
    std::puts("PASS mixed 1-220 ms frames: 360 fixed ticks, identical to logic-only run");
}
}

int main() {
    Universe world;
    Steering(world);
    Acceleration(world);
    Mining(world);
    Collision(world);
    Health();
    Spawn();
    Tunnel();
    FixedStep();
    Settings();
    LabEstimates();
    std::puts("PASS steering, speed, rotation, damage, contact, sliding, spawn and terrain health");
}
