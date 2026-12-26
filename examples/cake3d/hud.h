#pragma once

#include "xx_dx12.h"
#include "xx_math3d.h"
#include <memory>

namespace cake {

struct Simulation;

struct ScreenConstants {
    static constexpr float defaultFocus = 11.055f;
    DirectX::XMFLOAT2 size{};
    float focus = defaultFocus, aperture{};
    xx::Float4 dock{}, tools{};
    float opacity = 1, boot = 1, pulse = 1, scale = 1;
};

enum class Button { None, Reset, Expand, Shake, Scoop, Orbit, Count };

struct Hud {
    Hud();
    ~Hud();
    void Resize(int w, int h, float dpi);
    Button Hit(float x, float y) const;
    void Update(Simulation const& sim, bool ready, bool full, double dt);
    void Reveal();
    void CycleFocus(bool backwards);
    bool Hidden() const;
    Button hot{}, pressed{}, focus{};
    ScreenConstants screen;
    xx::DX12Texture texture;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace cake
