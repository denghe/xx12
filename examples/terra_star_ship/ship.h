#pragma once

#include "universe.h"
#include "xx_camera.h"
#include "xx_gamebase.h"

namespace terra_star {

// A two-cell drilling craft. Its logical position is in map-cell coordinates.
struct Ship {
    static constexpr float speed = 18.f;

    xx::XY position{};
    xx::XY facing{1, 0};
    bool drilling{};
    bool movedThisFrame{};

    // Draw data is prepared during Update and only submitted by Draw.
    xx::XY drawCenter{}, drawNose{}, drawBodySize{};
    float drawAngle{}, drawDrillRadius{};

    void Reset();
    void Update(Universe& world, xx::GameBase const& game, bool enabled);
    void PrepareDraw(xx::Camera const& camera);
    void Draw() const;

private:
    static xx::XY Cardinal(xx::XY input, xx::XY fallback);
    static void DrillFootprint(Universe& world, xx::XY center, xx::XY facing);
};

} // namespace terra_star
