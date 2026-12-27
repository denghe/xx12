#pragma once
#include "terrain.h"

namespace terraex {

struct SimulationClock {
    static constexpr int hz = 120;
    double fraction{};
    int Advance(double elapsed) {
        fraction += std::clamp(elapsed, 0., .25) * hz;
        int steps = int(fraction + 1e-9);
        fraction = std::max(0., fraction - steps);
        return steps;
    }
};

struct Ship {
    enum class Feedback { None, Dust, Shake, Both };
    struct Rig {
        xx::XY forward;
        // All four circles are solid. The front pair also cuts on contact.
        std::array<Circle, 4> hull;
        std::span<Circle const> Cutters() const { return std::span{hull}.last<2>(); }
    };
    static constexpr int angles = 1440;
    struct Pose {
        xx::XY position;
        float heading;
        Rig const& Circles() const;
        xx::XY Forward() const { return Circles().forward; }
    };
    struct Input { float thrust{}, turn{}; bool drill{}; };
    struct Particle {
        xx::XY position, velocity;
        float rotation, size;
        int life;
        enum Kind { Debris, Dust, Exhaust } kind;
    };
    struct Shake { xx::XYi cell; int start; };
    static constexpr int hitInterval = 8;
    static constexpr float nozzleOffset = 1.02f;
    static constexpr float maxForwardSpeed = 7.f;
    Pose pose{}, previous{};
    float speed{}, exhaust{}; // exhaust tracks forward travel, normalized to 0..1
    bool drilling{};
    int ticks{}, mined{}, minerals{};
    std::vector<Particle> particles;
    std::vector<Shake> shakes;
    Feedback feedback = Feedback::Dust;

    void SetFeedback(Feedback mode);
    xx::XY ShakeOffset(xx::XYi cell) const;
    void Spawn(Terrain const& world);
    void Tick(Terrain& world, Input input);
    void Strike(Terrain& world, xx::XY point);
    void Dig(Terrain& world, xx::XYi from, xx::XYi to, int radius);
    Pose Interpolate(float fraction) const;
private:
    int cooldown{};
    uint32_t seed = 32997;
    float Random();
    void Emit(xx::XY p, xx::XY velocity, Particle::Kind kind);
    void Hit(Terrain& world, int x, int y, xx::XY point, int damage, int zone);
    void ClearTile(Terrain& world, int x, int y);
    void Drill(Terrain& world);
    float DrillAdvance(Terrain const& world, float step) const;
    bool Resolve(Terrain const& world);
};

} // namespace terraex
