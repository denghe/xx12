#include "scene_mining.h"
#include "xx_console.h"

namespace terraex {
using namespace xx::literals;

void SceneMining::Init() {
    view.Init();
    world.Generate();
    Home();
    OnResize(false);
    PrepareFrame();
}

void SceneMining::SetView(xx::XY center) {
    float pixels = std::clamp(std::round(game.windowSize.y/(Game::viewRows*TileAtlas::tile)*zoom),2.f,24.f);
    float scale = pixels*TileAtlas::tile;
    center.x = std::clamp(center.x,0.f,float(Terrain::width));
    center.y = std::clamp(center.y,0.f,float(Terrain::width));
    auto half = game.windowSize*(.5f/scale);
    camera.Init(1,scale,center);
    camera.offset = -half;
}

void SceneMining::Home() {
    ship.Spawn();
    zoom = 1;
    follow = true;
    offset = xx::XY{Terrain::landing}+xx::XY{10.5f,7.3f}-ship.pose.position;
    brushStart.reset();
    clock = {};
    lastUpdate = xx::PlatformTime();
    SetView(ship.pose.position+offset);
}

void SceneMining::OnMouseWheel(double, double steps) {
    if (!steps || (game.console && game.console->visible)) return;
    auto anchor = camera.ToLogicPos(game.mousePos);
    zoom = std::clamp(zoom*std::pow(1.2f,float(steps)),.15f,5.f);
    SetView(camera.original);
    SetView(camera.original + anchor-camera.ToLogicPos(game.mousePos));
    follow = false;
}

void SceneMining::Update() {
    auto& key = game.keyboard;
    bool enabled = game.focused && !(game.console && game.console->visible);
    if (enabled && key[GLFW_KEY_ESCAPE].Once()) { game.running = false; return; }
    if (enabled && key[GLFW_KEY_R].Once()) {
        world.Generate();
        ship = {};
        Home();
    }
    if (enabled && key[GLFW_KEY_HOME].Once()) Home();
    if (enabled && key[GLFW_KEY_1].Once()) {
        zoom = game.designSize.y/game.windowSize.y;
        if (follow) offset = {};
        SetView(camera.original);
    }
    if (enabled && key[GLFW_KEY_G].Once()) game.grid = !game.grid;
    if (enabled && key[GLFW_KEY_T].Once()) game.raw = !game.raw;
    if (enabled && key[GLFW_KEY_H].Once()) game.hud = !game.hud;
    if (enabled) {
        int adjust = int(key[GLFW_KEY_EQUAL].Once())-int(key[GLFW_KEY_MINUS].Once());
        if (adjust) {
            radius = std::clamp(radius+adjust,0,8);
            brushStart.reset();
        }
    }
    bool drag = enabled && game.mouse[GLFW_MOUSE_BUTTON_RIGHT];
    if (drag && pan) {
        SetView(camera.original-(game.mousePos-previousMouse)*camera._1_scale);
        follow = false;
    }
    pan = drag;
    previousMouse = game.mousePos;
    brush = enabled && !drag && (key[GLFW_KEY_LEFT_SHIFT] || key[GLFW_KEY_RIGHT_SHIFT])
         && !game.mousePos.IsOutOfEdge(game.windowSize);
    bool pressing = enabled && !drag && game.mouse[GLFW_MOUSE_BUTTON_LEFT];
    if (pressing && brush) {
        auto cell = TileGrid(camera).CellAt(game.mousePos);
        if (!Terrain::Inside(cell.x,cell.y)) brushStart.reset();
        else if (brushStart != cell) {
            ship.Dig(world,brushStart.value_or(cell),cell,radius);
            brushStart = cell;
        }
    } else brushStart.reset();
    Ship::Input input;
    if (enabled && !drag && !brush) {
        input.thrust = float(key[GLFW_KEY_W] || key[GLFW_KEY_UP])-float(key[GLFW_KEY_S] || key[GLFW_KEY_DOWN]);
        input.turn = float(key[GLFW_KEY_D] || key[GLFW_KEY_RIGHT])-float(key[GLFW_KEY_A] || key[GLFW_KEY_LEFT]);
        input.drill = key[GLFW_KEY_SPACE];
    }
    if (game.demo) input = {1};
    bool aim = pressing && !brush && !input.turn && !input.thrust && !game.mousePos.IsOutOfEdge(game.windowSize);
    auto now = xx::PlatformTime();
    int steps = clock.Advance(now-lastUpdate);
    lastUpdate = now;
    for (int i = 0; i < steps; ++i) {
        auto drive = input;
        if (aim) {
            auto delta = camera.ToLogicPos(game.mousePos)-ship.pose.position;
            auto dir = ship.pose.Forward();
            auto angle = std::atan2(dir.x*delta.y-dir.y*delta.x,Dot(dir,delta));
            drive.turn = std::clamp(angle*4.f,-1.f,1.f);
            drive.thrust = std::abs(angle) < .5f && Dot(delta,delta) > 1.5f ? 1.f : 0.f;
            drive.drill = std::abs(angle) < .5f;
        }
        ship.Tick(world,drive);
        if (drive.turn || drive.thrust || drive.drill) {
            follow = true;
            if (drive.thrust || drive.turn) offset *= .985f;
        }
    }
    PrepareFrame();
}

void SceneMining::PrepareFrame() {
    auto pose = ship.Interpolate(float(clock.fraction));
    if (follow) SetView(pose.position+offset);
    TileGrid tiles(camera);
    auto cell = tiles.CellAt(game.mousePos);
    if (brush) {
        ringCenter = tiles.ToScreenPos(xx::XY{cell}+.5f);
        ringRadius = (radius+.5f)*camera.scale;
        ringInner = 1-2/ringRadius;
    }
    UpdateLabels(cell);
    view.Prepare(world,ship,pose,camera,game.grid,game.raw);
}

void SceneMining::OnResize(bool) {
    SetView(camera.original);
    auto window = game.windowSize;
    unit = std::clamp(std::min(window.x/1120.f,window.y/800.f),.8f,2.f);
    statusPos = xx::XY{18,18}*unit;
    infoPos = {window.x-statusPos.x,statusPos.y};
    hintPos = {window.x*.5f,window.y-32*unit};
    hints.SetEx(game.uiDefaults.font,window.x < 940*unit ?
        "W/S 进退    A/D 转向    空格 钻进    Shift + 左键 挖掘    G 网格" :
        "W/S  进退      A/D  转向      空格  钻进      Shift + 左键  挖掘      G  网格      T  原始地块      H  界面",
        hintPos,16*unit,0xc5d4e0_rgb);
    hintSize = hints.size+xx::XY{34,16}*unit;
    lastInfo.clear();
    shownMined = -1;
}

void SceneMining::UpdateLabels(xx::XYi cell) {
    if (!game.hud) return;
    if (shownMined != ship.mined) {
        shownMined = ship.mined;
        status.SetEx(game.uiDefaults.font,std::format("已采掘  {}     /     矿石  {}",ship.mined,ship.minerals),
                     statusPos+xx::XY{14,20}*unit,17*unit,0xfad492_rgb,{0,.5f});
        statusSize = {status.size.x+28*unit,40*unit};
    }
    constexpr char const* names[]{"真空","洞穴","岩石","铁矿","金矿","晶体","基岩"};
    Tile t = Terrain::Inside(cell.x,cell.y) ? world.Get(cell.x,cell.y) : Tile{};
    std::string text = brush ? std::format("笔刷  +/-    半径 {}",radius) : names[int(t.type)];
    if (!brush && t.Solid() && t.type != Material::Bedrock)
        text += std::format("    HP {}/{}",t.hp,MaxHealth(t.type));
    if (game.grid || game.raw) text += std::format("    {}  ({},{})  M{:02}  {}px",game.raw ? "原始" : "组合",
                                                  cell.x,cell.y,int(t.mask),int(camera.scale));
    if (lastInfo == text) return;
    lastInfo = text;
    info.SetEx(game.uiDefaults.font,text,infoPos+xx::XY{-14,20}*unit,17*unit,0xa3ecff_rgb,{1,.5f});
    infoSize = {info.size.x+28*unit,40*unit};
}

void SceneMining::Draw() {
    view.Draw(game.hud);
    auto& q = game.Quad();
    if (brush) q.DrawRing(ringCenter,ringRadius,ringInner,0xffce78_rgb,0,0,.5f,0,1,{},.12f);
    if (!game.hud) return;
    constexpr auto panel = 0x080e19e8_rgba, border = 0x344456_rgb;
    q.DrawRoundRect(statusPos,statusSize,4*unit,panel,unit,border,0);
    q.DrawRoundRect(infoPos,infoSize,4*unit,panel,unit,border,{1,0});
    q.DrawRoundRect(hintPos,hintSize,4*unit,panel,unit,border);
    status.DrawCached();
    info.DrawCached();
    hints.DrawCached();
}

} // namespace terraex
