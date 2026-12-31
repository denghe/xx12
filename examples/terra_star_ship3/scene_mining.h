#pragma once
#include "game.h"
#include "minimap.h"
#include "mining_camera.h"
#include "mining_pointer.h"
#include "mining_shake.h"
#include "tile_debris.h"
#include "ui_slider_row.h"
#include "xx_ui_dropdownlist.h"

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

struct TestRoom {
    explicit TestRoom(xx::XY window);
    explicit TestRoom(PlanetDesign const& design);
    Universe world;
    PlanetDesign const* planet{};
    xx::Shared<xx::DropDownList> materials;
    xx::Shared<xx::Label> current;
    xx::Node* panel{};
    xx::XY borderOrigin{}, borderSize{};
    struct Caption { int x, y; xx::BMText name; };
    std::vector<Caption> captions;

    void BuildControls(Game& game, xx::Node& root, std::function<void()> submit, std::function<void()> back);
    void Fill();
    void PrepareCaptions(xx::Camera const& camera);
    void DrawCaptions() const;
    bool UsingControls(xx::XY mouse) const;
    void ScrollList(double steps);
    float FitZoom(Game const& game) const;
};

struct SceneMining : GameScene {
    SceneMining() = default;
    void Init();
    void OnEscape() override;
    void OnMouseWheel(double, double steps) override;
    void Layout() override;
    bool BeginFrame() override;
    void Tick() override;
    void PrepareFrame(double fraction) override;
    void DrawContent() override;

protected:
    explicit SceneMining(std::in_place_t) : room(std::in_place, game.windowSize) {}
    struct PlanetTrial {};
    explicit SceneMining(PlanetTrial) : room(std::in_place, game.planetEditor->document.Current()) {}

private:
    std::optional<TestRoom> room;
    WorldSession& session = game.session;
    Universe& world = room ? room->world : session.world;
    View& view = session.view;
    Ship ship;
    LoadingBar loadingBar;
    MiningCamera camera;
    MiningShake shake;
    TileDebris debris;
    TreasureFlight treasureFlight;
    Minimap minimap;
    xx::XY previousMouse{}, brushCenter{};
    BrushSize brushSize;
    xx::Shared<MiningPointer> pointer;
    xx::Shared<xx::Label> label, shortcuts, fractureStatus;
    xx::Node* collisionToggle{};
    xx::Node* ghostVisionToggle{};
    xx::Node* minimapZoomToggle{};
    xx::Node* minimapCenterToggle{};
    xx::Node* crtToggle{};
    xx::Node* fracturePanel{};
    std::array<SliderRow, std::size(fractureSettings)> fractureRows;
    xx::XY labelPos{}, labelSize{}, shortcutPos{}, shortcutSize{};
    uint64_t miningTicks{};
    uint64_t displayedCargo{};
    double displayedShipScale = -1., displayedScreenScale = -1.;
    float ringRadius{}, ringInner{}, outlineInner{}, started{}, nextSave{};
    bool followShip{}, fitChart{}, dragging{}, showBrush{}, outside{};
    bool fly{}, usePointer{}, drill{}, ghost{}, tracking{}, minimapDrag{};
    bool viewLocked{}, viewportRevealed{}, showCollisionBoxes{}, fracturePanelOpen{};
    float revealedRect[4]{};
    int resizeBrush{}, displayedRadius{}, nextGiant{}, hoveredGiant = -1;
    Cell hovered = vacuum;
    uint16_t hoveredHealth{};

    void Load(bool rebuild);
    bool Ready() const { return room || session.ready; }
    bool Loading() const { return !room && session.Loading(); }
    void StartFlight();
    bool Save(bool wait);
    void UpdateLabel();
    float LimitZoom(float zoom) const;
    float ChartZoom() const;
    void ApplyView(xx::XY center, float zoom, bool follow);
    void SetView(xx::XY center, float zoom, bool follow = false);
    void ShowMap();
    void Home();
    void Giant();
    void LocateCustomPlanet();
    void SyncShipPose();
    void SyncViewState();
    void BuildFracturePanel();
    void ToggleFracturePanel();
    void SyncFracturePanel(std::string_view message);
    void RevealScreenFog();
    void PrepareBrush(xx::Camera const& renderCamera);
};

struct SceneTestRoom final : SceneMining {
    SceneTestRoom() : SceneMining(std::in_place) {}
};

struct ScenePlanetTrial final : SceneMining {
    ScenePlanetTrial() : SceneMining(PlanetTrial{}) {}
};

} // namespace terra_star
