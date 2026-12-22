#pragma once
#include "simulation.h"
#include "xx_dx12.h"
#include <memory>

namespace cake {
struct Screen {
    float width{}, height{}, focus = 11.055f, aperture{};
    float dockX{}, dockY{}, dockHalf{}, dockRadius{};
    float resetX{}, expandX{}, toolY{}, toolRadius{};
    float opacity = 1, boot = 1, pulse = 1, scale = 1;
};
enum class Button { None, Reset, Expand, Shake, Scoop, Orbit };
struct Hud {
    Hud();
    ~Hud();
    void resize(int w, int h, float dpi);
    Button hit(float x, float y) const;
    void update(Simulation const& sim, bool ready, bool full, double dt);
    void reveal();
    bool hidden() const;
    Button hot{}, pressed{}, focus{};
    Screen screen;
    xx::DX12Texture texture;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace cake
