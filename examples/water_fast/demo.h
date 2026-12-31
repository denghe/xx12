#pragma once
#include "coast.h"
#include <memory>

namespace water {
struct Camera {
    View preset = View::Reef;
    V3 target{}, eye{};
    double yaw{}, pitchAngle{}, distance{}, zoom = 1.;
    void set(View view);
    void orbit(float dx, float dy);
    void wheel(double delta);
    void update();
    bool pick(V2 screen, double level, V2& result, Matrix const& transform = identity) const;
    DirectX::XMMATRIX view() const;
    static DirectX::XMMATRIX projection();
};

struct Toolbar {
    struct State {
        int view{}, tide{}, hover = -1, pressed = -1;
        bool night{}, playing{}, visible = true, hint{}, chinese{};
        bool operator==(State const&) const = default;
    } state;
    struct Paint;
    std::unique_ptr<Paint> paint;
    xx::Texture texture;
    double hoverTime{};
    Toolbar();
    ~Toolbar();
    void resize(int w, int h);
    int hit(V2 p) const;
    void update(double dt, int hover);
};

enum class RenderMode { Quality, Fast, Performance, Overlay };

struct Renderer {
    struct Impl;
    std::unique_ptr<Impl> impl;
    Renderer();
    ~Renderer();
    void setup(Coast const& coast, RenderMode mode = RenderMode::Quality);
    void resize(int w, int h);
    void update(Coast const& coast, Camera const& camera, double time, double lightBlend);
    // Overlay needs the same view/projection as the existing opaque geometry.
    void updateWater(Coast const& coast, DirectX::XMMATRIX view, DirectX::XMMATRIX projection, double time);
    // Draws onto the current colour + standard depth attachments without clearing.
    void drawWater(Coast const& coast) const;
    void draw(Coast const& coast, Toolbar const& toolbar, int x, int y) const;
};
} // namespace water
