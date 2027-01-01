#include "scene_mining.h"
#include "scene_menu.h"
#include "scene_planet_editor.h"
#include "scene_ship_lab.h"
#include "xx_ui_button.h"
#include "xx_ui_label.h"

namespace terra_star {
using namespace xx::literals;
constexpr int T = Universe::tile;

namespace {
// A compact styled checkbox: dark HUD panel, square box and hand-drawn tick.
struct HudToggle final : xx::ButtonBase {
    bool checked{};
    std::function<void(bool)> onToggle;

    void Click() override {
        if (!enabled) return;
        checked = !checked;
        if (onToggle) onToggle(checked);
    }

    void Draw() override {
        auto& q = xx::GameBase::instance->Quad();
        float s = worldScale.x;
        xx::XY full = worldSize;
        bool hot = focused || pressedInScissor;
        xx::RGBA8 border = checked ? xx::RGBA8{91,222,250,240}
            : hot ? xx::RGBA8{126,198,228,230} : xx::RGBA8{53,95,119,195};
        q.DrawRoundRect(worldMinXY, full, 6.f*s, {5,14,29,228}, 1.5f*s, border, {0,0});
        float box = 20.f*s;
        xx::XY boxPos = worldMinXY + xx::XY{13.f*s, (full.y-box)*.5f};
        q.DrawRoundRect(boxPos, {box, box}, 4.f*s,
            checked ? xx::RGBA8{18,86,112,255} : xx::RGBA8{8,22,37,255},
            1.8f*s, checked ? xx::RGBA8{91,222,250,255} : xx::RGBA8{104,148,176,235}, {0,0});
        if (checked) {
            auto drawLine = [&](xx::XY a, xx::XY b) {
                auto d = b - a;
                float length = std::hypot(d.x, d.y);
                q.DrawRoundRect((a+b)*.5f, {length, 2.8f*s}, 1.4f*s,
                    {226,251,255,255}, 0, {}, {.5f,.5f}, std::atan2(d.y, d.x));
            };
            drawLine(boxPos + xx::XY{4.5f*s, 10.5f*s}, boxPos + xx::XY{8.6f*s, 14.5f*s});
            drawLine(boxPos + xx::XY{8.6f*s, 14.5f*s}, boxPos + xx::XY{15.5f*s, 5.2f*s});
        }
    }
};
}

void LoadingBar::Layout(Game& game) {
    auto window = game.windowSize;
    center = window * .5f;
    skyScale = window / game.session.view.stars.size;
    unit = std::min({window.x / 720.f, window.y / 240.f, std::max(1.f, window.y / 720.f)});
    track = xx::XY{600, 24} * unit;
    left = center - xx::XY{296 * unit, 0};
    accent = game.session.rebuilding ? Theme::gold : Theme::cyan;
    heading.SetEx(game.uiDefaults.font, game.session.rebuilding ? "正在重建星域" : "正在加载星域",
                  center - xx::XY{300, 50} * unit, 34 * unit, Theme::text, {0,.5f});
    seconds = -1;
    shown.percent = -1;
    Update(game.session);
}

void LoadingBar::Update(WorldSession const& session) {
    auto duration = std::chrono::steady_clock::now() - session.started;
    int now = int(std::chrono::duration_cast<std::chrono::seconds>(duration).count());
    if (seconds != now) {
        seconds = now;
        elapsed.SetEx(heading.bmf, std::format("已用时 {} 秒", seconds),
                      center + xx::XY{300, 42} * unit, 19 * unit, Theme::muted, {1,.5f});
    }
    auto status = session.progress.Get();
    if (status == shown) return;
    if (status.stage != shown.stage || shown.percent < 0)
        step.SetEx(heading.bmf, steps[status.stage], center + xx::XY{-300, 42} * unit,
                   21 * unit, 0xc7e1f5_rgb, {0,.5f});
    shown = status;
    percentage.SetEx(heading.bmf, std::format("{}%", status.percent), center + xx::XY{300,-50} * unit,
                     38 * unit, accent, {1,.5f});
    fill = xx::XY{592 * status.percent / 100.f, 16} * unit;
    tip = left + xx::XY{fill.x - std::min(fill.x,fill.y) * .5f, 0};
}

void LoadingBar::Draw(xx::Shader_Quad& q, xx::Texture& stars) const {
    q.DrawTilingOffset(&stars, stars.Rect(), {}, 0, skyScale, skyScale, {}, 0, .65f);
    q.DrawRoundRect(center, track, 12 * unit, 0x132940_rgb, unit, 0x416382_rgb);
    if (fill.x > 0) {
        q.DrawRoundRect(left, fill, 8 * unit, accent, 0, {}, {0,.5f});
        q.DrawGlow(tip, 36 * unit, accent, 3.f, 0.f, .65f);
        q.DrawGlow(tip, 11 * unit, 0xffffff_rgb, 1.5f);
    }
    heading.DrawCached();
    percentage.DrawCached();
    step.DrawCached();
    elapsed.DrawCached();
}

void BrushSize::Update(int dir, double now) {
    if (direction != dir) {
        direction = dir;
        startRadius = radius;
        pressedAt = now;
    }
    if (!dir) return;
    // One immediate step, then a slow linear start plus cubic acceleration.
    constexpr int limit = DigCircle::maxRadius, fineSteps = 32;
    double t = std::clamp((now-pressedAt) / 10., 0., 1.);
    int steps = 1 + int(fineSteps*t + (limit-1-fineSteps)*t*t*t);
    radius = std::clamp(startRadius + dir*steps, 0, limit);
}

void SceneMining::Init() {
    ship.atlas = game.shipAtlas;
    ship.tuning = game.saved;
    ui.Emplace()->InitRoot();
    pointer = ui->Make<MiningPointer>();
    pointer->InitDerived<MiningPointer>(0, {}, {0,1});
    ship.ghostExpandsVision = game.ghostExpandsVision;
    if (!room) {
        auto& toggle = *ui->Make<HudToggle>();
        toggle.checked = showCollisionBoxes;
        toggle.onToggle = [this](bool value) {
            showCollisionBoxes = value;
            ship.showCollisionBoxes = value;
        };
        toggle.Init(5, {0,0}, {0,0}, {210, 40});
        auto& toggleLabel = *toggle.Make<xx::Label>();
        toggleLabel.Init(6, {44, 20}, {0,.5f}, 16, Theme::text, 1.55f).SetText("显示碰撞盒");
        collisionToggle = &toggle;
        pointer->overlayControls = xx::WeakFromThis(collisionToggle);
        auto& ghostToggle = *ui->Make<HudToggle>();
        ghostToggle.checked = ship.ghostExpandsVision;
        ghostToggle.onToggle = [this](bool value) {
            game.ghostExpandsVision = ship.ghostExpandsVision = value;
        };
        ghostToggle.Init(7, {0,0}, {0,0}, {210, 40});
        auto& ghostLabel = *ghostToggle.Make<xx::Label>();
        ghostLabel.Init(8, {44, 20}, {0,.5f}, 16, Theme::text, 1.55f).SetText("幽灵模式扩大视野");
        ghostVisionToggle = &ghostToggle;
        pointer->overlayControls2 = xx::WeakFromThis(ghostVisionToggle);
        auto& mapToggle = *ui->Make<HudToggle>();
        mapToggle.checked = game.minimapIndependentZoom;
        mapToggle.onToggle = [this](bool value) {
            game.minimapIndependentZoom = value;
            minimap.SetIndependentZoom(value);
        };
        mapToggle.Init(9, {0,0}, {0,0}, {210, 40});
        auto& mapLabel = *mapToggle.Make<xx::Label>();
        mapLabel.Init(10, {44, 20}, {0,.5f}, 16, Theme::text, 1.55f).SetText("小地图独立缩放");
        minimapZoomToggle = &mapToggle;
        pointer->overlayControls3 = xx::WeakFromThis(minimapZoomToggle);
        auto& centerToggle = *ui->Make<HudToggle>();
        centerToggle.checked = game.minimapShipCentered;
        centerToggle.onToggle = [this](bool value) {
            game.minimapShipCentered = value;
            minimap.hasCenter = false;
        };
        centerToggle.Init(11, {0,0}, {0,0}, {210, 40});
        auto& centerLabel = *centerToggle.Make<xx::Label>();
        centerLabel.Init(12, {44, 20}, {0,.5f}, 16, Theme::text, 1.55f).SetText("小地图飞船居中");
        minimapCenterToggle = &centerToggle;
        pointer->overlayControls4 = xx::WeakFromThis(minimapCenterToggle);
        auto& crtSwitch = *ui->Make<HudToggle>();
        crtSwitch.checked = game.crtEnabled;
        crtSwitch.onToggle = [this](bool value) {
            game.crtEnabled = value;
        };
        crtSwitch.Init(13, {0,0}, {0,0}, {210, 40});
        auto& crtLabel = *crtSwitch.Make<xx::Label>();
        crtLabel.Init(14, {44, 20}, {0,.5f}, 16, Theme::text, 1.55f).SetText("CRT 效果");
        crtToggle = &crtSwitch;
        pointer->overlayControls5 = xx::WeakFromThis(crtToggle);
    }
    BuildFracturePanel();
    pointer->panelControls = xx::WeakFromThis(fracturePanel);
    label = Theme::Label(*ui, {26,-30}, "", 17, 0xbdf4ff_rgb);
    shortcuts = Theme::Label(*ui, {}, room ? "左键切换跟随    Shift + 左键挖掘    Home 对准飞船    M 全览    空格 加速100倍无视碰撞    TAB 碎裂"
                             : "W/S 或 LT/RT 进退    A/D 转向    左键跟随    Shift + 左键挖掘    手柄 A 钻进    空格 加速100倍无视碰撞    ~ 调节    TAB 碎裂",
                             16, 0xb6cce4_rgb, {1,.5f});
    if (room) {
        room->BuildControls(game, *ui, [this] { StartFlight(); }, [this] { OnEscape(); });
        pointer->controls = xx::WeakFromThis(room->panel);
        StartFlight();
    } else if (!ship.atlas) {
        started = game.time;
        Layout();
    } else if (game.rebuildWorld) {
        game.rebuildWorld = false;
        Load(true);
    } else if (session.ready) StartFlight();
    else Load(false);
}

void SceneMining::Load(bool rebuild) {
    game.failed = dragging = showBrush = outside = fly = minimapDrag = viewLocked = viewportRevealed = false;
    minimap.Reset();
    pointer->CancelStroke();
    nextGiant = 0;
    hovered = vacuum;
    hoveredGiant = -1;
    try {
        // A rebuild must replace even a finished or in-flight startup preload.
        if (rebuild || !session.Loading()) session.Start(rebuild);
    } catch (std::exception const& e) {
        game.CoutN(e.what());
        game.failed = true;
        started = game.time;
    }
    Layout();
}

void SceneMining::StartFlight() {
    started = game.time;
    nextSave = started + 5;
    if (room) {
        room->Fill();
        ship.Spawn(world);
    } else if (world.shipPose.valid) {
        // Resume at the pose saved when the scene last exited / autosaved.
        // The launch area was already cut on the first spawn, so only ensure
        // the restored location has its fog and chunk generated.
        Ship::Pose saved{{world.shipPose.x, world.shipPose.y}, world.shipPose.heading, world.shipPose.scale};
        ship.Spawn(world, saved);
    } else {
        ship.Spawn(world);
    }
    if (!room) SyncShipPose();
    minimap.Reset();
    if (!room && world.viewState.valid)
        minimap.independentReduction = std::clamp(float(world.viewState.minimapReduction),
                                                  Minimap::minReduction, Minimap::maxReduction);
    minimap.independentZoom = game.minimapIndependentZoom;
    if (minimap.independentZoom) minimap.reduction = minimap.independentReduction;
    shake = {};
    debris = {};
    treasureFlight = {};
    ResetClock();
    miningTicks = 0;
    pointer->following = tracking = showBrush = dragging = ghost = minimapDrag = viewLocked = viewportRevealed = false;
    pointer->CancelStroke();
    brushSize.Update(0, 0);
    if (room && !room->planet) {
        ShowMap();
    } else {
        // Restore the last mouse-wheel zoom (clamped again in SetView for the
        // current viewport) or start at the default near view.
        float zoom = world.viewState.valid ? float(world.viewState.zoom) : 48.f/T;
        SetView(ship.FollowPosition() * T, zoom, true);
    }
    Layout();
    PrepareFrame(0);
}

bool SceneMining::Save(bool wait) {
    bool failed = false;
    try { session.Save(wait); }
    catch (std::exception const& e) { game.CoutN(e.what()); failed = true; }
    if (failed != game.failed) {
        game.failed = failed;
        UpdateLabel();
    }
    nextSave = game.time + 5;
    return !failed;
}

void SceneMining::BuildFracturePanel() {
    constexpr float panelWidth = 452, panelHeight = 640;
    auto& panel = game.theme.Panel(*ui, {0,0}, {panelWidth, panelHeight});
    fracturePanel = &panel;
    auto& form = panel.Make<xx::Node>()->Init(2, {28,0});
    Theme::Label(form, {0,38}, "碎裂特效", 26);
    fractureStatus = Theme::Label(form, {396,38}, "已载入", 16, Theme::muted, {1,.5f});
    float y = 48;
    std::string_view group;
    for (size_t i = 0; i < fractureRows.size(); ++i) {
        auto& def = fractureSettings[i];
        bool crack = def.group == "裂痕";
        if (group != def.group) {
            group = def.group;
            y += 41;
            Theme::Label(form, {0,y}, group, 19, crack ? Theme::gold : Theme::cyan);
        }
        y += 31;
        auto& slot = def.get(game.fracture);
        fractureRows[i].Init(form, y, def.caption, slot, def.range,
            crack ? game.theme.drill : game.uiDefaults.slider,
            [this] {
                view.ResetFractures();
                SyncFracturePanel("已修改");
            });
    }
    auto& theme = game.theme;
    theme.Button(form, {54,590}, {96,42}, "保存", true).onClicked = [this] {
        try {
            game.fracture.Save(game.fractureSettingsPath);
            SyncFracturePanel("已保存");
        } catch (std::exception const& e) {
            game.CoutN(e.what());
            SyncFracturePanel("保存失败");
        }
    };
    theme.Button(form, {191,590}, {126,42}, "恢复默认").onClicked = [this] {
        game.fracture = FractureSettings{};
        view.ResetFractures();
        SyncFracturePanel("默认参数 / 未保存");
    };
    theme.Button(form, {333,590}, {96,42}, "关闭").onClicked = [this] {
        ToggleFracturePanel();
    };
    SyncFracturePanel("已载入");
    panel.SetVisibleRecursive(false);
}

void SceneMining::SyncFracturePanel(std::string_view message) {
    for (auto& row : fractureRows) row.Sync();
    if (fractureStatus) fractureStatus->SetText(message);
}

void SceneMining::ToggleFracturePanel() {
    fracturePanelOpen = !fracturePanelOpen;
    if (fracturePanel) fracturePanel->SetVisibleRecursive(fracturePanelOpen);
    if (room && room->panel) room->panel->SetVisibleRecursive(!fracturePanelOpen);
    if (fracturePanelOpen) {
        viewLocked = false;
        pointer->following = false;
        pointer->CancelStroke();
        tracking = dragging = showBrush = false;
    } else {
        view.ResetFractures();
    }
}

void SceneMining::OnEscape() {
    if (fracturePanelOpen) {
        ToggleFracturePanel();
        return;
    }
    if (room && room->planet) {
        SwitchTo<ScenePlanetEditor>();
        return;
    }
    if (room && room->materials->IsOpen()) {
        room->materials->CloseList();
        return;
    }
    if (!room && session.ready && !Save(true)) {
        dragging = showBrush = false;
        pointer->CancelStroke();
        dialog.Show(game.theme, "保存失败", "请检查磁盘和目录。返回菜单？", "返回", [this] { SwitchTo<SceneMenu>(); });
        return;
    }
    SwitchTo<SceneMenu>();
}

void SceneMining::Layout() {
    ui->visible = !Loading();
    if (Loading()) {
        loadingBar.Layout(game);
        return;
    }
    if (Ready()) {
        if (fitChart) {
            if (room) ApplyView(xx::XY(world.size) * (T*.5f), LimitZoom(0), false);
            else ApplyView(xx::XY(world.size) * (T*.5f), ChartZoom(), false);
        } else {
            SetView(camera.original, camera.logicScale, followShip);
        }
    }
    float scale = Theme::Scale(game.windowSize);
    pointer->enabled = Ready() && ship.atlas;
    pointer->size = game.windowSize/scale;
    if (collisionToggle) collisionToggle->position = {24, 24-pointer->size.y};
    if (ghostVisionToggle) ghostVisionToggle->position = {24, 70-pointer->size.y};
    if (minimapZoomToggle) minimapZoomToggle->position = {24, 116-pointer->size.y};
    if (minimapCenterToggle) minimapCenterToggle->position = {24, 162-pointer->size.y};
    if (crtToggle) crtToggle->position = {24, 208-pointer->size.y};
    if (fracturePanel) fracturePanel->position = {pointer->size.x*.5f, -pointer->size.y*.5f};
    if (room) {
        float left = collisionToggle ? collisionToggle->position.x + collisionToggle->size.x + 8 : 24;
        room->panel->position = {std::max(pointer->size.x*.5f, left + room->panel->size.x*.5f), 36-pointer->size.y};
    }
    shortcuts->position = {game.windowSize.x/scale-24, -30};
    ui->Resize({0,game.windowSize.y}, scale);
    shortcutPos = shortcuts->worldMinXY - xx::XY{13,7}*scale;
    shortcutSize = shortcuts->worldSize + xx::XY{26,14}*scale;
    UpdateLabel();
}

void SceneMining::UpdateLabel() {
    displayedRadius = brushSize.radius;
    displayedShipScale = ship.scale;
    displayedScreenScale = camera.logicScale;
    std::string text;
    if (!view.stars.texture) text = "terra_star_ship3.bc7 素材缺失或损坏";
    else if (!ship.atlas) text = "miner07-blender.png 素材缺失或损坏";
    else if (!room && session.rebuilding) text = "重建星域失败";
    else if (!room && game.failed) text = session.ready ? "保存失败 / 请检查磁盘和目录" : "无法打开星域 / 请检查存档和版本";
    else {
        auto material = outside ? "域外虚空" : hovered == vacuum ? "真空"
                      : hovered == terra::Cave ? "地表" : terra::materials[hovered].name;
        if (showBrush) {
            text = brushSize.radius ? std::format("挖掘   半径 {} 格", brushSize.radius) : "挖掘   单格";
            if (brushSize.radius == DigCircle::maxRadius) text += " (最大)";
        } else text = tracking ? "钻尖跟随" : "手动驾驶";
        text += std::format("    /    飞船 x{:.3g} ({:.2f} 格)", ship.scale, ship.LengthInCells());
        text += std::format("    /    屏幕 x{:.3g}", double(camera.logicScale) / (48.0 / double(T)));
        text += std::format("    /    {}", material);
        if (!terra::Empty(hovered)) text += std::format("   HP {}/{}", hoveredHealth, Universe::MaxHealth(hovered));
        if (hoveredGiant >= 0) {
            text += std::format("    /    {}", Body::names[hoveredGiant]);
            if (hovered != terra::Cave) text += "  可挖至地表";
        }
    }
    if (Ready() && !game.failed) {
        displayedCargo = world.cargo.total;
        if (HasTreasure(hovered) && !outside)
            text += std::format("    /    已收集 {}", world.cargo.counts[hovered]);
        else if (displayedCargo) text += std::format("    /    货舱 {}", displayedCargo);
    }
    label->SetText(text);
    labelPos = label->worldMinXY - xx::XY{13,7}*ui->scale;
    labelSize = label->worldSize + xx::XY{26,14}*ui->scale;
    shortcuts->visible = Ready() && labelPos.x + labelSize.x + 20 < shortcutPos.x;
}

float SceneMining::LimitZoom(float zoom) const {
    auto [minZoom, maxZoom] = Ship::ZoomLimits(game.size.y, ship.scale);
    if (room) {
        // The test room keeps its fit-to-room lower bound, bounded above by
        // the same zoom-in limit as the world.
        float fit = room->FitZoom(game);
        return std::clamp(zoom, fit, std::max(fit, maxZoom));
    }
    return std::clamp(zoom, minZoom, maxZoom);
}

float SceneMining::ChartZoom() const {
    return .9f * std::min(game.size.x, game.size.y) / (Universe::width*T);
}

void SceneMining::ApplyView(xx::XY center, float zoom, bool follow) {
    camera.Init(game.scale, zoom);
    auto half = game.windowSize * (.5f * camera._1_scale);
    auto limit = [](float pos, float h, int cells) {
        // Expose up to 18% of the viewport beyond an edge.
        float middle = cells * (T*.5f);
        float range = std::max(0.f, middle-h);
        float travel = range + std::min(range, h*.36f);
        return std::clamp(pos, middle-travel, middle+travel);
    };
    camera.offset = -half;
    // An explicit ship lock must also center ships near the map boundary.
    if (!follow) center = {limit(center.x, half.x, world.size.x), limit(center.y, half.y, world.size.y)};
    camera.Place(center, ship, game.mousePos);
    followShip = follow;
    if (!follow) pointer->lastDig.reset();
}

void SceneMining::SetView(xx::XY center, float zoom, bool follow) {
    fitChart = false;
    ApplyView(center, LimitZoom(zoom), follow);
    SyncViewState();
}

void SceneMining::SyncViewState() {
    if (room || !Ready()) return;
    auto& state = world.viewState;
    double zoom = state.valid ? state.zoom : double(48.f / T);
    if (!fitChart) zoom = camera.logicScale;
    double reduction = double(minimap.independentReduction);
    if (state.valid && state.zoom == zoom && state.minimapReduction == reduction) return;
    state.valid = true;
    state.zoom = zoom;
    state.minimapReduction = reduction;
    ++state.revision;
}

void SceneMining::ShowMap() {
    fitChart = true;
    if (room) ApplyView(xx::XY(world.size) * (T*.5f), LimitZoom(0), false);
    else ApplyView(xx::XY(world.size) * (T*.5f), ChartZoom(), false);
}

void SceneMining::Home() {
    pointer->following = tracking = false;
    pointer->CancelStroke();
    SetView(ship.FollowPosition() * T, (!room || room->planet) && fitChart ? 48.f/T : camera.logicScale, true);
    UpdateLabel();
}

void SceneMining::LocateCustomPlanet() {
    try {
        PlanetRepository::SeedPlaceholders(game.session.directory);
    } catch (std::exception const& e) {
        game.CoutN(e.what());
    }
    int id = game.planetId;
    auto path = id > 0 ? PlanetRepository::FilePath(game.session.directory, id) : std::filesystem::path{};
    if (id <= 0 || !std::filesystem::exists(path)) {
        auto entries = PlanetRepository::List(game.session.directory);
        if (entries.empty()) {
            dialog.Show(game.theme, "没有星球",
                "请先在主菜单进入「星球编辑器」，在星球仓库中新建一颗星球。");
            return;
        }
        id = entries.front().id;
        path = PlanetRepository::FilePath(game.session.directory, id);
    }
    PlanetDesign design;
    try {
        design = PlanetDesign::Load(path);
    } catch (std::exception const& e) {
        game.CoutN(e.what());
        dialog.Show(game.theme, "读取失败", "星球文件损坏或无法读取。");
        return;
    }
    int chunk = world.FindClearChunk();
    if (chunk < 0) {
        dialog.Show(game.theme, "无法放置自制星球", "当前星域没有足够大的空闲区块。");
        return;
    }
    if (!world.chunks[chunk].cells) {
        Universe::Cells cells;
        design.Render(cells);
        world.InstallChunk(chunk, cells);
    }
    int ox = chunk % Universe::cols * Universe::side;
    int oy = chunk / Universe::cols * Universe::side;
    SetView({float(ox + Universe::side * .5f) * T, float(oy + Universe::side * .5f) * T}, 2.f / T);
    game.planetId = id;
    UpdateLabel();
}

void SceneMining::Giant() {
    if (world.giants.empty()) return;
    auto& b = world.bodies[world.giants[nextGiant]];
    nextGiant = (nextGiant + 1) % int(world.giants.size());
    int y = std::max(0,b.y-b.radius-b.radius/16);
    if (room) {
        while (y < b.y && world.Get(b.x,y) == vacuum) ++y;
    } else {
        // The giant is already baked. This scan only finds its exposed surface;
        // viewing it does not reveal terrain by itself.
        while (y < b.y) {
            if (world.Get(b.x,y) != vacuum) break;
            ++y;
        }
    }
    SetView({float(b.x*T),float((y+16)*T)}, 8.f/T);
}

void SceneMining::RevealScreenFog() {
    if (room || fitChart || !minimapDrag || !game.mouse[GLFW_MOUSE_BUTTON_LEFT]) {
        viewportRevealed = false;
        return;
    }
    // While right-navigating the mini-map, holding the left button uncovers
    // the main screen's world rectangle scaled 100x in width and height
    // (centred on the screen), and keeps uncovering it as the mini-map is
    // dragged. The ship itself is not moved.
    constexpr float revealScale = 100.f; // minimap-navigation reveal stays 100x the viewport
    float halfW = game.windowSize.x * (.5f * camera._1_scale) * revealScale;
    float halfH = game.windowSize.y * (.5f * camera._1_scale) * revealScale;
    float x0 = (camera.original.x - halfW) / T;
    float y0 = (camera.original.y - halfH) / T;
    float x1 = (camera.original.x + halfW) / T;
    float y1 = (camera.original.y + halfH) / T;
    if (viewportRevealed && revealedRect[0] == x0 && revealedRect[1] == y0
        && revealedRect[2] == x1 && revealedRect[3] == y1) return;
    world.RevealRect(x0, y0, x1, y1);
    revealedRect[0] = x0; revealedRect[1] = y0;
    revealedRect[2] = x1; revealedRect[3] = y1;
    viewportRevealed = true;
}

void SceneMining::SyncShipPose() {
    if (room) return;
    auto& pose = world.shipPose;
    if (pose.valid && pose.x == ship.position.x && pose.y == ship.position.y
        && pose.heading == ship.heading && pose.scale == ship.scale)
        return;
    pose.valid = true;
    pose.x = ship.position.x;
    pose.y = ship.position.y;
    pose.heading = ship.heading;
    pose.scale = ship.scale;
    ++pose.revision;
}

void SceneMining::OnMouseWheel(double, double steps) {
    if (!Ready() || dialog || (game.console && game.console->visible) || fracturePanelOpen) return;
    if (room && room->UsingControls(game.mousePos)) return room->ScrollList(steps);
    bool ctrl = game.keyboard[GLFW_KEY_LEFT_CONTROL] || game.keyboard[GLFW_KEY_RIGHT_CONTROL];
    if (ctrl) {
        if (!room) viewLocked = false;
        ship.ScaleByWheel(steps, world);
        if (!room) SyncShipPose();
        UpdateLabel();
        return;
    }
    if (!room && minimap.OnMouseWheel(game.mousePos, game.windowSize, Theme::Scale(game.windowSize), steps)) {
        SyncViewState();
        return;
    }
    if (!room) viewLocked = false;
    auto anchor = camera.ToLogicPos(game.mousePos);
    bool resume = followShip || (room && fitChart);
    float zoom = LimitZoom(camera.logicScale * std::pow(1.25f,float(steps)));
    SetView(anchor + (game.windowSize*.5f - game.mousePos)/(game.scale*zoom), zoom);
    followShip = resume && !fitChart && !camera.ToScreenPos(ship.position*T).IsOutOfEdge(game.windowSize);
}

bool SceneMining::BeginFrame() {
    if (game.runSeconds > 0 && (Ready() || game.failed) && game.time - started >= game.runSeconds) {
        game.running = false;
        return false;
    }
    if (!Ready()) {
        if (!session.Loading()) return false;
        bool wasComplete = loadingBar.shown.stage == LoadProgress::Complete;
        loadingBar.Update(session);
        if (!wasComplete && loadingBar.shown.stage == LoadProgress::Complete) return false;
        try {
            if (!session.Finish(false)) return false;
        } catch (std::exception const& e) {
            game.CoutN(e.what());
            game.failed = true;
            started = game.time;
            Layout();
            return false;
        }
        StartFlight();
        return false;
    }

    auto& keys = game.keyboard;
    bool inputBlocked = game.console && game.console->visible;
    if (Ready() && !inputBlocked && keys[GLFW_KEY_TAB].Once()) {
        ToggleFracturePanel();
        return false;
    }
    bool enabled = !inputBlocked && !fracturePanelOpen;
    if (!room && enabled && keys[GLFW_KEY_DELETE].Once()) {
        dragging = showBrush = false;
        pointer->CancelStroke();
        dialog.Show(game.theme, "重建星域？", "将替换当前星域的全部进度。此操作不可撤销。", "重建", [this] { Load(true); });
        return false;
    }
    bool controls = (room && room->UsingControls(game.mousePos))
        || (collisionToggle && collisionToggle->PosInArea(game.mousePos))
        || (ghostVisionToggle && ghostVisionToggle->PosInArea(game.mousePos))
        || (minimapZoomToggle && minimapZoomToggle->PosInArea(game.mousePos))
        || (minimapCenterToggle && minimapCenterToggle->PosInArea(game.mousePos))
        || (crtToggle && crtToggle->PosInArea(game.mousePos))
        || (fracturePanelOpen && fracturePanel && fracturePanel->PosInArea(game.mousePos));
    bool pan = enabled && !controls && game.mouse[GLFW_MOUSE_BUTTON_RIGHT];
    float uiScale = Theme::Scale(game.windowSize);
    bool overMinimap = !room && Ready() && Minimap::Contains(game.mousePos, game.windowSize, uiScale);
    // Right-press on the minimap drags the minimap; the main camera moves by
    // the same world delta. Presses outside it pan the camera as before, and
    // the minimap centre follows the camera either way.
    bool wasMinimapDrag = minimapDrag;
    if (pan && !dragging) minimapDrag = overMinimap && !fitChart;
    if (!pan) minimapDrag = false;
    if (wasMinimapDrag && !minimapDrag) {
        // Leaving minimap navigation: keep the displayed screen region exactly
        // where it is and freeze the ship. Residual minimap cursor position or
        // an enabled follow mode must not pull the camera back to the ship.
        viewLocked = true;
        followShip = false;
        pointer->following = false;
        tracking = false;
        pointer->CancelStroke();
        camera.Place(camera.original, ship, game.mousePos);
    }
    if (viewLocked) {
        bool mouseMoved = game.mousePos != previousMouse;
        bool resume = pan || mouseMoved || game.mouse[GLFW_MOUSE_BUTTON_LEFT]
            || keys[GLFW_KEY_SPACE] || keys[GLFW_KEY_HOME] || keys[GLFW_KEY_M] || keys[GLFW_KEY_G]
            || keys[GLFW_KEY_DELETE] || keys[GLFW_KEY_F5] || keys[GLFW_KEY_F]
            || game.joy.btns[GLFW_GAMEPAD_BUTTON_A];
        if (!resume) {
            auto input = Ship::DriveInput(game, std::nullopt);
            resume = input.throttle != 0 || input.steering != 0;
        }
        if (resume) viewLocked = false;
    }
    if (!room && enabled && keys[GLFW_KEY_GRAVE_ACCENT].Once()) {
        game.shipLabReturnToMining = true;
        SwitchTo<SceneShipLab>();
        return false;
    }
    if (!room && enabled && keys[GLFW_KEY_C].Once()) {
        LocateCustomPlanet();
        return false;
    }
    if (enabled && !room && keys[GLFW_KEY_F].Once()) {
        world.ClearFog();
    }
    if (enabled && keys[GLFW_KEY_HOME].Once()) Home();
    else if (enabled && !room && keys[GLFW_KEY_G].Once()) Giant();
    else if (enabled && keys[GLFW_KEY_M].Once()) ShowMap();
    else if (pan && dragging) {
        auto delta = game.mousePos - previousMouse;
        if (minimapDrag) {
            auto cells = minimap.DragWorldDelta(delta, uiScale);
            SetView(camera.original + xx::XY{float(cells.x * T), float(cells.y * T)}, camera.logicScale);
        } else {
            SetView(camera.original - delta * camera._1_scale, camera.logicScale);
        }
    }
    previousMouse = game.mousePos;
    dragging = pan;
    fly = enabled && !pan && !viewLocked;
    usePointer = fly && !controls;
    if (!usePointer) pointer->CancelStroke();
    // Space is no longer drill: hold it for collision-free 100x speed.
    // Gamepad A keeps the original stationary drilling action.
    drill = game.joy.btns[GLFW_GAMEPAD_BUTTON_A];
    ghost = enabled && keys[GLFW_KEY_SPACE];
    bool grow = keys[GLFW_KEY_EQUAL] || keys[GLFW_KEY_KP_ADD];
    bool shrink = keys[GLFW_KEY_MINUS] || keys[GLFW_KEY_KP_SUBTRACT];
    resizeBrush = enabled ? int(grow)-int(shrink) : 0;
    if (!room) {
        bool manual = enabled && keys[GLFW_KEY_F5].Once();
        if (manual || game.time >= nextSave) Save(manual);
    }
    return true;
}

void SceneMining::Tick() {
    ++miningTicks;
    auto target = usePointer && (room || !fitChart) ? pointer->Target(camera) : std::nullopt;
    auto drive = fly ? Ship::DriveInput(game,target) : Ship::Input{};
    if (tracking != drive.target.has_value()) {
        tracking = drive.target.has_value();
        UpdateLabel();
    }
    BrokenTiles broken;
    auto impact = ship.Tick(world,drive,drill,fly,&broken,ghost);
    shake.Tick(impact, miningTicks);
    if (!fitChart && !followShip && (drive.throttle || drive.steering || tracking)) {
        if (camera.ToScreenPos(ship.position*T).IsOutOfEdge(game.windowSize)) SetView(ship.FollowPosition()*T, camera.logicScale, true);
        else {
            camera.Place(camera.original, ship, game.mousePos);
            followShip = true;
        }
    }
    if (followShip) {
        bool look = !fitChart && usePointer && pointer->Available() && !pointer->Shift() && pointer->brushPresses.empty();
        camera.Tick(ship, world, game.windowSize, game.mousePos, look, tracking);
    }
    SyncShipPose();
    RevealScreenFog();
    brushSize.Update(resizeBrush, double(miningTicks)*SimulationClock::step);
    if (usePointer) pointer->TickBrush(world,camera,brushSize.radius,&broken);
    debris.settings = game.fracture;
    debris.Tick(broken);
    treasureFlight.Tick(broken);
}

void SceneMining::PrepareBrush(xx::Camera const& renderCamera) {
    // Select exactly the cell TickBrush uses, then draw its ring with the terrain.
    auto p = camera.ToLogicPos(game.mousePos) / T;
    bool inWindow = !game.mousePos.IsOutOfEdge(game.windowSize);
    bool beyond = inWindow && p.IsOutOfEdge(world.size);
    bool hoveredMap = usePointer && !dialog && inWindow && !beyond;
    bool display = hoveredMap && game.focused && pointer->Shift();
    bool changed = outside != beyond || showBrush != display;
    outside = beyond;
    showBrush = display;
    if (!hoveredMap) {
        if (changed || hovered != vacuum || hoveredGiant != -1) {
            hovered = vacuum;
            hoveredGiant = -1;
            UpdateLabel();
        }
        return;
    }
    DigCircle circle{int(p.x),int(p.y),brushSize.radius};
    if (showBrush) {
        brushCenter = renderCamera.ToScreenPos(xx::XY{circle.x+.5f,circle.y+.5f} * T);
        ringRadius = std::max(.5f, float(circle.radius)) * T * renderCamera.scale;
        ringInner = std::max(0.f, 1.f - 2.f/(ringRadius+1));
        outlineInner = std::max(0.f, 1.f - 4.f/(ringRadius+2));
    }
    auto kind = world.Get(circle.x,circle.y);
    auto health = world.GetHealth(circle.x,circle.y);
    auto body = kind == vacuum ? nullptr : world.GiantAt(circle.x,circle.y);
    int type = body ? body->type : -1;
    if (changed || hovered != kind || type != hoveredGiant || health != hoveredHealth) {
        hovered = kind;
        hoveredHealth = health;
        hoveredGiant = type;
        UpdateLabel();
    }
}

void SceneMining::PrepareFrame(double fraction) {
    // The next brush hit and collision query use the last completed tick.
    auto pose = ship.Interpolate(fraction);
    auto renderCamera = camera.Interpolate(fraction);
    if (fly && !dialog && !renderCamera.ToScreenPos(pose.position*T).IsOutOfEdge(game.windowSize)) {
        renderCamera = shake.ForRendering(renderCamera, fraction);
    }
    if (room) {
        // The physical limits remain visible even after digging out every tile.
        room->borderOrigin = renderCamera.ToScreenPos({}) - 1.f;
        room->borderSize = xx::XY(world.size) * (renderCamera.scale * T) + 2.f;
        room->PrepareCaptions(renderCamera);
    }
    PrepareBrush(renderCamera);
    if (displayedRadius != brushSize.radius || displayedCargo != world.cargo.total
        || displayedShipScale != ship.scale || displayedScreenScale != camera.logicScale) UpdateLabel();
    ship.PrepareDraw(world,renderCamera,pose,fraction);
    debris.settings = game.fracture;
    debris.Prepare(renderCamera,fraction);
    treasureFlight.Prepare(renderCamera,fraction,pose.position);
    view.fractureSettings = game.fracture;
    view.Update(world, renderCamera);
    if (!room) {
        if (!minimap.independentZoom) {
            float linked = Minimap::LinkedReduction(game.windowSize.x * renderCamera._1_scale / T,
                                                    game.windowSize.y * renderCamera._1_scale / T);
            if (linked != minimap.reduction) {
                minimap.reduction = linked;
                minimap.hasCenter = false;
            }
        }
        bool shipCentered = fitChart || (game.minimapShipCentered && !minimapDrag);
        xx::XYd viewCenter = shipCentered ? xx::XYd{ship.position}
            : xx::XYd{double(camera.original.x) / T, double(camera.original.y) / T};
        minimap.Update(world, ship, view.overviewColors, game.time, viewCenter, minimapDrag);
    }
}

void SceneMining::DrawContent() {
    if (Loading()) {
        loadingBar.Draw(game.Quad(), view.stars);
        return;
    }
    if (Ready()) {
        view.Draw(ship);
        if (room) room->DrawCaptions();
        debris.Draw(view.atlas);
        ship.Draw(view.shipDetail, view.noise);
        treasureFlight.Draw(view.treasureAtlas);
    }
    auto& q = game.Quad();
    if (room) q.DrawRoundRect(room->borderOrigin, room->borderSize, 1, {0,0,0,0}, 1, {62,127,162,190}, 0);
    if (showBrush) {
        auto color = pointer->lastDig ? 0xff8742_rgb : 0xffdb6e_rgb;
        q.DrawRing(brushCenter,ringRadius+2,outlineInner,0x23172c_rgb);
        q.DrawRing(brushCenter,ringRadius+1,ringInner,color,0,0,.5f,0,1,{},.12f);
        if (ringRadius < 5) q.DrawRing(brushCenter,8,.78f,color,0,4,.58f);
        if (ringRadius > 12) q.DrawRing(brushCenter,2,0,color);
    }
    q.DrawRoundRect(labelPos, labelSize, 6, {5,14,29,225},1,{53,95,119,190},0);
    if (shortcuts->visible) q.DrawRoundRect(shortcutPos, shortcutSize,6,{5,14,29,225},0,{},0);
    if (!room && Ready() && !Loading()) {
        float viewWidthCells = game.windowSize.x * camera._1_scale / T;
        float viewHeightCells = game.windowSize.y * camera._1_scale / T;
        minimap.Draw(q, game.windowSize, Theme::Scale(game.windowSize), ship,
                     minimapDrag, viewWidthCells, viewHeightCells);
    }
}

} // namespace terra_star
