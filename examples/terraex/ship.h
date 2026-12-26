#pragma once
#include "terrain.h"

namespace terraex {

struct SimulationClock {
    static constexpr int hz = 120;
    double fraction{};
    int Advance(double elapsed) {
        fraction += std::clamp(elapsed,0.,.25)*hz;
        int steps = int(fraction+1e-9);
        fraction = std::max(0.,fraction-steps);
        return steps;
    }
};

struct Ship {
    struct Pose {
        xx::XY position;
        float heading;
        xx::XY Forward() const { return {std::cos(heading),std::sin(heading)}; }
    };
    struct Input { float thrust{}, turn{}; bool drill{}; };
    struct Particle {
        xx::XY position, velocity;
        float rotation, size;
        int life;
        enum Kind { Debris, Spark, Exhaust } kind;
    };
    struct Circle { float offset, radius; };
    static constexpr Circle hull[]{{0,.69f},{-.65f,.55f},{.96f,.50f}};
    static constexpr Circle cutter{.78f,.80f};
    static constexpr int hitInterval = 8;
    Pose pose{}, previous{};
    float speed{};
    bool drilling{}, thrusting{};
    int ticks{}, mined{}, minerals{};
    std::vector<Particle> particles;

    void Spawn();
    void Tick(Terrain& world, Input input);
    void Dig(Terrain& world, xx::XYi from, xx::XYi to, int radius);
    Pose Interpolate(float fraction) const;
private:
    int cooldown{};
    uint32_t seed = 32997;
    float Random();
    void Emit(xx::XY p, xx::XY velocity, Particle::Kind kind);
    void Hit(Terrain& world, int x, int y, xx::XY point, int damage);
    bool Resolve(Terrain const& world);
};

} // namespace terraex
