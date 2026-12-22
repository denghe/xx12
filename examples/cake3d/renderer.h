#pragma once
#include "hud.h"

namespace cake {
class Renderer {
    struct Impl;
    std::unique_ptr<Impl> impl;

  public:
    Renderer();
    ~Renderer();
    void init(Set& set);
    void resize(int width, int height);
    void update(Simulation& sim, bool changed);
    void draw(Hud const& hud) const;
};
} // namespace cake
