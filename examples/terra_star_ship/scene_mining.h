#pragma once
#include "game.h"

namespace terra_star {

struct LoadingBar {
    static constexpr std::string_view steps[]{"打开存档", "等待保存", "读取区块", "生成地形",
                                              "压缩区块", "写入区块", "提交存档", "绘制星图", "完成"};
    static_assert(std::size(steps) == LoadProgress::Complete + 1);
    xx::BMText heading, percentage, step, elapsed;
    xx::XY center, track, left, fill, tip, skyScale;
    xx::RGBA8 accent;
    LoadProgress::Status shown{};
    float unit{};
    int seconds{};

    void Layout(Game& game);
    void Update(WorldSession const& session);
    void Draw(xx::Shader_Quad& q, xx::Texture& stars) const;
};

struct BrushSize {
    int radius = 1, direction{}, startRadius{};
    double pressedAt{};
    void Update(int dir, double now);
};

struct SceneMining final : GameScene {
    void Init();
    void OnEscape() override;
    void OnMouseWheel(double, double steps) override;
    void Layout() override;
    bool BeginFrame() override;
    void Tick() override;
    void PrepareFrame(double fraction) override;
    void DrawContent() override;

private:
    WorldSession& session = game.session;
    Universe& world = session.world;
    View& view = session.view;
    Ship ship;
    LoadingBar loadingBar;
    xx::Camera camera;
    xx::XY previousMouse{}, brushCenter{}, drive{};
    BrushSize brushSize;
    DigCircle lastDig{};
    xx::Shared<xx::Label> label, shortcuts;
    xx::XY labelPos{}, labelSize{}, shortcutPos{}, shortcutSize{};
    uint64_t miningTicks{};
    float ringRadius{}, ringInner{}, outlineInner{}, started{}, nextSave{};
    bool followShip{}, fitChart{}, dragging{}, digging{}, showBrush{}, outside{};
    bool fly{}, drill{}, brushArmed{};
    int resizeBrush{}, displayedRadius{}, nextGiant{}, hoveredGiant = -1;
    Cell hovered = vacuum;
    uint16_t hoveredHealth{};

    void Load(bool rebuild);
    void StartFlight();
    bool Save(bool wait);
    void UpdateLabel();
    float LimitZoom(float zoom) const;
    void SetView(xx::XY center, float zoom, bool follow = false);
    void Home();
    void Giant();
    void TickBrush();
    void PrepareBrush(xx::Camera const& renderCamera);
};

} // namespace terra_star
