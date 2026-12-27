#include "scene_mining.h"
#include "xx_console.h"
#include <bit>

namespace terraex {
using namespace xx::literals;

void SceneMining::Init() {
    view.Init();
    world.Generate();
    Home();
    if (game.earsPreview) {
        // Fixed circle-combination showcase for screenshots; adjacent cells now
        // merge through the neighbour-aware zone frames.
        for (int y = 29; y <= 33; ++y) for (int x = 29; x <= 33; ++x) world.Set(x, y, Material::Cave);
        for (int y = 30; y <= 32; ++y) for (int x = 30; x <= 32; ++x) world.Set(x, y, Material::Rock);
        world.Refresh();
        auto strip = [&](int x, int y, std::initializer_list<int> zones) {
            for (int zone : zones) world.Damage(x, y, MaxHealth(world.Get(x, y).type), zone);
        };
        strip(31, 30, {9});          // 255: missing 9, diagonal cut
        strip(32, 30, {7, 4});       // 439: missing 7+4, rounded L
        strip(30, 31, {2, 3, 4, 6, 7, 8, 9}); // 17: only 1+5, diagonal pill
        strip(31, 31, {1, 2, 3, 4, 5, 7, 9}); // 160: only 8+6, same pill mirrored
        strip(32, 31, {6, 8, 9});    // 95: rounded triangle
        strip(30, 32, {4, 5, 7, 8}); // 295: slanted long L
        strip(31, 32, {2, 4, 6, 8}); // 341: X cross
        strip(32, 32, {1, 2, 3, 4, 5, 6, 7, 8, 9}); // cleared cell
        world.Refresh();
        ship.pose = ship.previous = {xx::XY{27.f, 31.5f}, 0};
        follow = false;
        SetView({31.5f, 31.5f});
    }
    if (game.fitMap) {
        // Fit the whole 256x256 map into the window (overview LOD kicks in below 32 px/cell).
        float fit = std::clamp(std::floor((std::min(game.windowSize.x, game.windowSize.y) - 48.f) / Terrain::width), 1.f, 24.f);
        zoom = fit * Game::viewRows / game.windowSize.y;
        follow = false;
        SetView({Terrain::width * .5f, Terrain::width * .5f});
    }
    InitControls();
    OnResize(false);
    PrepareFrame();
}

void SceneMining::InitControls() {
    ui.Emplace()->InitRoot(1);
    ui->visible = game.hud;
    auto style = game.uiDefaults;
    auto& field = style.dropDownList;
    auto& row = style.dropDownListItem;
    field.background = xx::MakeRoundedS9(24, 4, 1, 0x0d1a2b_rgb, 0x486584_rgb);
    field.popup = xx::MakeRoundedS9(24, 4, 1, 0x0b1525_rgb, 0x486584_rgb);
    field.paddings = row.paddings = {6, 12, 6, 12};
    field.icon = xx::MakeChevronDownFrame();
    field.textColor = row.textColor = 0xd5eeff_rgb;
    field.onStateChanged = [](xx::DropDownList& list, xx::UIState state) {
        list.SetColorMult(state == xx::UIState::Highlight ? 1.35f : 1.f);
    };
    row.icon = game.whiteTex;
    row.markerColor = {0, 0, 0, 0};
    row.selectedMarkerColor = 0xffbf62_rgb;
    row.hoverBackgroundBrightness = .12f;
    auto menu = [&](float x, float width, std::initializer_list<char32_t const*> items, int index, auto select) {
        auto list = ui->Make<xx::DropDownList>();
        list->InitBegin(1, {x, 66}, 0, {width, 36}, style);
        for (auto item : items) list->items.Emplace(item);
        list->InitEnd(index);
        list->onSelectedIndexChanged = select;
        return list;
    };
    feedback = menu(18, 198, {U"受击  关闭", U"受击  扬尘", U"受击  整块抖动", U"受击  扬尘 + 抖动"},
                    int(ship.feedback), [this](int i) { ship.SetFeedback(Ship::Feedback(i)); });
    overlay = menu(224, 158, {U"轮廓  关闭", U"轮廓  附近", U"轮廓  全部"},
                   int(game.overlay), [this](int i) { game.overlay = Overlay(i); });
}

bool SceneMining::UsingControls() const {
    if (game.hud && ui) for (auto list : {feedback.pointer, overlay.pointer}) {
        if (list && (list->IsOpen() || list->PosInArea(game.mousePos))) return true;
    }
    return false;
}

void SceneMining::SetView(xx::XY center) {
    float scale = std::clamp(std::round(game.windowSize.y / Game::viewRows * zoom), 2.f, 384.f);
    center.x = std::clamp(center.x, 0.f, float(Terrain::width));
    center.y = std::clamp(center.y, 0.f, float(Terrain::width));
    auto half = game.windowSize * (.5f / scale);
    camera.Init(1, scale, center);
    camera.offset = -half;
}

void SceneMining::Home() {
    ship.Spawn(world);
    zoom = 1;
    follow = true;
    offset = xx::XY{Terrain::landing} + xx::XY{10.5f, 7.3f} - ship.pose.position;
    brushStart.reset();
    clock = {};
    lastUpdate = xx::PlatformTime();
    SetView(ship.pose.position + offset);
}

void SceneMining::OnMouseWheel(double, double steps) {
    if (!steps || UsingControls() || (game.console && game.console->visible)) return;
    auto anchor = camera.ToLogicPos(game.mousePos);
    zoom = std::clamp(zoom * std::pow(1.25f, float(steps)), .02f, 4.f);
    SetView(camera.original);
    SetView(camera.original + anchor - camera.ToLogicPos(game.mousePos));
    follow = false;
}

void SceneMining::Strike() {
    if (!UsingControls() && !game.mousePos.IsOutOfEdge(game.windowSize))
        ship.Strike(world, TileGrid(camera).ToLogicPos(game.mousePos));
}

void SceneMining::Update() {
    auto& key = game.keyboard;
    bool enabled = game.focused && !(game.console && game.console->visible);
    if (enabled && key[GLFW_KEY_ESCAPE].Once()) {
        if (feedback->IsOpen()) feedback->CloseList();
        else if (overlay->IsOpen()) overlay->CloseList();
        else { game.running = false; return; }
    }
    if (enabled && key[GLFW_KEY_R].Once()) {
        world.Generate();
        ship = {};
        ship.SetFeedback(Ship::Feedback(feedback->selectedIndex));
        Home();
    }
    if (enabled && key[GLFW_KEY_HOME].Once()) Home();
    if (enabled && key[GLFW_KEY_1].Once()) {
        zoom = game.designSize.y / game.windowSize.y;
        if (follow) offset = {};
        SetView(camera.original);
    }
    if (enabled && key[GLFW_KEY_G].Once()) game.grid = !game.grid;
    if (enabled && key[GLFW_KEY_C].Once()) {
        game.overlay = Overlay((int(game.overlay) + 1) % overlay->items.len);
        overlay->SetSelectedIndex(int(game.overlay));
    }
    if (enabled && key[GLFW_KEY_T].Once()) game.raw = !game.raw;
    if (enabled && key[GLFW_KEY_H].Once()) {
        feedback->CloseList(); overlay->CloseList();
        ui->visible = game.hud = !game.hud;
    }
    if (enabled) {
        int adjust = int(key[GLFW_KEY_EQUAL].Once()) - int(key[GLFW_KEY_MINUS].Once());
        if (adjust) {
            radius = std::clamp(radius + adjust, 0, 8);
            brushStart.reset();
        }
    }
    bool pointer = enabled && !UsingControls();
    bool drag = pointer && game.rightDown;
    if (drag && pan) {
        SetView(camera.original - (game.mousePos - previousMouse) * camera._1_scale);
        follow = false;
    }
    pan = drag;
    previousMouse = game.mousePos;
    brush = pointer && !drag && (key[GLFW_KEY_LEFT_SHIFT] || key[GLFW_KEY_RIGHT_SHIFT])
         && !game.mousePos.IsOutOfEdge(game.windowSize);
    bool pressing = pointer && !drag && game.leftDown;
    if (pressing && brush) {
        auto cell = TileGrid(camera).CellAt(game.mousePos);
        if (!Terrain::Inside(cell.x, cell.y)) brushStart.reset();
        else if (brushStart != cell) {
            ship.Dig(world, brushStart.value_or(cell), cell, radius);
            brushStart = cell;
        }
    } else brushStart.reset();
    Ship::Input input;
    if (enabled && !drag && !brush) {
        input.thrust = float(key[GLFW_KEY_W] || key[GLFW_KEY_UP]) - float(key[GLFW_KEY_S] || key[GLFW_KEY_DOWN]);
        input.turn = float(key[GLFW_KEY_D] || key[GLFW_KEY_RIGHT]) - float(key[GLFW_KEY_A] || key[GLFW_KEY_LEFT]);
        input.drill = key[GLFW_KEY_SPACE];
    }
    if (game.demo) input = {1};
    bool aim = pressing && !brush && !input.turn && !input.thrust && !game.mousePos.IsOutOfEdge(game.windowSize);
    auto now = xx::PlatformTime();
    int steps = clock.Advance(now - lastUpdate);
    lastUpdate = now;
    for (int i = 0; i < steps; ++i) {
        auto drive = input;
        if (aim) {
            auto delta = camera.ToLogicPos(game.mousePos) - ship.pose.position;
            auto dir = ship.pose.Forward();
            auto angle = std::atan2(dir.x * delta.y - dir.y * delta.x, Dot(dir, delta));
            drive.turn = std::clamp(angle * 4.f, -1.f, 1.f);
            drive.thrust = std::abs(angle) < .5f && Dot(delta, delta) > 1.5f ? 1.f : 0.f;
            drive.drill = std::abs(angle) < .5f;
        }
        ship.Tick(world, drive);
        if (drive.turn || drive.thrust || drive.drill) {
            follow = true;
            if (drive.thrust || drive.turn) offset *= .985f;
        }
    }
    PrepareFrame();
}

void SceneMining::PrepareFrame() {
    auto pose = ship.Interpolate(float(clock.fraction));
    if (follow) SetView(pose.position + offset);
    TileGrid tiles(camera);
    auto cell = tiles.CellAt(game.mousePos);
    if (brush) {
        ringCenter = tiles.ToScreenPos(xx::XY{cell} + .5f);
        ringRadius = (radius + .5f) * camera.scale;
        ringInner = 1 - 2 / ringRadius;
    }
    UpdateLabels(cell);
    view.Prepare(world, ship, pose, camera, game.grid, game.raw, game.overlay);
}

void SceneMining::OnResize(bool) {
    SetView(camera.original);
    auto window = game.windowSize;
    unit = std::clamp(std::min(window.x / 1120.f, window.y / 800.f), .8f, 2.f);
    if (ui) ui->Resize(unit);
    statusPos = xx::XY{18, 18} * unit;
    infoPos = {window.x - statusPos.x, statusPos.y};
    hintPos = {window.x * .5f, window.y - 32 * unit};
    hints.SetEx(game.uiDefaults.font, window.x < 940 * unit ?
        "W/S 进退    A/D 转向    空格 钻进    Alt + 左键 敲击    Shift + 左键 挖掘    C 轮廓" :
        "W/S  进退    A/D  转向    空格  钻进    Alt + 左键  敲击    Shift + 左键  挖掘    G  网格    C  轮廓    T  原始地块    H  界面",
        hintPos, 16 * unit, 0xc5d4e0_rgb);
    hintSize = hints.size + xx::XY{34, 16} * unit;
    lastInfo.clear();
    shownMined = -1;
}

void SceneMining::UpdateLabels(xx::XYi cell) {
    if (!game.hud) return;
    if (shownMined != ship.mined) {
        shownMined = ship.mined;
        status.SetEx(game.uiDefaults.font, std::format("已采掘  {}     /     矿石  {}", ship.mined, ship.minerals),
                     statusPos + xx::XY{14, 20} * unit, 17 * unit, 0xfad492_rgb, {0, .5f});
        statusSize = {status.size.x + 28 * unit, 40 * unit};
    }
    constexpr char const* names[]{"真空", "洞穴", "岩石", "铁矿", "金矿", "晶体", "基岩"};
    Tile t = Terrain::Inside(cell.x, cell.y) ? world.Get(cell.x, cell.y) : Tile{};
    std::string text = brush ? std::format("笔刷  +/-    半径 {}", radius) : names[int(t.type)];
    if (game.overlay != Overlay::Off && !brush && t.Solid())
        text += std::format("    {} 圆", std::popcount(unsigned(t.circles)));
    if (game.grid && !brush && t.Solid() && t.type != Material::Bedrock) {
        auto p = TileGrid(camera).ToLogicPos(game.mousePos) - xx::XY{cell};
        int zone = HitZone(t, p);
        if (zone) text += std::format("    区 {}", zone);
    }
    if (game.grid || game.raw) text += std::format("    {}  ({},{})  C{:03}  M{:02}  {}px", game.raw ? "原始" : "组合",
                                                  cell.x, cell.y, int(t.circles), int(t.mask), int(camera.scale));
    if (lastInfo == text) return;
    lastInfo = text;
    info.SetEx(game.uiDefaults.font, text, infoPos + xx::XY{-14, 20} * unit, 17 * unit, 0xa3ecff_rgb, {1, .5f});
    infoSize = {info.size.x + 28 * unit, 40 * unit};
}

void SceneMining::Draw() {
    view.Draw();
    auto& q = game.Quad();
    if (brush) q.DrawRing(ringCenter, ringRadius, ringInner, 0xffce78_rgb, 0, 0, .5f, 0, 1, {}, .12f);
    if (!game.hud) return;
    constexpr auto panel = 0x080e19e8_rgba, border = 0x344456_rgb;
    q.DrawRoundRect(statusPos, statusSize, 4 * unit, panel, unit, border, 0);
    q.DrawRoundRect(infoPos, infoSize, 4 * unit, panel, unit, border, {1, 0});
    q.DrawRoundRect(hintPos, hintSize, 4 * unit, panel, unit, border);
    status.DrawCached();
    info.DrawCached();
    hints.DrawCached();
    SceneBase::Draw();
}

} // namespace terraex
