#include "scene_mining.h"
#include "scene_menu.h"

namespace terra_star {
using namespace xx::literals;
constexpr int T = Universe::tile;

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
    q.DrawEx(&stars, stars.Rect(), {}, 0, skyScale, skyScale, {}, 0, .65f);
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
    label = Theme::Label(*ui, {26,-30}, "", 17, 0xbdf4ff_rgb);
    shortcuts = Theme::Label(*ui, {}, room ? "左键切换跟随    Shift + 左键挖掘    Home 对准飞船    M 全览    Esc 返回"
                             : "W/S 或 LT/RT 进退    A/D 或左摇杆转向    左键切换跟随    Shift + 左键挖掘    空格或手柄 A 钻进",
                             16, 0xb6cce4_rgb, {1,.5f});
    if (room) {
        room->BuildControls(game, *ui, [this] { StartFlight(); });
        pointer->controls = xx::WeakFromThis(room->panel);
        StartFlight();
    } else if (!ship.atlas) {
        started = game.time;
        Layout();
    } else if (session.ready) StartFlight();
    else Load(false);
}

void SceneMining::Load(bool rebuild) {
    game.failed = dragging = showBrush = outside = fly = false;
    pointer->CancelStroke();
    nextGiant = 0;
    hovered = vacuum;
    hoveredGiant = -1;
    try {
        if (!session.Loading()) session.Start(rebuild);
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
    if (room) room->Fill();
    ship.Spawn(world);
    shake = {};
    debris = {};
    ResetClock();
    miningTicks = 0;
    pointer->following = tracking = showBrush = dragging = false;
    pointer->CancelStroke();
    brushSize.Update(0, 0);
    if (room) ShowMap();
    else SetView(ship.FollowPosition() * T, 48.f/T, true);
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

void SceneMining::OnEscape() {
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
    if (Ready()) SetView(camera.original, fitChart ? 0.f : camera.logicScale, followShip);
    float scale = Theme::Scale(game.windowSize);
    pointer->enabled = Ready() && ship.atlas;
    pointer->size = game.windowSize/scale;
    if (room) room->panel->position = {pointer->size.x*.5f, 36-pointer->size.y};
    shortcuts->position = {game.windowSize.x/scale-24, -30};
    ui->Resize({0,game.windowSize.y}, scale);
    shortcutPos = shortcuts->worldMinXY - xx::XY{13,7}*scale;
    shortcutSize = shortcuts->worldSize + xx::XY{26,14}*scale;
    UpdateLabel();
}

void SceneMining::UpdateLabel() {
    displayedRadius = brushSize.radius;
    std::string text;
    if (!view.stars.texture) text = "terra_star_ship.bc6h 素材缺失或损坏";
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
        text += std::format("    /    {}", material);
        if (!terra::Empty(hovered)) text += std::format("   HP {}/{}", hoveredHealth, Universe::MaxHealth(hovered));
        if (hoveredGiant >= 0) {
            text += std::format("    /    {}", Body::names[hoveredGiant]);
            if (hovered != terra::Cave) text += "  可挖至地表";
        }
    }
    label->SetText(text);
    labelPos = label->worldMinXY - xx::XY{13,7}*ui->scale;
    labelSize = label->worldSize + xx::XY{26,14}*ui->scale;
    shortcuts->visible = Ready() && labelPos.x + labelSize.x + 20 < shortcutPos.x;
}

float SceneMining::LimitZoom(float zoom) const {
    float fit = room ? room->FitZoom(game) : .9f * std::min(game.size.x, game.size.y) / (Universe::width*T);
    return std::clamp(zoom, fit, std::max(5.f,fit));
}

void SceneMining::SetView(xx::XY center, float zoom, bool follow) {
    camera.Init(game.scale, LimitZoom(zoom));
    fitChart = zoom <= LimitZoom(0);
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

void SceneMining::ShowMap() {
    SetView(xx::XY(world.size) * (T*.5f), 0);
}

void SceneMining::Home() {
    pointer->following = tracking = false;
    pointer->CancelStroke();
    SetView(ship.FollowPosition() * T, !room && fitChart ? 48.f/T : camera.logicScale, true);
    UpdateLabel();
}

void SceneMining::Giant() {
    if (world.giants.empty()) return;
    auto& b = world.bodies[world.giants[nextGiant]];
    nextGiant = (nextGiant + 1) % int(world.giants.size());
    int y = std::max(0,b.y-b.radius-b.radius/16);
    while (y < b.y && world.Get(b.x,y) == vacuum) ++y;
    SetView({float(b.x*T),float((y+16)*T)}, 8.f/T);
}

void SceneMining::OnMouseWheel(double, double steps) {
    if (!Ready() || dialog || (game.console && game.console->visible)) return;
    if (room && room->UsingControls(game.mousePos)) return room->ScrollList(steps);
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

    bool enabled = !(game.console && game.console->visible);
    auto& keys = game.keyboard;
    if (!room && enabled && keys[GLFW_KEY_DELETE].Once()) {
        dragging = showBrush = false;
        pointer->CancelStroke();
        dialog.Show(game.theme, "重建星域？", "将替换当前星域的全部进度。此操作不可撤销。", "重建", [this] { Load(true); });
        return false;
    }
    bool controls = room && room->UsingControls(game.mousePos);
    bool pan = enabled && !controls && game.mouse[GLFW_MOUSE_BUTTON_RIGHT];
    if (enabled && keys[GLFW_KEY_HOME].Once()) Home();
    else if (enabled && !room && keys[GLFW_KEY_G].Once()) Giant();
    else if (enabled && keys[GLFW_KEY_M].Once()) ShowMap();
    else if (pan && dragging) SetView(camera.original - (game.mousePos-previousMouse)*camera._1_scale, camera.logicScale);
    previousMouse = game.mousePos;
    dragging = pan;
    fly = enabled && !pan;
    usePointer = fly && !controls;
    if (!usePointer) pointer->CancelStroke();
    drill = keys[GLFW_KEY_SPACE] || game.joy.btns[GLFW_GAMEPAD_BUTTON_A];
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
    auto target = usePointer && (room || !fitChart) ? pointer->Target(world,camera) : std::nullopt;
    if (target && camera.ToScreenPos(ship.position*T).IsOutOfEdge(game.windowSize)) target.reset();
    auto drive = fly ? Ship::DriveInput(game,target) : Ship::Input{};
    if (tracking != drive.target.has_value()) {
        tracking = drive.target.has_value();
        UpdateLabel();
    }
    BrokenTiles broken;
    auto impact = ship.Tick(world,drive,drill,fly,&broken);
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
    brushSize.Update(resizeBrush, double(miningTicks)*SimulationClock::step);
    if (usePointer) pointer->TickBrush(world,camera,brushSize.radius,&broken);
    debris.Tick(broken);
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
        if (changed || hovered != vacuum) { hovered = vacuum; hoveredGiant = -1; UpdateLabel(); }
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
    }
    PrepareBrush(renderCamera);
    if (displayedRadius != brushSize.radius) UpdateLabel();
    ship.PrepareDraw(world,renderCamera,pose,fraction);
    debris.Prepare(renderCamera,fraction);
    view.Update(world, renderCamera);
}

void SceneMining::DrawContent() {
    if (Loading()) {
        loadingBar.Draw(game.Quad(), view.stars);
        return;
    }
    if (Ready()) {
        view.Draw(ship);
        debris.Draw(view.atlas);
        ship.Draw();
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
}

} // namespace terra_star
