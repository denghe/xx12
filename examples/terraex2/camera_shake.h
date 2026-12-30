#pragma once
#include "ship.h"
#include <numbers>

namespace terraex2 {

struct CameraShake {
    static constexpr double MinSpeedPxPerSecond = 120.0;
    static constexpr double MaxSpeedPxPerSecond = 5000.0;
    static constexpr double DefaultSpeedPxPerSecond = 2119.0;
    static constexpr int MinRadiusPx = 1;
    static constexpr int MaxRadiusPx = 300;
    static constexpr int DefaultRadiusPx = 79;

    Vec2d OffsetPx() const { return offsetPx; }
    int RadiusPx() const { return radiusPx; }

    void SetRadiusPx(int value) {
        radiusPx = std::clamp(value, MinRadiusPx, MaxRadiusPx);
        // A slider change can happen between physics ticks. Constrain the current
        // offset immediately without restarting the shake or changing its speed.
        double limit = radiusPx * double(impact);
        double distance = std::hypot(offsetPx.x, offsetPx.y);
        if (distance > limit) offsetPx *= limit / distance;
    }

    void Reset() {
        offsetPx = {};
        impact = 0.f;
        elapsedTicks = 0;
    }

    void Tick(float impulse, double speedPxPerSecond, double durationSeconds) {
        // Refresh the lifetime without resetting the position on consecutive hits.
        if (impulse > 0.f && impulse >= impact) {
            impact = std::min(impulse, 1.f);
            elapsedTicks = 0;
        }
        if (impact == 0.f) return;
        ++elapsedTicks;
        if (double(elapsedTicks) / SimulationClock::hz >= durationSeconds) {
            Reset();
            return;
        }

        // Preserve the full travel distance even when one tick spans several radii.
        // Scale both travel and radius so ordinary hits stay weaker than tile breaks.
        double radius = radiusPx * double(impact);
        double remaining = speedPxPerSecond / SimulationClock::hz * impact;
        while (remaining > 0.0) {
            double step = std::min(remaining, radius);
            remaining -= step;
            rng = 1664525u * rng + 1013904223u;
            double angle = double(rng >> 8) * (2.0 * std::numbers::pi / 16777216.0);
            auto inwardStep = [&](Vec2d axis) {
                return offsetPx + axis * (Dot(axis, offsetPx) > 0.0 ? -step : step);
            };
            Vec2d direction{std::cos(angle), std::sin(angle)};
            Vec2d next = inwardStep(direction);
            // With step <= radius, an inward turn within 60 degrees always fits.
            // One of two perpendicular axes is within 45 degrees of the center.
            if (Dot(next, next) > radius * radius) next = inwardStep({-direction.y, direction.x});
            offsetPx = next;
        }
    }

private:
    Vec2d offsetPx{};
    int radiusPx{DefaultRadiusPx};
    uint32_t rng{32997u};
    int elapsedTicks{};
    float impact{};
};

// Converts CameraShake's design-pixel offset (same units as the UI) into a
// world-space camera offset. Enlarging the window scales displayScale and the
// world zoom together, so the shake keeps its visual proportion instead of
// weakening; smaller ships and zoomed-out views still attenuate it.
struct CameraShakeView {
    double worldScale{1.0};         // world cells -> screen pixels
    double windowHeight{1.0};       // physical window height in pixels
    double shipScreenLengthPx{1.0}; // ship.LengthCells() * worldScale
    double displayScale{1.0};       // GameBase::scale: design pixels -> physical pixels
    double shipSizeAtten{1.0};      // 1x ship = 1, larger ships weaker
    double visibilityAtten{1.0};    // fades as the ship leaves the screen

    double DisplayAtten() const {
        double referencePx = std::max(1.0, windowHeight / 12.0);
        return std::clamp(shipScreenLengthPx / referencePx, 0.0, 1.0);
    }

    double WorldPerDesignPixel() const {
        return shipSizeAtten * DisplayAtten() * visibilityAtten * displayScale / worldScale;
    }
};

} // namespace terraex2
