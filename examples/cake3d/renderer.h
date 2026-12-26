#pragma once

#include <memory>

namespace cake {

struct FrameChanges;
struct Hud;
struct SceneAssets;
struct Simulation;

class Renderer {
    struct Impl;
    std::unique_ptr<Impl> impl;

  public:
    Renderer();
    ~Renderer();
    void Init(SceneAssets& assets);
    void Resize(int width, int height);
    void Update(Simulation const& sim, FrameChanges changes);
    void Draw(Hud const& hud) const;
};

} // namespace cake
