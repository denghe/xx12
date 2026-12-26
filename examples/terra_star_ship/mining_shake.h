#pragma once
#include "ship.h"
#include "xx_shaker.h"

namespace terra_star {

struct MiningShake {
    void Tick(Ship::Impact impact, uint64_t tick) {
        // Shaker speed is distance per update. Advance it at the same 120 Hz
        // as the contacts, including intermediate ticks on a slow frame.
        float now = float(tick * SimulationClock::step);
        float radius = impact.destroyed ? 3.5f : impact.hit ? 1.25f : 0.f;
        bool hardContact = impact.speedLost >= 3.;
        if (hardContact && !wasInContact) {
            radius = std::max(radius, 1.f + 4.f * float(impact.speedLost / Ship::speed));
        }
        wasInContact = hardContact;
        // A seam can hit several cells at once. Use the strongest pulse,
        // without adding radii or cutting a heavy impact short with a tap.
        if (radius > 0) {
            if (now >= shaker.endtime) shaker = {};
            if (radius >= shaker.radius) shaker.Shake(radius, radius * .5f, now + .09f + .02f * radius);
        }
        previous = current;
        shaker.Update(random, now);
        current = shaker.offset * std::clamp((shaker.endtime - now) / .06f, 0.f, 1.f);
    }

    xx::Camera ForRendering(xx::Camera camera, double fraction) const {
        // Radius is in screen pixels. Fade to zero when viewing the star chart.
        float strength = std::clamp((Universe::tile * camera.scale - 4.f) / 44.f, 0.f, 1.f);
        auto pixels = previous + (current - previous) * fraction;
        camera.SetOriginal(camera.original + pixels * (strength * camera._1_scale));
        return camera;
    }

private:
    xx::Shaker shaker;
    xx::Rnd random;
    xx::XY previous{}, current{};
    bool wasInContact{};
};

} // namespace terra_star
