#pragma once
#include "ship.h"

namespace terra_star {

struct MiningCamera : xx::Camera {
    // A pan, zoom or Home takes precedence until the mouse moves again.
    void Place(xx::XY center, Ship const& ship, xx::XY mouse) {
        SetOriginal(center);
        previous = center;
        cursor = mouse;
        aim.reset();
        lead = goal = (center - xx::XY(ship.FollowPosition() * Universe::tile)) * scale;
    }

    xx::XY AimPoint(xx::XY mouse) const {
        return aim && mouse == cursor ? *aim : ToLogicPos(mouse);
    }

    void Tick(Ship const& ship, Universe const& world, xx::XY window, xx::XY mouse, bool look, bool aiming) {
        previous = original;
        auto anchor = xx::XY(ship.FollowPosition() * Universe::tile);
        auto half = window * .5f;
        auto delta = mouse - half;
        float edge = std::max(std::abs(delta.x) / half.x, std::abs(delta.y) / half.y);
        constexpr float travel = .64f; // leave 18% on either side of the ship
        // Pin the drill destination in world space while the cursor rests.
        // Only the outer strip requests continuous travel with the camera.
        bool newAim = aiming && !aim;
        if (aiming && edge <= travel) aim = AimPoint(mouse);
        else aim.reset();
        if (look) {
            if (mouse != cursor || newAim) {
                cursor = mouse;
                // Keep a nonzero slope at the center. When pointing back at
                // the displaced hull, ease the offset down to zero there too.
                float gain = .35f + .65f * edge*edge * (3 - 2*edge);
                // At the window edge always give the full view, even on a
                // quick sweep from the opposite edge across the hull.
                float reach2 = std::min(delta.Mag2(), (half * (1.f-edge)).Mag2());
                float gap2 = (mouse - ToScreenPos(anchor)).Mag2();
                if (gap2 < reach2) gain *= std::sqrt(gap2 / reach2);
                goal = delta * (travel * gain);
            }
            // Smooth in screen pixels so zoom and large world coordinates
            // don't change the response or round away small movements.
            static const float blend = float(1 - std::exp(-12 * SimulationClock::step));
            auto remaining = goal - lead;
            lead = remaining.Mag2() < .01f ? goal : lead + remaining * blend;
        }
        // Don't look past the last tile. When already next to a boundary,
        // allow the ship to remain centered and look back into the world.
        auto bound = [&](float bias, float pos, float h, int cells) {
            return std::clamp(bias, std::min(0.f, h - pos * scale),
                              std::max(0.f, (cells * Universe::tile - pos) * scale - h));
        };
        lead.x = bound(lead.x, anchor.x, half.x, world.size.x);
        lead.y = bound(lead.y, anchor.y, half.y, world.size.y);
        SetOriginal(anchor + lead * _1_scale);
    }

    xx::Camera Interpolate(double fraction) const {
        xx::Camera view = *this;
        view.SetOriginal(previous + (original - previous) * fraction);
        return view;
    }

private:
    xx::XY previous{}, cursor{}, lead{}, goal{};
    std::optional<xx::XY> aim;
};

} // namespace terra_star
