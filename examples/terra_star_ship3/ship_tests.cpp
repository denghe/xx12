#include "mining_shake.h"
#include "planet.h"
#include "mining_pointer.h"
#include "mining_camera.h"
#include "minimap.h"
#include "tile_debris.h"
#include "tile_fracture.h"
#include "data_paths.h"
#include "map_repository.h"
#include "map_thumbnail.h"
#include "storage.h"
#include "data_lock.h"
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <sstream>

using namespace terra_star;

namespace {
constexpr double pi = std::numbers::pi;
void Check(bool ok, char const* name) {
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s\n", name);
        std::exit(1);
    }
}

// Feed the same clock as the game without a renderer or a wall-clock delay.
struct TestShip : Ship {
    SimulationClock clock;
    int ticks{};
    bool movedThisFrame{};

    void Reset() {
        Ship::Reset();
        clock = {};
        ticks = 0;
    }

    void Advance(Universe& world, Input const& input, bool drill, double elapsed) {
        movedThisFrame = false;
        for (int n = clock.Advance(elapsed); n > 0; --n) {
            Tick(world,input,drill);
            ++ticks;
            movedThisFrame |= movedThisTick;
        }
    }
};

void Steering(Universe& world) {
    TestShip s;
    s.Reset();
    for (int i = 0; i < 6; ++i) {
        s.Advance(world, {0, 1}, false, .05f);
        Check(std::abs(std::abs(s.heading) - (i+1)*pi/12) < 1e-6, "angular speed limit");
    }
    s.heading = pi - .04;
    s.Advance(world, {0,1}, false, .05f);
    Check(std::abs(s.heading - (-pi-.04+pi/12)) < 1e-6, "continuous turn across angle wrap");
    for (int fps : {20, 60, 120}) {
        s.Reset();
        s.heading = -pi/4;
        for (int i = 0; i < fps*2; ++i) s.Advance(world, {1,0}, false, 1.f/fps);
        auto before = s.position;
        for (int i = 0; i < fps; ++i) s.Advance(world, {1,0}, false, 1.f/fps);
        auto d = s.position - before;
        Check(std::abs(d.x + d.y) < .001 && std::abs(std::hypot(d.x,d.y) - Ship::speed) < .001,
              "normalized diagonal motion");
        for (int i = 0; i < fps; ++i) s.Advance(world, {}, false, 1.f/fps);
        Check(!s.drilling && !s.movedThisFrame && std::abs(s.heading + pi/4) < 1e-6, "idle heading");
    }
}

void Acceleration(Universe& world) {
    for (int fps : {20, 60, 120, 144, 240}) {
        TestShip s;
        s.Reset();
        auto start = s.position;
        double dt = 1. / fps;
        for (int i = 1; i <= fps*2; ++i) {
            s.Advance(world, {1,0}, false, dt);
            Check(s.ticks == i*120/fps, "whole 120 Hz ticks only");
            Check(std::abs(s.forwardSpeed - s.ticks*Ship::speed/240.) < .0001, "two second ramp");
            Check(std::abs(s.exhaust.power - s.forwardSpeed/Ship::speed) < .00001, "throttle tracks motion");
        }
        Check(std::abs(s.position.x - start.x - 18.) < .001, "acceleration distance");
        Check(s.exhaust.power > .95f, "full thrust");
        auto release = s.position;
        int frames = 0;
        while (s.forwardSpeed > 0 && frames < fps) {
            double previous = s.forwardSpeed;
            s.Advance(world, {}, false, dt);
            Check(s.movedThisFrame ? s.forwardSpeed < previous : s.forwardSpeed == previous, "coasting with drag");
            ++frames;
        }
        double distance = s.position.x - release.x;
        Check(std::abs(distance - 2.51) < .01 && s.forwardSpeed == 0, "finite braking distance");
        std::printf("%d fps: full speed 2s, stop %.3fs, coast %.4f cells\n", fps, frames*dt, distance);
        auto stopped = s.position;
        Check(s.exhaust.power < .01f, "exhaust follows speed and fades");
        s.Advance(world, {}, false, SimulationClock::step);
        Check(!s.drilling && !s.movedThisFrame && s.position == stopped, "no residual drift");
        s.Advance(world, {1,0}, false, dt);
        s.Reset();
        Check(s.forwardSpeed == 0 && !s.exhaust.power, "reset clears momentum and exhaust");
        s.Advance(world, {}, true, SimulationClock::step);
        Check(s.drilling && !s.exhaust.power, "stationary drilling does not ignite exhaust");
    }
}

void Put(Universe& world, int x, int y, terra::Cell kind = terra::Dirt);

void GhostMode() {
    // Space ghost mode ignores terrain and multiplies speed + acceleration 100x.
    Universe blocked;
    for (int y = 100; y < 156; ++y)
        for (int x = 131; x < 140; ++x)
            Put(blocked, x, y, terra::Cell(48));
    TestShip g;
    g.Reset();
    g.position = {128.5, 128.0};
    for (int i = 0; i < 120; ++i) g.Tick(blocked, {1., 0.}, false, true, nullptr, true);
    Check(std::abs(g.forwardSpeed - Ship::speed * 50.) < .01, "ghost acceleration is 100x");
    Check(g.position.x > 128.5 + 400., "ghost ignores terrain collisions and covers 100x distance");
    for (int i = 0; i < 120; ++i) g.Tick(blocked, {1., 0.}, false, true, nullptr, true);
    Check(std::abs(g.forwardSpeed - Ship::speed * Ship::ghostSpeedMultiplier) < .01,
          "ghost top speed is 100x");
    Check(blocked.Get(135, 128) == terra::Cell(48), "ghost does not drill or damage terrain");

    // Releasing Space inside solid terrain must not trap the ship.
    Universe solid;
    for (int y = 100; y < 156; ++y)
        for (int x = 100; x < 156; ++x)
            Put(solid, x, y, terra::Dirt);
    TestShip trapped;
    trapped.Reset();
    trapped.position = {128.5, 128.0};
    trapped.Tick(solid, {}, false, true, nullptr, true);
    for (int i = 0; i < 60; ++i) trapped.Tick(solid, {1., 0.}, false, true);
    Check(trapped.position.x > 129.5, "ship inside solid terrain can escape without ghost");
    trapped.Spawn(solid, Ship::Pose{{128.5,128.},0});
    for (int i = 0; i < 60; ++i) trapped.Tick(solid, {1., 0.}, false);
    Check(trapped.position.x > 129.5, "restoring inside terrain also permits escape");
    Put(solid,162,128,terra::Cell(terra::firstCrystal));
    for (int i=0; i<3*SimulationClock::hz; ++i) trapped.Tick(solid,{1.,0.},false);
    Check(std::abs(trapped.position.x + trapped.PhysicalTipReach() - 162) < .00001 &&
          solid.GetHealth(162,128)<50, "normal collisions and drilling resume after leaving solid terrain");

    // Turning ghost off at full speed returns to the normal cap.
    Universe open;
    TestShip fast;
    fast.Reset();
    fast.position = {128.5, 128.0};
    for (int i = 0; i < 240; ++i) fast.Tick(open, {1., 0.}, false, true, nullptr, true);
    Check(std::abs(fast.forwardSpeed - 1800.) < .01, "ghost reaches full 1800 cells/s");
    fast.Tick(open, {1., 0.}, false, true);
    Check(fast.forwardSpeed <= Ship::speed + 1e-9, "releasing ghost restores normal top speed");

    // Terrain is ignored but the world boundary still contains the ship.
    TestShip edge;
    edge.Reset();
    edge.position = {Universe::width - 3.0, 128.0};
    for (int i = 0; i < 60; ++i) edge.Tick(open, {1., 0.}, false, true, nullptr, true);
    Check(edge.position.x <= Universe::width - 1.0 && edge.position.x >= Universe::width - 1.01,
          "ghost stays inside world bounds");
    // Reverse speed also scales 100x.
    TestShip back;
    back.Reset();
    back.position = {3000.5, 128.0};
    for (int i = 0; i < 240; ++i) back.Tick(open, {-1., 0.}, false, true, nullptr, true);
    Check(std::abs(back.forwardSpeed + Ship::reverseSpeed * Ship::ghostSpeedMultiplier) < .01,
          "ghost reverse speed is 100x");
    std::puts("PASS ghost: Space 100x speed, ignored collisions, no terrain damage, solid escape and world bounds");
}

void Put(Universe& world, int x, int y, terra::Cell kind) {
    auto& c = world.chunks[Universe::Id(x,y)];
    if (!c.cells) c.cells = std::make_unique<Universe::Cells>();
    (*c.cells)[Universe::Index(x,y)] = kind;
    ++c.occupied;
}

void FillSolidChunks(Universe& world, int cx, int cy, int margin, terra::Cell kind = terra::Dirt) {
    int x0 = std::max(0, (cx - margin) / Universe::side);
    int x1 = std::min(Universe::cols - 1, (cx + margin) / Universe::side);
    int y0 = std::max(0, (cy - margin) / Universe::side);
    int y1 = std::min(Universe::cols - 1, (cy + margin) / Universe::side);
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            auto& chunk = world.chunks[y * Universe::cols + x];
            chunk.cells = std::make_unique<Universe::Cells>();
            chunk.cells->fill(kind);
            chunk.occupied = Universe::side * Universe::side;
            chunk.generated = true;
        }
}

void PointerControls() {
    Universe world;
    xx::GameBase game;
    game.focused = true;
    game.windowSize = {1280,720};
    game.uiGrid.Init(64,128);
    MiningCamera camera;
    camera.Init(1.5f,2.f,xx::XY{128,128}*Universe::tile);
    camera.offset = game.windowSize * (-.5f*camera._1_scale);
    game.HandleMouseMove({832,264});
    auto root = xx::MakeShared<xx::Node>();
    root->InitRoot(1);
    auto pointer = root->Make<MiningPointer>();
    pointer->InitDerived<MiningPointer>(0,{}, {0,1});
    pointer->size = game.windowSize/1.5f;
    root->Resize({0,game.windowSize.y},1.5f);
    auto press = [&] { game.HandleMouseButtonPressed(GLFW_MOUSE_BUTTON_LEFT); };
    auto release = [&] { game.HandleMouseButtonReleased(GLFW_MOUSE_BUTTON_LEFT); };
    BrokenTiles cuts;
    auto tick = [&] { pointer->TickBrush(world,camera,0,&cuts); };
    auto input = [&] { return Ship::DriveInput(game,pointer->Target(camera)); };
    auto& shift = game.keyboard[GLFW_KEY_LEFT_SHIFT];
    for (int x=132; x<=138; ++x) Put(world,x,126);
    Check(!input().target && !pointer->Shift(), "no follow or brush before a click");
    press();
    for (int i=0; i<60; ++i) {
        tick();
        Check(input().target==xx::XYd{132,126} && world.GetHealth(132,126)==10,
              "holding one left press toggles only once and cannot dig");
    }
    release();
    game.HandleMouseMove({880,264});
    Check(input().target==xx::XYd{133,126}, "released click tracks the moving cursor through scaled camera");
    shift.Press();
    tick();
    Check(!input().target && pointer->Shift() && world.GetHealth(133,126)==10, "Shift previews without digging");
    press();
    tick();
    game.HandleMouseMove({1024,264});
    tick();
    for (int x=133; x<=136; ++x) Check(world.Get(x,126)==vacuum, "Shift + left sweeps the brush path");
    Check(cuts.count==4 && cuts.tiles[0].x==133 && cuts.tiles[3].x==136, "each erased tile bursts only once per brush sweep");
    shift.Release();
    game.HandleMouseMove({1072,264});
    tick();
    Check(input().target==xx::XYd{137,126} && !pointer->lastDig && world.GetHealth(137,126)==10,
          "releasing Shift first ends the stroke and restores follow without a toggle");
    release();
    press();
    release();
    tick();
    Check(!input().target && !pointer->following && world.GetHealth(137,126)==10,
          "second plain click switches off even between ticks");
    auto& rightShift = game.keyboard[GLFW_KEY_RIGHT_SHIFT];
    rightShift.Press();
    press();
    release();
    rightShift.Release();
    game.HandleMouseMove({1120,264});
    tick();
    Check(!pointer->following && world.Get(137,126)==vacuum && world.GetHealth(138,126)==10,
          "short right-Shift click digs only the pressed cell with following off");
    for (int x=139; x<=141; ++x) Put(world,x,126);
    shift.Press();
    for (float x : {1168.f,1264.f}) {
        game.HandleMouseMove({x,264});
        press();
        release();
    }
    shift.Release();
    tick();
    Check(world.Get(139,126)==vacuum && world.GetHealth(140,126)==10 && world.Get(141,126)==vacuum,
          "two quick brush clicks keep both dabs without sweeping across the gap");
    game.HandleMouseMove({1120,264});
    auto modal = xx::MakeShared<xx::Node>();
    modal->InitRoot(1);
    game.PushUIModal(modal);
    press();
    game.RemoveUIModal(modal.pointer);
    release();
    Check(!pointer->following, "modal click cannot start tracking");
    game.HandleMouseButtonPressed(GLFW_MOUSE_BUTTON_RIGHT);
    press();
    release();
    game.HandleMouseButtonReleased(GLFW_MOUSE_BUTTON_RIGHT);
    Check(!pointer->following, "no toggle while panning");
    press();
    shift.Press();
    tick();
    Check(pointer->following && !input().target && world.GetHealth(138,126)==10,
          "adding Shift to an old left press does not turn it into a stroke");
    release();
    shift.Release();
    game.HandleMouseMove({-1,-1});
    Check(!input().target && pointer->following, "leaving the window pauses tracking without toggling it off");
    game.HandleMouseMove({832,264});
    Check(input().target==xx::XYd{132,126}, "tracking resumes when the cursor returns");
    Universe room({26,12});
    room.FillRoom(terra::Dirt);
    camera.Init(1,2,{22*Universe::tile,8*Universe::tile});
    camera.offset = game.windowSize * (-.5f*camera._1_scale);
    game.HandleMouseMove({768,296});
    Check(pointer->Target(camera)==xx::XYd{26,6}, "the room margin still accepts steering");
    shift.Press();
    press();
    release();
    pointer->TickBrush(room,camera,5);
    shift.Release();
    Check(room.Get(25,6)==terra::Dirt, "brush centered outside the room cannot remove edge tiles");
    game.HandleMouseMove({736,296});
    Check(pointer->Target(camera)==xx::XYd{25,6}, "last room column can be targeted");
    game.focused = false;
    Check(!input().target, "focus loss pauses tracking");
    std::puts("PASS pointer: left toggles, Shift-only preview, short clicks, dragging, focus and modal isolation");
}

void Driving() {
    Universe world;
    xx::GameBase game;
    auto input = [&] { return Ship::DriveInput(game,xx::XYd{132,126}); };
    auto& k = game.keyboard;
    k[GLFW_KEY_W].Press();
    k[GLFW_KEY_A].Press();
    Check(input().throttle==1 && input().steering==-1 && !input().target, "W+A takes both axes from the cursor");
    k[GLFW_KEY_S].Press();
    k[GLFW_KEY_D].Press();
    Check(!input().throttle && !input().steering && !input().target, "opposing keys cancel independently");
    k[GLFW_KEY_W].Release();
    k[GLFW_KEY_A].Release();
    Check(input().throttle==-1 && input().steering==1, "S+D backs up and steers right");
    k[GLFW_KEY_S].Release();
    k[GLFW_KEY_D].Release();
    Check(input().target.has_value(), "releasing manual control resumes tracking");
    k[GLFW_KEY_UP].Press();
    game.joy.btns[GLFW_GAMEPAD_BUTTON_DPAD_RIGHT].Press();
    Check(input().throttle==1 && input().steering==1, "arrows and d-pad use local controls");

    for (int fps : {10,60,120,144,240}) {
        TestShip s;
        s.position = {128,128};
        s.heading = -pi/3;
        auto start = s.position;
        for (int i=0; i<fps; ++i) s.Advance(world,{1,0},false,1./fps);
        Check(s.heading==-pi/3 && std::abs(s.position.x-start.x-2.25) < 1e-8 && s.position.y<125,
              "W accelerates along the current heading");
        for (int i=0; i<3*fps; ++i) s.Advance(world,{-1,0},false,1./fps);
        Check(s.heading==-pi/3 && s.forwardSpeed==-Ship::reverseSpeed && s.position.x<start.x &&
              s.position.y>start.y && !s.exhaust.power && !s.drilling, "S keeps reversing beyond two seconds");
        for (double side : {-1.,1.}) {
            s.Reset();
            start = s.position;
            for (int i=0; i<fps; ++i) s.Advance(world,{0,side},false,1./fps);
            Check(s.position==start && std::abs(s.heading+side*pi/3)<1e-8 && !s.exhaust.power,
                  "A/D rotate continuously in place without thrust");
            for (double sign : {1.,-1.}) {
                s.Reset();
                s.Advance(world,{sign,side},false,.2);
                Check(std::abs(s.heading-side*pi/3)<1e-8 && sign*(s.position.x-start.x)>.1 &&
                      side*sign*(s.position.y-start.y)>.05 && std::abs(s.forwardSpeed-sign*1.8)<1e-8,
                      "steer through a forward or reverse arc at full throttle");
            }
        }
    }
    std::puts("PASS driving: independent W/S and A/D, reverse arcs, arrows, d-pad and manual override at 10-240 fps");
}

void MouseFollow() {
    Universe world;
    auto tip = [](Ship const& s) { return s.position + xx::XYd{std::cos(s.heading),std::sin(s.heading)}*Ship::tipReach; };
    auto distance = [&](Ship const& s, xx::XYd p) { auto d = tip(s)-p; return std::hypot(d.x,d.y); };
    for (int fps : {10,60,120,144,240}) {
        TestShip s;
        s.position = {128,128};
        for (xx::XYd target : {xx::XYd{135,128}, {129,117}, {125,123}, {133,132}}) {
            for (int i=0; i<fps*3; ++i) s.Advance(world,{.target=target},false,1./fps);
            Check(distance(s,target)<=.021 && !s.forwardSpeed && !s.movedThisFrame && !s.drilling,
                  "tip settles on each mouse target without orbiting");
        }
    }
    Ship s;
    s.position = {128,128};
    auto start = s.position;
    xx::XYd behind{120,128};
    for (int i=0; i<36; ++i) s.Tick(world,{.target=behind},false);
    Check(std::abs(std::abs(s.heading)-pi/2)<1e-8 && s.position==start && !s.forwardSpeed,
          "target behind turns the bow first without reversing");
    for (int i=0; i<360; ++i) s.Tick(world,{.target=behind},false);
    Check(distance(s,behind)<=.021, "turnaround leads with the drill");
    s.Reset();
    s.position = start;
    s.forwardSpeed = Ship::speed;
    xx::XYd close{129.8,128};
    for (int i=0; i<120; ++i) {
        s.Tick(world,{.target=close},false);
        Check(tip(s).x<=close.x && s.forwardSpeed>=0, "brake before the drill overshoots a close target");
    }
    Check(distance(s,close)<=.021 && !s.forwardSpeed, "steady arrival from full speed");
    close.x -= .6 * Ship::shipScale;
    for (int i=0; i<120; ++i) s.Tick(world,{.target=close},false);
    Check(distance(s,close)<=.021 && !s.heading && !s.forwardSpeed, "small pullback keeps the drill facing the cursor");
    auto center = s.position;
    s.Tick(world,{.target=center},false);
    Check(s.position==center && !s.heading, "no steering singularity at the ship center");
    s.heading = pi-.01;
    s.Tick(world,{.target=xx::XYd{120,127.5}},false);
    Check(s.heading < -3., "mouse aims across the angle wrap by the short turn");

    s.Reset();
    s.position = {130. - Ship::physicalTipReach,128.5};
    Put(world,130,128);
    xx::XYd rock{131.5,128.5};
    for (int i=0; i<120; ++i) {
        s.Tick(world,{.target=rock},false);
        Check(std::abs(s.position.x + Ship::physicalTipReach - 130.) < 1e-7
              && world.GetHealth(130,128)==10-(i+1)/12, "tracking drills through the obstacle at normal cadence");
    }
    for (int i=0; i<240; ++i) s.Tick(world,{.target=rock},false);
    Check(distance(s,rock)<=.021 && !s.forwardSpeed, "resume tracking after drilling through");
    std::puts("PASS mouse follow: tip arrival, rear target, braking, fine reverse and drilling at 10-240 fps");
}

void MouseAlongEdge() {
    xx::GameBase game;
    game.focused = true;
    game.windowSize = {1280,720};
    MiningCamera camera;
    camera.Init(1,3,xx::XY{13,6}*Universe::tile);
    camera.offset = game.windowSize * (-.5f*camera._1_scale);
    auto pointer = xx::MakeShared<MiningPointer>();
    pointer->following = true;
    // The screenshot has a one-cell opening in the ceiling at column 22.
    // The cursor is above the room, to the left of the material panel.
    Universe room({26,12});
    auto input = [&] { return Ship::DriveInput(game,pointer->Target(camera)); };
    for (int damage : {10,1}) {
        room.FillRoom(terra::Dirt);
        auto clear = [&](int y,int x0,int x1) {
            for (int x=x0; x<=x1; ++x) room.Dig({x,y,0});
        };
        clear(0,22,22);
        clear(1,5,15);
        clear(1,21,22);
        clear(2,4,19);
        clear(2,21,22);
        clear(3,3,22);
        clear(4,3,22);
        Ship s;
        s.position = {(1090.-16)/48,(157.-72)/48};
        s.heading = -73*pi/180;
        s.tuning.drill.damage = float(damage);
        game.HandleMouseMove({137,42});
        auto target = input().target;
        Check(target && target->y < 0,"cursor above the map keeps drill following active");
        int firstLeft = 0;
        for (int tick=1; tick<=(damage==10 ? 6 : 55)*SimulationClock::hz; ++tick) {
            s.Tick(room,input(),false);
            if (s.position.x < 21 && !firstLeft) firstLeft = tick;
        }
        auto tip = s.position + xx::XYd{std::cos(s.heading),std::sin(s.heading)}*Ship::tipReach;
        // Allow one more dirt block's worth of timed hits at the narrow opening.
        Check(firstLeft>0 && firstLeft<=(damage==10 ? 2 : 7)*SimulationClock::hz &&
              std::abs(tip.x-(137.-16)/48)<.021 && tip.y>=0 && tip.y<1 && !s.forwardSpeed && !s.drilling,
              "the drill travels left along the ceiling and stops under the cursor");
        for (int x=4; x<=16; ++x) Check(room.Get(x,0)==vacuum,"the route follows the top row");
    }
    // Start with the tip touching each boundary, pointing outwards. Changing
    // only the cursor's position along the margin should steer in either direction.
    room.Dig({13,6,DigCircle::maxRadius});
    for (bool vertical : {false,true}) for (bool farEdge : {false,true}) for (int sign : {-1,1}) {
        auto point = [=](double along, double gap) {
            if (farEdge) gap = (vertical ? 26 : 12)-gap;
            return vertical ? xx::XYd{gap,along} : xx::XYd{along,gap};
        };
        Ship ship;
        double middle = vertical ? 6 : 13;
        ship.position = point(middle,Ship::tipReach);
        ship.heading = vertical ? (farEdge ? 0 : pi) : (farEdge ? pi/2 : -pi/2);
        game.HandleMouseMove(camera.ToScreenPos(point(middle+sign*5,-.25)*Universe::tile));
        for (int i=0; i<3*SimulationClock::hz; ++i) ship.Tick(room,input(),false);
        auto tip = ship.position + xx::XYd{std::cos(ship.heading),std::sin(ship.heading)}*Ship::tipReach;
        auto error = tip - point(middle+sign*5,0);
        if (vertical) std::swap(error.x,error.y);
        Check(std::abs(error.x)<.021 && std::abs(error.y)<1 && !ship.drilling && !ship.forwardSpeed,
              "both directions along every margin lead to a reachable point on the edge");
    }
    std::puts("PASS mouse follow: top-left margin, one-hit and timed drilling, both directions on all four edges");
}

void MouseBackOut() {
    // The corner is (809,487) in the reference view, at 141 pixels per cell.
    // The tip rests on the right wall and the lower blade rests on the floor.
    constexpr double angle = 19*pi/180;
    const xx::XYd axis{std::cos(angle),std::sin(angle)};
    double tipGap = (Ship::drillRadius*axis.x - 373*axis.y)*Ship::designToCells
                  * Ship::drillPhysicsScale;
    for (int side : {1,-1}) for (int fps : {10,60,120,144,240}) {
        Universe world;
        auto row = [side](int y) { return side==1 ? y : 2*130-1-y; };
        auto rock = [&](int x, int y) { Put(world,x,row(y),terra::Cell(terra::firstCrystal)); };
        for (int x=125; x<=130; ++x) rock(x,130);
        for (int x=128; x<=130; ++x) rock(x,127);
        rock(127,126);
        rock(130,129);
        rock(130,128);
        rock(124,129);
        TestShip s;
        s.heading = side*angle;
        xx::XYd forward{axis.x,side*axis.y};
        s.position = xx::XYd{130,130-side*tipGap} - forward*Ship::physicalTipReach;
        auto start = s.position;
        xx::XYd mouse{130+(221.-809)/141,130+side*(201.-487)/141};
        // Pull the pointer away just before the next hit would land.
        for (int i=0; i<11; ++i) s.Tick(world,{1,0},false);
        Check(s.drilling && s.position==start, "drill starts pinned between both faces");
        double reversed = 0;
        for (int i=1; i<=3*fps; ++i) {
            s.Advance(world,{.target=mouse},false,1./fps);
            if (!s.ticks) continue;
            if (s.heading==side*angle) reversed = (start.x-s.position.x)/axis.x;
            if (s.ticks<=60 && s.heading==side*angle) {
                Check(s.forwardSpeed<0 && s.position.x<start.x &&
                      side*(s.position.y-start.y)<0 && !s.drilling && !s.exhaust.power,
                      "rear cursor backs straight out of the crystal corner without drilling");
            }
            Check(world.GetHealth(130,row(129))==50 && world.GetHealth(128,row(130))==50 &&
                  world.GetHealth(128,row(127))==50, "withdrawal leaves the wall, floor and ceiling intact");
        }
        auto miss = s.position + xx::XYd{std::cos(s.heading),std::sin(s.heading)}*Ship::tipReach - mouse;
        Check(std::hypot(miss.x,miss.y)<=.021 && !s.forwardSpeed && !s.drilling,
              "once clear the drill turns and settles on the rear cursor");
        if (side==1 && fps==120) std::printf("corner: backed %.3f cells, tip error %.4f cells\n",reversed,std::hypot(miss.x,miss.y));
    }
    Universe world;
    Put(world,126,128);
    Ship s;
    s.position = {127. + Ship::sternReach,128.5};
    s.Tick(world,{.target=xx::XYd{124,128.5}},false);
    Check(s.heading!=0 && !s.forwardSpeed && world.GetHealth(126,128)==10,
          "a wall flush with the stern leaves steering available instead of holding reverse");
    std::puts("PASS mouse follow: reverse out of mirrored mineral corners, then align the drill at 10-240 fps");
}

void MouseUnderLedge() {
    // The ledge corner is at (926,565), 141 pixels per cell. The nozzle
    // lip is flush with its underside, with the drill in the gap below.
    Universe world;
    auto rock = [&](int x, int y) { Put(world,128+x,128+y,terra::Cell(terra::firstCrystal)); };
    for (int y=-4; y<=2; ++y) {
        constexpr int first[]{-2,-2,-1,0,2,3,2};
        for (int x=first[y+4]; x<=4; ++x) rock(x,y);
    }
    rock(-4,1);
    for (int x=-4; x<0; ++x) rock(x,2);
    for (int x=-3; x<=2; ++x) rock(x,3);
    int slowest = 0;
    for (double angle : {66.,67.,68.,68.5,69.,70.,71.}) for (int x : {292,312,328,347,365}) for (int y : {143,165,189}) {
        Ship s;
        s.heading = angle*pi/180;
        double clearance = (Ship::sternReach - 3*Ship::designToCells)*std::sin(s.heading)
                         + 36*Ship::designToCells*std::cos(s.heading);
        s.position = {128+(995.-926)/141,128+clearance};
        auto start = s.position;
        xx::XYd mouse{128+(x-926.)/141,128+(y-565.)/141};
        // Speed can briefly reach zero when switching from reverse to a turn.
        // Check that the tip reaches the target and stays there.
        int lastMotion = 0;
        for (int tick=1; tick<=5*SimulationClock::hz; ++tick) {
            double before = s.heading;
            auto impact = s.Tick(world,{.target=mouse},false);
            Check(!impact.hit, "escape from the ledge without cutting the crystals");
            if (tick==1) Check(s.forwardSpeed<0 && s.position.x<start.x && !s.drilling,
                               "reverse along the ceiling on the first tick even with the nozzle blocked");
            if (s.movedThisTick || s.heading!=before) lastMotion = tick;
        }
        slowest = std::max(slowest,lastMotion);
        auto miss = s.position + xx::XYd{std::cos(s.heading),std::sin(s.heading)}*Ship::tipReach - mouse;
        Check(std::hypot(miss.x,miss.y)<=.021 && !s.forwardSpeed && !s.drilling,
              "a stern pressed against the stepped ceiling can escape and reach the cursor");
    }
    std::printf("PASS stepped ledge: 105 mouse/heading combinations, slowest arrival %.3fs\n",slowest*SimulationClock::step);
}

void MouseInNotch() {
    // Inside corner at (527,878) in the mining view, 141 pixels per cell.
    Universe world;
    int tested = 0;
    auto run = [&](int side, double angle, int mx, int my, double gap, bool reversing = false) {
        ++tested;
        world.chunks[0] = {};
        auto rowY = [side](int y) { return side==1 ? 128+y : 127-y; };
        auto row = [&](int y, int a, int b) {
            for (int x=a; x<=b; ++x) Put(world,128+x,rowY(y),terra::Cell(terra::firstCrystal));
        };
        row(-7,-4,0);
        for (int y=-6; y<=-5; ++y) row(y,-4,1);
        for (int y=-4; y<=-3; ++y) row(y,-4,2);
        row(-2,-3,3);
        row(-1,-2,3);
        row(0,0,3);
        row(1,1,2);
        row(2,1,1);
        row(2,-4,-3);
        row(3,-4,0);
        // The right fin reaches one face. Either the other fin or the lip
        // of the nozzle can be the first point to meet the second face.
        Ship s;
        s.heading = side*angle*pi/180;
        constexpr double aft = Ship::sternReach - (76-14)*Ship::designToCells;
        constexpr double width = 143*Ship::designToCells;
        double c = std::cos(s.heading), d = side*std::sin(s.heading);
        double ceiling = std::max(aft*d-width*c,
            (Ship::sternReach - 3*Ship::designToCells)*d - 36*Ship::designToCells*c);
        s.position = {128+aft*c-width*d-gap,128+side*(ceiling+(reversing ? 0 : gap))};
        if (reversing) s.forwardSpeed = -1.35;
        auto start = s.position;
        xx::XYd mouse{128+(mx-527.)/141,128+side*(my-878.)/141};
        // Use normal crystal health and damage for the pictured position.
        // Run the surrounding cases with the lab's fastest drill settings.
        bool sample = angle==119 && mx==953 && my==164 && gap==0 && side==1;
        if (!sample) s.tuning.drill = {50,10,30};
        int first = 0, last = 0;
        for (int tick=1; tick<=(sample ? 60 : 9)*SimulationClock::hz; ++tick) {
            auto impact = s.Tick(world,{.target=mouse},false);
            if (impact.hit && !first) {
                first = tick;
                if (sample) {
                    double moved = std::hypot(s.position.x-start.x,s.position.y-start.y);
                    Check(moved>0 && moved<.2 &&
                          (world.GetHealth(127,127)<50 || world.GetHealth(126,127)<50 ||
                           world.GetHealth(128,128)<50),
                          "small forward correction frees the stern and starts cutting the ledge");
                }
            }
            if (s.movedThisTick || s.drilling) last = tick;
        }
        auto miss = s.position + xx::XYd{std::cos(s.heading),std::sin(s.heading)}*Ship::tipReach - mouse;
        double error = std::hypot(miss.x,miss.y);
        Check(first>0 && first<=SimulationClock::hz, "pinned stern turns and starts cutting within one second");
        Check(world.GetHealth(125,rowY(2))==50, "the crystal behind the desired path stays intact");
        Check(error<=.021 && !s.forwardSpeed && !s.drilling, "drill through the ridge and settle on the cursor");
        if (sample) std::printf("notch: first hit %.3fs, stopped %.3fs, tip error %.4f cells\n",
                                first*SimulationClock::step,last*SimulationClock::step,error);
    };
    for (int side : {1,-1}) {
        for (double a : {116.,118.,118.8381,119.,120.,121.,123.}) for (int x : {918,953,991})
            for (int y : {130,164,196}) for (double gap : {0.,.005,.05}) run(side,a,x,y,gap);
        // A moving pose from the old repeating reverse/turn cycle.
        run(side,123.33,953,164,.05,true);
    }
    std::printf("PASS mouse follow: %d mirrored crystal notch approaches and arrivals\n",tested);
}

void GamepadDriving() {
    Universe world;
    xx::GameBase game;
    game.joys.Emplace().ClearValues(); // second controller at rest
    game.joys.Emplace().ClearValues();
    auto& axes = game.joys[1].axes;
    auto& x = axes[GLFW_GAMEPAD_AXIS_LEFT_X];
    auto& y = axes[GLFW_GAMEPAD_AXIS_LEFT_Y];
    auto& lt = axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER];
    auto& rt = axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER];
    std::optional<xx::XYd> target;
    auto input = [&] { return Ship::DriveInput(game,target); };
    for (float side : {-1.f,1.f}) {
        y = side;
        x = .15f;
        Check(!input().throttle && !input().steering, "ignore vertical stick travel and horizontal drift");
        x = side;
        Check(!input().throttle && input().steering==side, "full left/right stick matches A/D without thrust");
        x = side*.58f;
        Check(std::abs(input().steering-side*.5) < 1e-6, "horizontal deflection scales steering alone");
    }
    target = xx::XYd{132,126};
    x = 0;
    Check(input().target.has_value(), "vertical stick motion does not interrupt tracking");
    lt = rt = 1;
    Check(!input().target && !input().throttle, "equal trigger pressure cancels and takes manual control");
    rt = 0;
    Check(input().throttle==.5, "subtract partial RT from LT");
    lt = -1;
    Check(input().throttle==-.5, "half RT reverses even with another controller idle");
    x = -1;
    game.keyboard[GLFW_KEY_W].Press();
    Check(input().steering==-1 && input().throttle==1, "keyboard throttle can combine with stick steering");
    game.keyboard[GLFW_KEY_W].Release();
    game.joy.btns[GLFW_GAMEPAD_BUTTON_DPAD_RIGHT].Press();
    Check(input().steering==1 && input().throttle==-.5, "d-pad steering can combine with RT");
    game.joy.btns[GLFW_GAMEPAD_BUTTON_DPAD_RIGHT].Release();
    rt = -1;
    Check(!input().target, "stick takes steering from mouse");
    x = 0;
    Check(input().target.has_value(), "releasing the controller restores tracking");
    target.reset();

    for (int fps : {10, 60, 120, 144, 240}) {
        TestShip s;
        s.Reset();
        lt = 0;
        rt = -1;
        x = 0;
        for (int i = 0; i < fps*2; ++i) s.Advance(world,input(),false,1./fps);
        auto start = s.position;
        for (int i = 0; i < fps; ++i) s.Advance(world,input(),false,1./fps);
        Check(std::abs(s.position.x-start.x-Ship::speed*.5)<1e-6 && !s.heading, "half LT cruises at half speed");
        lt = -1;
        rt = 1;
        for (int i = 0; i < fps*3; ++i) s.Advance(world,input(),false,1./fps);
        Check(s.forwardSpeed==-Ship::reverseSpeed && !s.heading && !s.exhaust.power && s.position.x<start.x,
              "holding RT keeps reversing without a turnaround");
        for (double sign : {-1.,1.}) {
            s.Reset();
            x = float(sign);
            lt = float(sign);
            rt = -lt;
            Check(input().throttle==sign && input().steering==sign, "trigger and stick independent at full travel");
            for (int i = 0; i < fps; ++i) s.Advance(world,input(),false,1./fps);
            Check(std::abs(s.heading+sign*pi/3)<1e-8 && std::abs(s.forwardSpeed-sign*9)<1e-8,
                  "steer continuously under forward or reverse thrust");
        }
    }

    TestShip s;
    s.Reset();
    x = 0;
    lt = -1;
    rt = 1;
    auto back = input();
    s.heading = pi/4;
    auto start = s.position;
    for (int i = 0; i < 200; ++i) s.Tick(world,back,false);
    Check(s.heading == pi/4 && s.position.x < start.x && s.position.x == s.position.y, "reverse relative to heading");
    rt = -1;
    s.Tick(world,input(),false);
    Check(s.forwardSpeed < 0 && s.forwardSpeed > -Ship::reverseSpeed && !s.drilling, "reverse coasts after release");
    rt = 0;
    for (int i = 0; i < 100; ++i) s.Tick(world,input(),false);
    Check(s.heading == pi/4 && std::abs(s.forwardSpeed + .5*Ship::reverseSpeed) < .05,
          "partial RT backs straight at half reverse speed");
    rt = -1;
    for (int i = 0; i < 120; ++i) s.Tick(world, {}, false);
    Check(!s.forwardSpeed && !s.movedThisTick, "reverse comes to rest");
    s.Tick(world, back, false);
    s.Tick(world, back, false, false);
    Check(!s.forwardSpeed && !s.movedThisTick, "disabled controls stop reverse");

    s.Reset();
    Put(world,126,128);
    s.position = {128.5,128.5};
    const double sternStop = 127. + Ship::sternReach;
    for (int i = 0; i < 360; ++i) s.Tick(world, back, false);
    Check(s.position.x >= sternStop-1e-8 && s.position.x < sternStop+.00001 && !s.forwardSpeed && !s.heading &&
          world.GetHealth(126,128) == 10, "stern stops at wall without mining");
    std::puts("PASS gamepad: horizontal steering only, LT/RT, mixed inputs, sustained reverse and wall at 10-240 fps");
}

void CameraLook() {
    Universe world;
    Ship s;
    s.Reset();
    MiningCamera camera;
    constexpr int T = Universe::tile;
    auto point = [&] { return xx::XY(s.FollowPosition() * T); };
    auto screen = [&] { return camera.ToScreenPos(point()); };
    for (auto window : {xx::XY{1280,720}, xx::XY{720,540}, xx::XY{2560,1080}}) {
        auto center = window * .5f;
        camera.Init(window.y/720, 3);
        camera.offset = -center * camera._1_scale;
        for (int fps : {10,60,120,144,240}) {
            SimulationClock clock;
            auto move = [&](xx::XY mouse) {
                for (int i=0; i<fps; ++i)
                    for (int n=clock.Advance(1./fps); n>0; --n) camera.Tick(s,world,window,mouse,true,false);
            };
            camera.Place(point(),s,center);
            move(center.AddX(1));
            Check(screen().x<center.x && screen().x>center.x-1, "one pixel of mouse motion starts scouting");
            move(center.AddX(15));
            Check(screen().x<center.x-2 && screen().x>center.x-5, "motion inside the hull has a gentle response");
            move(center);
            Check(screen()==center, "exact center removes the offset");
            auto offset = [&](float distance) {
                move(center.AddX(center.x * distance));
                return (center.x - screen().x) / center.x;
            };
            auto inner = offset(.25f), middleLead = offset(.5f), outer = offset(.75f);
            Check(inner>.06f && inner<.09f && middleLead>.18f && middleLead<.25f,
                  "scouting responds early and stays proportional through the middle");
            Check(outer>middleLead && .64f-outer < 1.5f*(middleLead-inner),
                  "outer quarter avoids a sudden increase in camera travel");
            for (auto dir : {xx::XY{1,0},{0,-1},{-1,1},{-1,0},{0,1},{1,1}}) {
                auto mouse = center + dir*(center-1);
                move(mouse);
                auto expected = center - (mouse-center)*.64f;
                Check((screen()-expected).Mag()<.7f, "idle camera reveals the opposite side at every edge and corner");
            }
            auto start = screen();
            camera.Tick(s,world,window,start,true,false);
            auto middle = camera.Interpolate(.5).ToScreenPos(point());
            Check(start.x<middle.x && middle.x<screen().x && screen().x<center.x,
                  "camera eases back from an edge and interpolates between simulation ticks");
            move(start);
            Check(screen()==center, "returning the pointer to the displaced hull recenters without overshooting");
        }
    }

    xx::XY window{1280,720}, center = window*.5f, edge{1279,360};
    camera.Init(1,3);
    camera.offset = -center * camera._1_scale;
    camera.Place(point(),s,center);
    for (int i=0; i<120; ++i) {
        s.Tick(world,{1,0},false);
        camera.Tick(s,world,window,edge,true,false);
    }
    Check(screen().x>230 && screen().x<232 && s.forwardSpeed>0, "manual flight keeps the forward scouting area");
    auto before = camera.original;
    camera.Tick(s,world,window,center,false,false);
    Check(camera.original==before, "brush and UI cannot pull the camera back");
    auto pos = s.position;
    auto speed = s.forwardSpeed;
    camera.Place(point(),s,edge);
    camera.Tick(s,world,window,edge,true,false);
    Check(screen()==center && camera.Interpolate(0).original==point() && s.position==pos && s.forwardSpeed==speed,
          "camera reset centers immediately and waits for a fresh mouse move without stopping the ship");
    s.Reset();
    camera.Place(point(),s,center);
    auto mouse = center.AddX(300);
    auto goal = camera.ToLogicPos(mouse);
    for (int i=0; i<360; ++i) {
        s.Tick(world,{.target=xx::XYd(camera.AimPoint(mouse)/T)},false);
        camera.Tick(s,world,window,mouse,true,true);
        Check(camera.AimPoint(mouse)==goal, "camera movement preserves the selected world point");
    }
    Check(std::abs((s.position.x+Ship::tipReach)*T-goal.x)<.021*T && !s.forwardSpeed && screen().x<center.x-100,
          "drill stops on target while the camera looks ahead");
    Check(camera.AimPoint(mouse.AddX(1))==camera.ToLogicPos(mouse.AddX(1)), "one pixel retargets the drill");
    for (int i=0; i<360; ++i) {
        s.Tick(world,{.target=xx::XYd(camera.AimPoint(edge)/T)},false);
        camera.Tick(s,world,window,edge,true,true);
    }
    Check(screen().x>230 && screen().x<232 && s.forwardSpeed==Ship::speed, "edge aiming scouts ahead during continuous travel");

    // The downward-facing ship has stopped with its tip under the cursor,
    // just inside the continuous travel strip. Only the camera should move.
    s.Reset();
    s.heading = pi*.5;
    window = {2000,1128};
    center = window*.5f;
    mouse = {1100,914};
    camera.Init(1,75.f/T);
    camera.offset = -center * camera._1_scale;
    auto tip = point().AddY(Ship::tipReach*T);
    camera.Place(tip-(mouse-center)*camera._1_scale,s,mouse);
    auto start = s.position;
    for (int i=0; i<240; ++i) {
        s.Tick(world,{.target=xx::XYd(camera.AimPoint(mouse)/T)},false);
        camera.Tick(s,world,window,mouse,true,true);
    }
    Check(screen().y<center.y && screen().y>center.y-90 && s.position==start && !s.forwardSpeed,
          "looking down frees the forward view without pulling the ship past the tip");
    camera.Place(point(),s,center);
    for (int i=0; i<120; ++i) camera.Tick(s,world,window,center.AddY(1),true,true);
    Check(screen().y<center.y && screen().y>center.y-1, "follow mode also responds one pixel below center");
    window = {1280,720};
    center = window*.5f;
    Universe room({26,12});
    s.Spawn(room);
    camera.Init(1,5);
    camera.offset = -center * camera._1_scale;
    camera.Place(point(),s,center);
    for (int i=0; i<120; ++i) camera.Tick(s,room,window,window-1,true,false);
    Check(screen().x<center.x && screen().y<center.y && (camera.ToScreenPos(xx::XY(room.size)*T)-window).Mag()<.01f,
          "zoomed room stops scrolling when the far corner is visible");
    std::puts("PASS camera: scouting, center, edge travel, drill arrival, manual drive, room limits and interpolation at 10-240 fps");
}

void Shake() {
    Universe world;
    Put(world,130,128);
    Ship s;
    const xx::XYd startPos{130. - Ship::tipReach,128.5};
    s.position = startPos;
    MiningShake shake;
    xx::Camera camera, chart;
    auto center = xx::XY(s.position * Universe::tile);
    camera.Init(1, 3, center);
    camera.offset = {-200,-120};
    chart.Init(1, .01f, center);
    auto cell = camera.ToLogicPos({120,90});
    float tap{}, burst{};
    for (int tick = 1; tick <= 160; ++tick) {
        auto impact = s.Tick(world, {}, true);
        Check(impact.hit == (tick <= 120 && tick%12 == 0) && impact.destroyed == (tick == 120),
              "pulse only on damage or destruction, never on idle contact or empty space");
        shake.Tick(impact, tick);
        auto frame = shake.ForRendering(camera, .5);
        float pixels = (frame.ToScreenPos(center)-camera.ToScreenPos(center)).Mag();
        if (tick < 12 || tick >= 144) Check(!pixels, "camera is still before impact and returns to rest");
        if (tick < 120) tap = std::max(tap, pixels);
        else burst = std::max(burst, pixels);
        Check(shake.ForRendering(chart,1).original == center && camera.ToLogicPos({120,90}) == cell &&
              camera.original == center && s.position == startPos, "chart, brush and hull unaffected by shake");
    }
    Check(tap > 0 && tap <= 1.26f && burst > 0 && burst <= 3.51f, "bounded drill taps and break pulse");

    Put(world,126,128);
    s.position = {127. + Ship::sternReach,128.5};
    s.forwardSpeed = -Ship::reverseSpeed;
    float bump{};
    for (int tick = 161; tick <= 220; ++tick) {
        auto impact = s.Tick(world, {-1,0}, false);
        Check(!impact.hit && (impact.speedLost >= 3.) == (tick == 161), "one stern impact without damage");
        shake.Tick(impact, tick);
        float pixels = (shake.ForRendering(camera,1).original-center).Mag() * camera.scale;
        bump = std::max(bump, pixels);
        if (tick > 190) Check(!pixels, "holding against a wall does not keep the camera shaking");
    }
    Check(bump > 0 && bump <= 3.01f, "bounded rear collision pulse");
    std::puts("PASS camera shake: impacts, bounded pulses, decay, stable brush and star chart");
}

void Mining(Universe& world) {
    for (int fps : {10, 20, 60, 144, 240}) {
        double dt = 1./fps;
        for (int tier = 1; tier <= 5; ++tier) {
            constexpr int ids[]{0, terra::Dirt, terra::firstRock, terra::firstMetal, terra::firstGem, terra::firstCrystal};
            auto cell = terra::Cell(ids[tier]);
            Put(world,130,128,cell);
            TestShip s;
            constexpr double flush = 130. - Ship::physicalTipReach;
            s.position = {flush, 128.5};
            for (int i = 1; i <= fps*2; ++i) {
                s.Advance(world,{},false,dt);
                Check(std::abs(s.RotationSpeed() - 50.*s.ticks/240) < .0001, "idle drill ramps for two seconds");
            }
            Check(world.GetHealth(130,128) == 10*tier, "idle spin does no damage");
            s.tuning.drill = {80,1,10};
            for (int i = 1; i <= fps*tier; ++i) {
                s.Advance(world,{1,0},false,dt);
                Check(s.RotationSpeed() == 80, "new spin setting independent of damage");
                Check(world.GetHealth(130,128) == 10*tier-i*10/fps, "one hit per tick at every frame rate");
                Check(!s.movedThisFrame && !s.forwardSpeed && !s.exhaust.power, "drill stays flush and exhaust is off");
            }
            Check(world.Get(130,128) == vacuum, "tile broke on schedule");
            s.Advance(world,{1,0},false,SimulationClock::step);
            Check(s.position.x > flush && s.forwardSpeed < 1., "accelerate again after breakthrough");
        }
        std::printf("%d fps: drill ramp 2s, five terrain tiers 1/2/3/4/5s\n", fps);
    }
}

void Breakthrough() {
    for (int fps : {10,60,120,144,240}) {
        Universe room({128,32});
        room.FillRoom(terra::Dirt);
        TestShip s;
        s.Spawn(room);
        s.tuning.drill = {50,10,10};
        double start = s.position.x;
        for (int i=0; i<fps*3; ++i) s.Advance(room,{1,0},false,1./fps);
        Check(std::abs(s.position.x-start-36)<1e-6 && s.forwardSpeed==Ship::speed && s.exhaust.power==1,
              "two seconds to cruise, then full speed through consecutive one-hit tiles");
        for (int x=66; x<101; ++x) {
            Check(room.Get(x,15)==vacuum && room.Get(x,16)==vacuum && room.GetHealth(x,14)==10 && room.GetHealth(x,17)==10,
                  "the tip opens both sides of the seam and leaves neighboring rows alone");
        }
    }
    for (double angle : {pi/9, pi/4, pi/2, -pi/5, -pi*3/4}) {
        Universe room({96,96});
        room.FillRoom(terra::Dirt);
        Ship ship;
        ship.Spawn(room);
        ship.heading = angle;
        ship.forwardSpeed = Ship::speed;
        ship.tuning.drill = {50,10,1};
        auto expected = ship.position + xx::XYd{std::cos(angle),std::sin(angle)} * Ship::speed;
        for (int i=0; i<120; ++i) ship.Tick(room,{1,0},false);
        Check(std::hypot(ship.position.x-expected.x,ship.position.y-expected.y)<1e-6 && ship.forwardSpeed==Ship::speed,
              "one-shot tiles at the tip and flanks do not deflect diagonal travel");
    }
    Universe world;
    Ship s;
    constexpr double tip129 = 130. - Ship::tipReach;
    s.position = {tip129 - .05, 128};
    s.forwardSpeed = Ship::speed;
    s.tuning.drill = {50,10,10};
    Put(world,130,127,terra::Gold);
    Put(world,130,128);
    Put(world,131,128,Cell(terra::firstRock));
    BrokenTiles broken;
    auto impact = s.Tick(world,{.target=xx::XYd{150,128}},false,true,&broken);
    Check(impact.hit && impact.destroyed && !impact.speedLost && std::abs(s.position.x-(tip129+.1))<1e-7 &&
          s.forwardSpeed==Ship::speed && broken.count==2 && broken.tiles[0].sprite/terra::atlasCols==terra::Gold &&
          broken.tiles[1].sprite/terra::atlasCols==terra::Dirt, "a seam bursts into both materials and spends the rest of the step");
    Check(broken.treasureCount==1 && world.cargo.total==1 && world.cargo.counts[terra::Gold]==1,
          "a one-hit breakthrough releases gold but no dirt");
    for (int i=0; i<6; ++i) s.Tick(world,{1,0},false);
    impact = s.Tick(world,{1,0},false);
    Check(!s.forwardSpeed && std::abs(s.position.x-(131. - Ship::physicalTipReach))<1e-5 && world.GetHealth(131,128)==20,
          "hard rock immediately after soft ground still stops the hull");
    for (int i=0; i<21; ++i) s.Tick(world,{1,0},false);
    Check(world.GetHealth(131,128)==10,"the final blow of a multi-hit cut still waits for its cadence");
    for (int i=0; i<2; ++i) s.Tick(world,{1,0},false,true,&broken);
    Check(world.Get(131,128)==vacuum && broken.count==3, "normal timed destruction emits exactly one burst");

    s.Reset();
    s.position = {130. - Ship::physicalTipReach,128};
    s.forwardSpeed = Ship::speed;
    Put(world,130,127);
    Put(world,130,128,Cell(terra::firstRock));
    impact = s.Tick(world,{1,0},false);
    Check(impact.destroyed && impact.speedLost==Ship::speed && !s.forwardSpeed && s.position.x==130. - Ship::physicalTipReach &&
          world.Get(130,127)==vacuum && world.GetHealth(130,128)==20,"mixed seam keeps the hard contact solid");
    world.Damage(130,128,15);
    s.Reset();
    s.position = {130. - Ship::physicalTipReach,128};
    s.forwardSpeed = Ship::speed;
    impact = s.Tick(world,{1,0},false);
    Check(impact.destroyed && !impact.speedLost && s.forwardSpeed==Ship::speed, "a new approach can shatter weakened rock");
    s.Reset();
    s.position = {127. + Ship::sternReach,128.5};
    Put(world,126,128);
    s.forwardSpeed = -Ship::reverseSpeed;
    impact = s.Tick(world,{-1,0},false);
    Check(!impact.hit && !s.forwardSpeed && world.GetHealth(126,128)==10,"a one-hit tile still blocks the stern");
    s.position = {10,Ship::physicalTipReach};
    s.heading = -pi/2;
    s.forwardSpeed = Ship::speed;
    impact = s.Tick(world,{1,0},false);
    Check(!impact.hit && !s.forwardSpeed && s.position.y==Ship::physicalTipReach,"a strong drill cannot cut the boundary");
    Universe exact;
    Put(exact,130,128,Cell(terra::firstRock));
    exact.Damage(130,128,10);
    s.Reset();
    s.position = {130. - Ship::tipReach - .15,128.5};
    s.forwardSpeed = Ship::speed;
    impact = s.Tick(exact,{1,0},false);
    Check(impact.destroyed && !impact.speedLost && std::abs(s.position.x-(130. - Ship::tipReach))<1e-7,
          "a step ending exactly flush with weakened rock still makes a first strike");
    std::puts("PASS breakthrough: 36 cells in 3s from rest, seams, residual motion, hard stops and timed finishes");
}

void ReverseCut() {
    // The rim approaches the vertical face above a ledge and meets it first.
    Universe ledge;
    Put(ledge,128,128,Cell(terra::firstCrystal));
    Put(ledge,129,128,Cell(terra::firstCrystal));
    Ship ship;
    double ledgeAngle = std::atan2(75., 348.);
    xx::XYd ledgeForward{-std::cos(ledgeAngle), std::sin(ledgeAngle)};
    xx::XYd ledgeSide{-ledgeForward.y, ledgeForward.x};
    // Widest point of the collar rim on the side facing the ledge.
    constexpr double rimFwd = (309-14)*Ship::designToCells - Ship::sternReach;
    constexpr double rimRadius = Ship::drillRadius*Ship::designToCells;
    xx::XYd rimOffset = ledgeForward*rimFwd - ledgeSide*rimRadius;
    constexpr double gap = .35;
    xx::XYd rimContact{128, 128.05};
    ship.position = rimContact - ledgeForward*(-gap) - rimOffset;
    ship.heading = std::atan2(75.,-348.);
    auto start = ship.position;
    for (int i=0; i<SimulationClock::hz; ++i) ship.Tick(ledge,{-1,0},false);
    Check(ship.position.x>start.x+.3 && !ship.forwardSpeed && ship.drilling &&
          ledge.GetHealth(128,128)<50 && ledge.GetHealth(129,128)==50,
          "backing from above a ledge cuts the first crystal with the rim");

    // At 8 degrees the corner meets the middle of the exposed rear edge
    // (x=293..309), clear of the cone and collar. Mirror across the X axis.
    constexpr double angle = 8*pi/180, scale = Ship::designToCells;
    for (int side : {1,-1}) {
        auto forward = xx::XYd{-std::cos(angle),side*std::sin(angle)};
        auto out = xx::XYd{std::sin(angle),side*std::cos(angle)};
        auto flush = xx::XYd{128,128} - forward*((301-14)*scale - Ship::sternReach)
                   - out*((120+Ship::drillRadius)*.5*scale);
        int row = side>0 ? 128 : 127;
        for (int fps : {10,60,120,144,240}) {
            Universe world;
            Put(world,128,row,Cell(terra::firstCrystal));
            TestShip s;
            s.heading = side*(pi-angle);
            s.position = flush;
            s.tuning.drill = {50,10,10};
            while (s.ticks<48) s.Advance(world,{-1,0},false,1./fps);
            Check(s.drilling && !s.forwardSpeed && !s.exhaust.power && world.GetHealth(128,row)==10,
                  "reverse cuts the exposed rear blade at normal cadence without lighting exhaust");
            while (s.ticks<60) s.Advance(world,{},false,1./fps);
            Check(!s.drilling && world.GetHealth(128,row)==10, "release stops rear-edge mining");
            while (s.ticks<84) s.Advance(world,{-1,0},false,1./fps);
            Check(world.Get(128,row)==vacuum && s.forwardSpeed<0 && s.position.x>flush.x,
                  "reverse resumes through a broken ledge");
            Check(world.cargo.counts[terra::firstCrystal]==1, "rear blade collects the released crystal once");
        }
        Universe world;
        Put(world,128,row);
        Ship s;
        s.heading = side*(pi-angle);
        s.position = flush + forward*.03;
        s.forwardSpeed = -Ship::reverseSpeed;
        s.tuning.drill = {50,10,10};
        BrokenTiles broken;
        auto hit = s.Tick(world,{-1,0},false,true,&broken);
        auto expected = flush + forward*(.03-Ship::reverseSpeed*SimulationClock::step);
        Check(hit.destroyed && broken.count==1 && !hit.speedLost && s.forwardSpeed==-Ship::reverseSpeed &&
              std::hypot(s.position.x-expected.x,s.position.y-expected.y)<1e-7,
              "rear blade shatters a soft corner during the sweep and spends the remaining travel");
    }
    std::puts("PASS reverse cutting: mirrored ledges, timed hits, release and breakthrough at 10-240 fps");
}

void GroundAtlas() {
    namespace m = minerals;
    for (int id=terra::Cave; id<terra::materialCount; ++id) {
        int slot = id==terra::Cave ? 15 : id==terra::Surface ? 0 : id==terra::Dirt ? 1 :
                   id>=8 && id<20 ? id-6 : id<32 ? 14 : 15;
        Check(m::groundSlots[id]==slot, "every save ID uses its intended ground artwork");
        for (int k=0; k<m::span*2; ++k) {
            int x = Universe::side - m::span + k, y = Universe::width - 1 - k;
            auto first = uint16_t(id*terra::atlasCols), last = uint16_t(first+terra::atlasCols-1);
            int u = m::X(first,x,y), v = m::Y(first,y);
            Check(u==m::X(last,x,y) && v==m::Y(last,y), "edge mask and pose leave rock UVs fixed");
            Check(m::X(first,x,y-m::span)==m::X(first,x-1,y), "vertical wraps advance by one ground cell");
            Check(u==slot%m::columns*m::stride+m::extrude+(k+y/m::span)%m::span*m::size &&
                  v==slot/m::columns*m::stride+m::extrude+(m::span-1-k%m::span)*m::size,
                  "world-aligned ground continues across chunk and frame boundaries");
            Check(u+m::size<=m::width-m::extrude && v+m::size<=m::height-m::extrude,
                  "ground UVs stay inside atlas");
        }
    }
    std::puts("PASS ground: material slots, world alignment, chunk boundaries and stable UVs");
}

void Treasures() {
    namespace jewel = minerals::jewel;
    Universe room({26,12});
    for (int i=terra::Surface; i<terra::materialCount; ++i) {
        auto cell = Cell(i);
        bool precious = (i>=terra::Copper && i<=terra::Gold) || i>=terra::firstMetal;
        Check(HasTreasure(cell)==precious, "mineral classification covers every solid save ID");
        room.FillRoom(cell);
        room.ClearLaunchArea();
        BrokenTiles broken;
        auto sprite = room.TileIndex(3,4);
        Check(!room.Damage(3,4,1,&broken) && !broken.treasureCount && !room.cargo.total,
              "spawn and cracks leave cargo empty");
        room.Dig({3,5,0});
        auto exposed = room.TileIndex(3,4);
        Check(sprite!=exposed && sprite%terra::variants==exposed%terra::variants
              && minerals::X(sprite,3,4)==minerals::X(exposed,3,4) && minerals::Y(sprite,4)==minerals::Y(exposed,4),
              "newly exposed edges do not reroll the jewel or ground");
        Check(room.Damage(3,4,50,&broken) && !room.Damage(3,4,50,&broken) && broken.treasureCount==int(precious)
              && room.cargo.total==2*int(precious) && room.cargo.counts[i]==room.cargo.total,
              "only actual ore removal credits cargo, including without an effects buffer");
        if (precious) {
            Check(broken.treasures[0].sprite==exposed,"release retains original variant");
            Check(jewel::X(sprite)==jewel::X(exposed) && jewel::Y(sprite)==jewel::Y(exposed)
                  && jewel::X(sprite)==i%jewel::columns*jewel::stride+jewel::extrude
                  && jewel::Y(sprite)==i/jewel::columns*jewel::stride+jewel::extrude,
                  "ground and pickup share the high resolution frame for the save ID");
        }
    }
    room.FillRoom(terra::Gold);
    BrokenTiles broken;
    room.Dig({13,6,DigCircle::maxRadius},nullptr,&broken);
    Check(broken.count==32 && broken.treasureCount==128 && room.cargo.counts[terra::Gold]==26*12,
          "brush credits every tile beyond both visual budgets");
    TreasureFlight flight;
    flight.Tick(broken);
    xx::Camera camera;
    camera.Init(1,3.125f);
    flight.Prepare(camera,0,{10,5});
    auto first = flight.sprites.front();
    auto id = broken.treasures[0].sprite;
    Check(first.center==camera.ToScreenPos({8,8}), "lift starts at tile center at fractional zoom");
    for (int i=0; i<broken.treasureCount; ++i) {
        auto& sprite = flight.sprites[i];
        auto pose = jewel::poses[broken.treasures[i].sprite%terra::variants];
        Check(sprite.uv.x==jewel::X(id) && sprite.uv.y==jewel::Y(id) && sprite.uv.w==jewel::size
              && sprite.uv.h==jewel::size && sprite.angle==pose.angle && sprite.scale*sprite.uv.w==50*pose.scale,
              "lift preserves treasure artwork, scale and orientation across all gold variants");
    }
    int duration = flight.pickups.front().duration;
    for (int i=1; i<duration; ++i) flight.Tick({});
    flight.Prepare(camera,.99,{18,9});
    auto last = flight.sprites.front();
    auto distance = last.center - camera.ToScreenPos({18*16,9*16});
    Check(std::hypot(distance.x,distance.y)<1 && last.scale<.01f && first.uv.x==last.uv.x && first.uv.y==last.uv.y,
          "whole jewel shrinks into the moving ship without switching frames");
    for (int i=0; i<8; ++i) flight.Tick(broken);
    Check(flight.pickups.size()==TreasureFlight::maxPickups,"rapid brush pickups stay bounded");
    for (int i=0; i<SimulationClock::hz; ++i) flight.Tick({});
    Check(flight.pickups.empty(),"absorption finishes without drawing");
    std::puts("PASS treasures: all materials, release, cargo, moving target, brush overflow and expiry");
}

void Debris() {
    Universe room({26,12});
    room.FillRoom(Cell(48));
    Ship s;
    s.Spawn(room);
    s.position = {15. - Ship::tipReach, 6};
    s.tuning.drill = {50,10,10};
    BrokenTiles broken;
    auto sprite = room.TileIndex(15,5);
    for (int i=0; i<59; ++i) s.Tick(room,{},true,true,&broken);
    Check(!broken.count && room.GetHealth(15,5)==10,"a nonlethal hit produces no debris");
    s.Tick(room,{},true,true,&broken);
    Check(broken.count==2 && broken.tiles[0].sprite==sprite, "destruction retains the tile texture before removal");
    Check(broken.treasureCount==2 && room.cargo.counts[48]==2,"simultaneous drill hits release both crystals");
    TileDebris debris;
    xx::Camera camera;
    camera.Init(1,3);
    debris.Tick(broken);
    debris.Prepare(camera,0);
    Check(debris.bursts.front().uv==xx::XY{minerals::X(sprite,15,5),minerals::Y(sprite,5)},"shards use padded substrate UVs");
    size_t expectedPieces = 0, expectedTris = 0, firstTris = 0;
    for (int i=0; i<broken.count; ++i) {
        auto fracture = MakeTileFracture(broken.tiles[i].x, broken.tiles[i].y);
        for (auto const& shard : fracture.shards) {
            ++expectedPieces;
            expectedTris += shard.triangles.size();
            if (!i) firstTris += shard.triangles.size();
        }
    }
    Check(debris.bursts.size()==2 && debris.faces.size()==expectedTris*3 && debris.flashes.size()==2,
          "each broken tile splits into textured shards along its crack network with a brief flash");
    float area = 0;
    for (size_t i=0; i<firstTris*3; i+=3) {
        auto a = debris.faces[i+1].pos-debris.faces[i].pos, b = debris.faces[i+2].pos-debris.faces[i].pos;
        area += (a.x*b.y-a.y*b.x)*.5f;
    }
    Check(std::abs(area-48*48)<.05f,"unscattered shards cover one whole tile");
    TileDebris slow, fast;
    slow.settings.debrisPlayback = .01f;
    fast.settings.debrisPlayback = 3.f;
    slow.Tick(broken);
    fast.Tick(broken);
    for (int i=0; i<30; ++i) {
        slow.Tick({});
        fast.Tick({});
    }
    Check(!slow.bursts.empty() && fast.bursts.empty(),
          "playback speed scales shatter effect duration");
    auto first=debris.faces.front();
    for (int i=0; i<20; ++i) debris.Tick({});
    debris.Prepare(camera,.5);
    Check(debris.flashes.empty() && debris.faces.front().pos!=first.pos && debris.faces.front().uv==first.uv &&
          debris.faces.front().color.a<first.color.a, "shards scatter and fade while keeping their own texture");
    camera.Init(1,.01f);
    debris.Prepare(camera,0);
    Check(debris.faces.empty() && debris.facets.empty() && debris.shadows.empty(),"star chart suppresses subpixel debris");
    room.Dig({13,6,DigCircle::maxRadius},nullptr,&broken);
    Check(broken.count==broken.tiles.size() && !room.chunks[0].cells,"effect budget never limits brush edits");
    for (int i=0; i<20; ++i) debris.Tick(broken);
    Check(debris.bursts.size()==TileDebris::maxBursts, "rapid large strokes have bounded debris");
    for (int i=0; i<60; ++i) debris.Tick({});
    Check(debris.bursts.empty(), "debris expires even with no rendering");
    std::puts("PASS debris: texture, coverage, scatter, fade, brush budget and logic-only expiry");
}

void Collision(Universe& world) {
    TestShip s;
    auto& chunk = world.chunks[0];
    chunk = {};
    Put(world,130,128);
    Put(world,131,128);
    s.position = {127.7, 128.5};
    s.forwardSpeed = Ship::speed;
    s.Advance(world,{1,0},false,.15f);
    const double wall130Stop = 130. - Ship::physicalTipReach;
    Check(s.position.x <= wall130Stop+1e-5 && s.position.x > wall130Stop-1e-5, "high speed contact at tip");
    Check(!s.forwardSpeed && world.GetHealth(130,128) == 10, "no charge banked during flight");
    s.Advance(world,{},false,.1f);
    s.tuning.drill = {50, 3, 20};
    s.Advance(world,{},true,.15f);
    Check(world.GetHealth(130,128) == 1 && world.GetHealth(131,128) == 10, "tuned damage and no hit behind wall");
    s.Advance(world,{},true,.05f);
    Check(world.Get(130,128) == vacuum && world.GetHealth(131,128) == 10, "stationary drill breaks one layer");

    chunk = {};
    Put(world,130,128);
    s.Reset();
    auto touchingWall = xx::XYd{130. - Ship::physicalTipReach*std::cos(pi/24) - .0028,128.5};
    s.position = touchingWall;
    s.heading = -pi/24;
    s.Advance(world,{0,1},false,.05f);
    Check(s.position.x < touchingWall.x - .01 && std::abs(s.heading - pi/24) < 1e-6,
          "blocked rotation backs the hull off and completes the turn");
    Check(world.GetHealth(130,128) == 10, "torque recoil backs off without mining");
    s.Reset();
    s.position = touchingWall;
    s.heading = -pi/24;
    s.Advance(world,{},true,.1f);
    Check(world.GetHealth(130,128) < 10, "rotating cutting edge makes contact");

    chunk = {};
    Put(world,127,127);
    s.Reset();
    const xx::XYd ceilingStart{128. + .5*Ship::shipScale, 128. + .6*Ship::shipScale};
    s.position = ceilingStart;
    s.Advance(world,{0,1},false,.2f);
    Check(s.heading > .8 && s.position.y > ceilingStart.y + .2*Ship::shipScale && s.movedThisFrame,
          "turning against a ceiling pushes the fin and ship down");
    Check(world.GetHealth(127,127) == 10, "hull cannot mine");
    s.Advance(world,{1,-1},false,.2f);
    Check(std::abs(s.heading)<1e-8 && s.position.x > ceilingStart.x, "turn away from hull contact");

    chunk = {};
    for (int y = 126; y <= 135; ++y) Put(world,130,y);
    s.Reset();
    s.position = {128.5,128.5};
    s.heading = pi/4;
    s.forwardSpeed = Ship::speed;
    s.Advance(world,{1,0},false,.15f);
    Check(std::abs(s.position.x+Ship::physicalTipReach/std::sqrt(2.)-130.) < .00001 && s.position.y > 130.3, "slide along wall");
    Check(std::abs(s.exhaust.power-.7071f) < .001f, "slide speed scales exhaust");

    chunk = {};
    s.Reset();
    s.position = {1.5, 1.5};
    s.heading = -3*pi/4;
    s.forwardSpeed = Ship::speed;
    s.Advance(world, {1,0}, false, .2f);
    Check(std::abs(s.position.x-Ship::physicalTipReach/std::sqrt(2.)) < .00001 && !s.forwardSpeed, "solid world boundary");
}

void WingSteering() {
    // The wing is flush with a rock face while the motor steers into it.
    constexpr double aft = Ship::sternReach - (76-14)*Ship::designToCells;
    constexpr double fore = Ship::sternReach - (141-14)*Ship::designToCells;
    constexpr double width = 143*Ship::designToCells;
    constexpr double angle = -4*pi/180;
    auto reach = [&](double angle) {
        return width*std::cos(angle) + std::max(aft*std::sin(angle),fore*std::sin(angle));
    };
    for (int side : {1,-1}) for (int fps : {10,60,120,144,240}) {
        Universe world;
        int rock = side == 1 ? 127 : 128;
        Put(world,rock,128,terra::Cell(48));
        TestShip s;
        s.heading = -pi/2 + side*angle;
        // With the smaller hull the opposite 1-cell corridor wall is no longer
        // reachable; the wing still braces against the near wall and turns.
        s.position = {128+side*reach(angle),127.99};
        auto start = s.position;
        for (int i=1; i<=fps/5; ++i) {
            s.Advance(world,{0,double(side)},false,1./fps);
            if (!s.ticks) continue;
            double turned = side*(s.heading+pi/2);
            Check(turned > angle && side*(s.position.x-start.x)>0, "steer away from a pinned wing on the first tick");
            double gap = side*(s.position.x-128)-reach(turned);
            Check(gap >= -1e-7 && gap < .01, "wing follows the wall without penetrating or jumping away");
            if (s.ticks <= 4) Check(std::abs(turned-angle-s.ticks*pi/72) < 1e-8, "full steering rate while braced");
        }
        Check(side*(s.heading+pi/2) > .11 && side*(s.position.x-start.x) > .12*Ship::shipScale,
              "body shifts as the ship turns toward the wall");
        Check(world.GetHealth(rock,128)==50, "hull cannot mine while the wing braces");
    }

    Universe wall, empty;
    Put(wall,127,128);
    Ship s;
    s.heading = -pi/2 + angle;
    s.position = {128+reach(angle), 127.99};
    auto start = s.position;
    auto unbraced = s;
    unbraced.Tick(empty,{0,1},false);
    s.Tick(wall,{0,1},false);
    double kick = s.position.x-start.x;
    Check(unbraced.position == start && unbraced.heading == s.heading
          && kick > .02*Ship::shipScale && kick < .03*Ship::shipScale && !s.forwardSpeed,
          "only the wall supplies lateral momentum during a turn without thrust");
    for (int i=0; i<60; ++i) {
        double x = s.position.x;
        s.Tick(wall,{},false);
        double dx = s.position.x-x;
        Check(dx >= 0 && dx <= kick && !s.drilling && !s.exhaust.power, "wing impulse decays on release");
        if (!i) Check(dx > .015*Ship::shipScale && s.movedThisTick, "sideways momentum survives release");
        kick = dx;
    }
    Check(!s.movedThisTick && s.position.x-start.x < .2*Ship::shipScale && s.position.y == start.y
          && wall.GetHealth(127,128)==10,
          "wing rebound comes to rest without drift or mining");

    // As the ship passes vertical, the aft end replaces the forward end
    // as the point pressing against the wall, sometimes in the same tick.
    for (double tilt : {-2.,-1.,-.5,0.}) {
        s.Reset();
        double a = tilt*pi/180;
        s.heading = -pi/2+a;
        s.position = {128+reach(a), 127.99};
        s.Tick(wall,{0,1},false);
        Check(std::abs(s.heading+pi/2-a-pi/72) < 1e-8 && s.position.x >= 128+reach(a+pi/72)-1e-7,
              "transfer pressure between wing ends without interrupting the turn");
        auto p = s.position;
        s.Tick(wall,{0,1},false,false);
        s.Tick(wall,{},false);
        Check(s.position == p, "disabling flight clears the wing impulse");
    }

    // The tile's top-right corner can also press halfway along the wing.
    for (int side : {1,-1}) {
        Universe corner;
        Put(corner,side == 1 ? 127 : 128,128);
        s.Reset();
        s.heading = -pi/2 + side*angle;
        double mid = (aft+fore)*.5;
        s.position = {128+side*(width*std::cos(angle)+mid*std::sin(angle)),
                      128+width*std::sin(angle)-mid*std::cos(angle)};
        double x = s.position.x;
        s.Tick(corner,{0,double(side)},false);
        Check(side*(s.position.x-x) > .025*Ship::shipScale
              && std::abs(side*(s.heading+pi/2)-angle-pi/72) < 1e-8,
              "a tile corner pushing the middle of a wing also drives the turn");
    }
    std::puts("PASS wing steering: mirrored turns, wing impulse, release and corner contact at 10-240 fps");
}

void BladeSlide() {
    // A tile corner touches the sloping blade of the smaller drill cone.
    constexpr double slope = Ship::drillRadius/373;
    constexpr double radius = Ship::physicalDrillBaseRadius;
    constexpr double coneLength = Ship::physicalTipReach - Ship::physicalDrillBaseReach;
    constexpr double d0 = .2;
    for (int side : {1,-1}) for (int fps : {10,60,120,144,240}) {
        Universe world;
        int x = side == 1 ? 128 : 127;
        Put(world,x,127,terra::Cell(48));
        TestShip s;
        s.heading = -pi/2;
        s.position = {128-side*slope*d0, 128-d0+Ship::physicalTipReach};
        auto start = s.position;
        for (int i = 1; i <= fps*3/2; ++i) {
            s.Advance(world,{1,0},false,1./fps);
            double forward = start.y-s.position.y, clearance = side*(128-s.position.x);
            double allowed = std::min(radius, slope*std::min(d0+forward, coneLength));
            Check(clearance >= allowed-1e-6, "blade never crosses the corner");
            if (i == fps/5) {
                Check(forward > .05*Ship::shipScale && clearance > slope*d0+.015*Ship::shipScale,
                      "forward alone slides away from a single blade contact");
                Check(s.heading == -pi/2 && s.exhaust.power && world.GetHealth(x,127) < 50,
                      "slide keeps heading, thrust and contact damage");
            }
        }
        Check(s.position.y < 127.5 && std::abs(side*(128-s.position.x)-radius) < .03,
              "straight flight resumes once the collar clears the corner");
    }

    // At full speed the same corner sheds forward speed and slips along the blade.
    Universe corner;
    Put(corner,128,127,terra::Cell(48));
    Ship fast;
    fast.heading = -pi/2;
    fast.position = {128-slope*d0, 128-d0+Ship::physicalTipReach};
    auto fastStart = fast.position;
    fast.forwardSpeed = Ship::speed;
    fast.Tick(corner,{1,0},false);
    Check(fast.position.x < fastStart.x && fast.position.y < fastStart.y && fast.forwardSpeed < Ship::speed,
          "high speed impact redirects only the remaining travel along the blade");
    for (int i=0; i<24; ++i) fast.Tick(corner,{1,0},false);
    Check(fast.position.y < 127.2 && fast.forwardSpeed > 0,
          "after sliding clear of the corner the ship resumes forward flight");

    // The smaller hull now fits through a single-cell slot without touching walls.
    Universe slot;
    Put(slot,126,127);
    Put(slot,128,127);
    Ship s;
    s.heading = -pi/2;
    s.position = {127.5, 128.5};
    auto leftHealth = slot.GetHealth(126,127), rightHealth = slot.GetHealth(128,127);
    for (int i=0; i<90; ++i) s.Tick(slot,{1,0},false);
    Check(s.position.y < 127 && s.forwardSpeed > 0 &&
          slot.GetHealth(126,127) == leftHealth && slot.GetHealth(128,127) == rightHealth,
          "smaller hull fits through a single-cell slot without touching the walls");
    std::puts("PASS blade slide: forward-only, mirrored corners, clearance and single-cell slot at 10-240 fps");
}

void CornerSteering() {
    // A corner touches the blade 0.4 cells behind the tip. The second
    // tile leaves space to turn up. Repeat with the whole scene mirrored.
    for (int side : {1,-1}) {
        Universe world;
        int x = side == 1 ? 127 : 128;
        Put(world,x,128,terra::Cell(48));
        Put(world,side == 1 ? 129 : 126,126,terra::Cell(48));
        double angle = -pi/2 - side*36*pi/180;
        xx::XYd forward{std::cos(angle), std::sin(angle)};
        auto start = xx::XYd{128,128} - forward*1.1 - xx::XYd{forward.y,-forward.x}*(side*.4*Ship::drillRadius/373);
        TestShip s;
        auto place = [&] {
            s.Reset();
            s.position = start;
            s.heading = angle;
        };
        place();
        for (int i=1; i<=15; ++i) {
            s.Tick(world,{1,double(side)},false);
            double turned = i*2.5*pi/180;
            Check(std::abs(s.heading-angle-side*turned) < 1e-8, "steer away from the blade at full turn rate");
        }
        Check(s.position.y < start.y && world.GetHealth(x,128)==50, "turn up without mining into the corner");

        for (int fps : {10,60,120,144,240}) {
            place();
            for (int frame=0; frame<3*fps; ++frame) {
                s.Advance(world,{-1,0},false,1./fps);
                if (!s.ticks) continue;
                Check(s.position.y > start.y && side*(s.position.x-start.x) > 0 && s.forwardSpeed < 0 &&
                      !s.drilling && s.heading == angle, "back straight away from a trapped blade and keep reversing");
            }
            Check(s.forwardSpeed==-Ship::reverseSpeed, "sustained reverse clears the corner at full reverse speed");
        }
        place();
        s.forwardSpeed = 1.;
        s.Tick(world,{-1,0},false);
        Check(s.position.y > start.y && s.forwardSpeed < 0, "reverse immediately from a moving blade contact");
        s.Tick(world,{},false);
        s.Tick(world,{0,-double(side)},false);
        Check(side*(s.heading-angle) < 0, "release restores normal steering in open space");
    }
    std::puts("PASS corner steering: turn away, immediate reverse, hold and release on both blades at 10-240 fps");
}

void WallScrape() {
    constexpr double angle = 132.5*pi/180;
    // Steering into a wall (W+A) now uses torque recoil instead of scraping;
    // forward-only angled thrust still scrapes along the face.
    constexpr Ship::Input intoWall{1,0};
    auto tip = [](Ship const& s) { return s.position + xx::XYd{std::cos(s.heading),std::sin(s.heading)}*s.PhysicalTipReach(); };
    auto onWall = [&](double y) {
        TestShip s;
        s.heading = angle;
        s.position = xx::XYd{128,y} - xx::XYd{std::cos(angle),std::sin(angle)}*s.PhysicalTipReach();
        return s;
    };
    for (int fps : {10,60,120,144,240}) {
        // Tip on the left wall, just above a ledge. Turning farther left
        // would drive the cutting cone into the wall.
        Universe world;
        for (int y = 126; y <= 130; ++y) Put(world,127,y,terra::Cell(48));
        Put(world,128,130,terra::Cell(48));
        auto s = onWall(129.8);
        for (int i = 0; i < fps; ++i) {
            s.Advance(world, intoWall, false, 1./fps);
            auto p = tip(s);
            Check(p.x >= 128-1e-7 && p.y <= 130+1e-7, "scraping stays outside both faces");
            if (s.ticks == 24) Check(p.y > 129.87 && p.y < 129.96, "angled forward thrust still gives a slow slide");
        }
        auto p = tip(s);
        Check(std::abs(p.x-128)<1e-5 && std::abs(p.y-130)<1e-5, "slide reaches corner at all frame rates");
        Check(world.GetHealth(127,129)==40 && world.GetHealth(128,130)<50, "wall and floor take contact damage");
        for (int i=1; i<=12; ++i) {
            auto impact = s.Tick(world,intoWall,false);
            auto q = tip(s);
            double gap = std::hypot(q.x-p.x,q.y-p.y);
            Check(q.x >= 128-1e-7 && q.y <= 130+1e-7 && gap <= .04*Ship::shipScale, "bounded corner recoil");
            if (i == 4) Check(gap > .025*Ship::shipScale && q.x > 128 && q.y < 130, "drill briefly lifts from both faces");
            Check(impact.hit == (i==12) && (!impact.hit || gap<1e-5), "damage only after the drill returns");
        }
    }
    for (int rate : {1,7,10,23,30}) {
        Universe world;
        Put(world,127,128,terra::Cell(48));
        auto s = onWall(128.1);
        s.tuning.drill.hitsPerSecond = float(rate);
        double maxGap = 0;
        for (int i=1; i<=132; ++i) {
            auto impact = s.Tick(world,intoWall,false);
            auto p = tip(s);
            Check(std::abs(s.FollowPosition().x - (128-s.PhysicalTipReach()*std::cos(angle))) < 1e-5, "recoil does not move camera target");
            Check(!impact.hit || p.x < 128.00001, "no hits in mid-air");
            Check(world.GetHealth(127,128)==50-i*rate/120, "recoil preserves uneven hit intervals");
            maxGap = std::max(maxGap,p.x-128);
        }
        Check(maxGap > .025*Ship::shipScale && maxGap <= .036*Ship::shipScale && tip(s).y > 128.65 && tip(s).y < 128.8,
              "steady tangential travel during short rebounds");
    }
    Universe wall;
    for (int y = 126; y < 140; ++y) Put(wall,127,y,terra::Cell(48));
    auto fast = onWall(128.1);
    fast.forwardSpeed = Ship::speed;
    for (int i=0; i<120; ++i) fast.Tick(wall,intoWall,false);
    auto from = tip(fast);
    for (int i=0; i<60; ++i) fast.Tick(wall,intoWall,false);
    Check(from.y > 129 && tip(fast).y-from.y > .25 && tip(fast).y-from.y < .3,
          "fast glancing impact slows to controlled scraping");

    auto partial = onWall(128.1);
    for (int i=0; i<16; ++i) partial.Tick(wall,{.5,0},false);
    auto lifted = tip(partial);
    auto travel = .5*Ship::scrapeSpeed*std::sin(angle)*16/120;
    Check(lifted.x > 128 + .03*Ship::shipScale && std::abs(lifted.y-128.1-travel) < 1e-5, "analog scrape speed");
    partial.Tick(wall,{-1,0},false);
    Check(partial.forwardSpeed < 0 && tip(partial).x > lifted.x && partial.FollowPosition() == partial.position,
          "reverse immediately from mid-bounce");
    auto release = onWall(128.1);
    for (int i=0; i<16; ++i) release.Tick(wall,intoWall,false);
    release.Tick(wall,{},false);
    Check(!release.drilling && !release.exhaust.power && release.FollowPosition()==release.position,
          "release cancels contact movement");
    auto resting = release.position;
    for (int i=0; i<24; ++i) release.Tick(wall,{},false);
    Check(release.position==resting, "no drift after release");
    std::puts("PASS scrape: angled wall, corner, short recoil, steady camera and 1-30 hits/s at 10-240 fps");
}

void TorqueRecoil() {
    // Test room: the drill tip rests on a flat ceiling while the hull points
    // up-right (or up-left). Steering into the ceiling with no thrust must
    // shove the hull backward off the rock and keep turning at full rate.
    for (int side : {-1, 1}) for (int fps : {10, 60, 120, 144, 240}) {
        Universe world;
        for (int x = 116; x <= 140; ++x) Put(world,x,127,terra::Cell(48));
        TestShip s;
        double angle = side < 0 ? -pi/6 : -5*pi/6;
        xx::XYd axis{std::cos(angle),std::sin(angle)};
        s.heading = angle;
        s.position = xx::XYd{128.5, 128} - axis*s.PhysicalTipReach();
        auto start = s.position;
        for (int i = 0; i < fps/5; ++i) {
            s.Advance(world,{0,double(side)},false,1./fps);
            auto tip = s.position + xx::XYd{std::cos(s.heading),std::sin(s.heading)}*s.PhysicalTipReach();
            Check(tip.y >= 128 - 1e-7, "recoil turn keeps the tip outside the ceiling");
        }
        Check(side*(s.heading - angle) > 55*pi/180, "blocked turn still rotates at nearly full rate");
        Check(s.position.y > start.y + .1*Ship::shipScale && side*(s.position.x - start.x) > .1*Ship::shipScale,
              "torque recoil shoves the hull backward off the wall");
        Check(world.Get(128,127) == terra::Cell(48) && world.GetHealth(128,127) > 40,
              "torque recoil does not dig through the ceiling");
    }

    // Open space keeps the old in-place rotation: no recoil without contact.
    Universe open;
    TestShip free;
    free.position = {128,128};
    auto rest = free.position;
    for (int i = 0; i < 24; ++i) free.Tick(open,{0,-1},false);
    Check(free.position == rest && std::abs(free.heading + pi/3) < 1e-8, "free rotation stays in place");

    // With the stern against rock the hull cannot back off, so the turn
    // stalls instead of pushing through the obstacle.
    Universe pocket;
    for (int x = 116; x <= 140; ++x) Put(pocket,x,127,terra::Cell(48));
    for (int y = 126; y <= 134; ++y) Put(pocket,127,y,terra::Cell(48));
    TestShip pinned;
    pinned.heading = -pi/6;
    pinned.position = {128.9, 128.25};
    for (int i = 0; i < 60; ++i) pinned.Tick(pocket,{0,-1},false);
    Check(pinned.position.x >= 128 - 1e-7 && pocket.GetHealth(127,128) == 50,
          "a blocked stern still stops the recoil turn");

    // Scaled hulls need proportionally scaled recoil torque: a large ship
    // pressed into the ceiling must keep turning at full rate too.
    for (double scale : {2., 20., 50.}) {
        Universe ceiling;
        for (int x = 60; x <= 196; ++x) Put(ceiling, x, 127, terra::Cell(48));
        TestShip big;
        big.Reset();
        big.scale = scale;
        double angle = -pi/6;
        xx::XYd axis{std::cos(angle), std::sin(angle)};
        big.heading = angle;
        big.position = xx::XYd{128.5, 128} - axis*big.PhysicalTipReach();
        auto start = big.position;
        int turned = 0;
        for (int i = 0; i < 24; ++i) {
            auto before = big.heading;
            big.Tick(ceiling, {0,-1}, false);
            if (big.heading != before) ++turned;
        }
        Check(turned >= 22 && big.position.y > start.y + .002*scale
              && big.position.x < start.x - .002*scale,
              "scaled hull recoils off the ceiling without stalling");
    }
    // Holding W together with A must not cancel the torque recoil: while the
    // turn is blocked, A+W backs off and rotates on the same path as A alone.
    for (double scale : {1., 2., 20., 50.}) {
        Universe steeringWorld, thrustWorld;
        for (int x = 60; x <= 196; ++x) {
            Put(steeringWorld, x, 127, terra::Cell(48));
            Put(thrustWorld, x, 127, terra::Cell(48));
        }
        auto place = [&](TestShip& s) {
            s.Reset();
            s.scale = scale;
            double angle = -pi/6;
            xx::XYd axis{std::cos(angle), std::sin(angle)};
            s.heading = angle;
            s.position = xx::XYd{128.5, 128} - axis*s.PhysicalTipReach();
        };
        TestShip steering, thrust;
        place(steering);
        place(thrust);
        thrust.forwardSpeed = Ship::speed; // W already driving into the ceiling
        auto start = thrust.position;
        int turned = 0;
        for (int i = 0; i < 24; ++i) {
            auto before = thrust.heading;
            steering.Tick(steeringWorld, {0,-1}, false);
            thrust.Tick(thrustWorld, {1,-1}, false);
            turned += thrust.heading != before;
        }
        Check(turned >= 22 && std::abs(thrust.heading-steering.heading) < .01 &&
              thrust.position.y > start.y + .1*scale &&
              thrust.position.x < start.x - .1*scale &&
              thrustWorld.GetHealth(128,127) > 40,
              "A+W recoils off the ceiling and turns like A alone");
    }
    std::puts("PASS torque recoil: ceiling contact backs the hull off and turns, pinned stern stalls, scaled hulls keep turning");
}

void Health() {
    Check(Universe::MaxHealth(terra::Dirt) == 10, "weak terrain health");
    Check(Universe::MaxHealth(terra::Cell(48)) == 50, "strong terrain health");
    Universe world;
    auto& chunk = world.chunks[0];
    chunk.cells = std::make_unique<Universe::Cells>();
    chunk.cells->fill(terra::Dirt);
    chunk.health.reset();
    chunk.occupied = Universe::side * Universe::side;
    Check(world.GetHealth(128,128) == 10 && !chunk.health, "implicit full terrain health");
    for (int i = 0; i < 9; ++i) Check(!world.Damage(128,128,1), "partial terrain damage");
    Check(world.GetHealth(128,128) == 1, "remaining terrain health");
    Check(world.Damage(128,128,1) && world.Get(128,128) == vacuum, "terrain destruction");
    world.chunks[1].renderDirty = false;
    Check(world.Damage(255,128,10) && world.chunks[1].renderDirty, "refresh neighboring chunk");
    auto& right = world.chunks[1];
    auto& below = world.chunks[Universe::cols];
    auto& diagonal = world.chunks[Universe::cols+1];
    right.renderDirty = below.renderDirty = diagonal.renderDirty = false;
    world.Dig({235,235,1});
    Check(!right.renderDirty && !below.renderDirty && !diagonal.renderDirty,
          "interior digging keeps other light maps cached");
    world.Dig({252,252,1});
    Check(right.renderDirty && below.renderDirty && diagonal.renderDirty,
          "digging near a corner refreshes light across both seams and the diagonal");
    world.bodies.push_back({128,128,1600,0,1});
    world.IndexGiants();
    Check(world.Damage(129,128,10) && world.Get(129,128) == terra::Cave, "giant surface survives");
    Check(!world.Damage(129,128,10) && !world.GetHealth(129,128), "surface is passable");
}

void Spawn() {
    Universe world;
    constexpr int c = Universe::width/2;
    FillSolidChunks(world, c, c, 520);
    TestShip s;
    s.Spawn(world);
    const double spawnX = c + 2. - Ship::tipReach;
    s.Advance(world,{},true,.1f);
    Check(world.GetHealth(c+2,c-1) == 9 && world.GetHealth(c+2,c) == 9, "spawn tip at two-tile seam");
    s.Advance(world,{-1,0},false,.2f);
    Check(!s.heading && s.position.x < spawnX + 1e-5, "back away from the spawn wall");
    for (int i = 0; i < 12; ++i) s.Advance(world,{-1,0},false,.2);
    Check(!s.heading && std::abs(s.position.x-(c - 2 + Ship::sternReach)) < .00001 && !s.forwardSpeed &&
          world.GetHealth(c-3,c) == 10, "holding reverse in spawn does not turn or cut the rear wall");
    s.Spawn(world);
    Check(world.GetHealth(c+2,c) == 9, "respawn preserves wall damage");

    Universe savedWorld;
    Put(savedWorld, 128, 128, terra::Dirt);
    TestShip restored;
    restored.Spawn(savedWorld, Ship::Pose{{130.25, 128.5}, 1.25});
    Check(restored.position == xx::XYd{130.25, 128.5} && std::abs(restored.heading - 1.25) < 1e-12
          && restored.Interpolate(0).position == restored.position
          && std::abs(restored.Interpolate(0).heading - 1.25) < 1e-12,
          "saved pose spawn restores position, heading and first rendered pose");
    Check(savedWorld.Get(128, 128) == terra::Dirt, "saved pose spawn does not cut a launch area");

    {
        Universe landing;
        FillSolidChunks(landing, c, c, 520);
        auto carve = [&](int x, int y) {
            auto& chunk = landing.chunks[Universe::Id(x, y)];
            (*chunk.cells)[Universe::Index(x, y)] = vacuum;
            --chunk.occupied;
        };
        carve(c + 4, c + 2); // 3.9 cells from the entry point
        carve(c + 1, c - 4); // 3.5 cells: nearest
        TestShip s2;
        s2.Spawn(landing);
        Check(s2.position == xx::XYd{c + 1.5, c - 3.5} && !s2.heading
              && landing.Get(c, c) == terra::Dirt && landing.Get(c + 4, c + 2) == vacuum
              && landing.Get(c - 2, c - 2) == terra::Dirt,
              "spawn lands in the nearest empty cell without digging");
    }
    {
        Universe distant;
        FillSolidChunks(distant, c, c, 520);
        auto carve = [&](int x, int y) {
            auto& chunk = distant.chunks[Universe::Id(x, y)];
            (*chunk.cells)[Universe::Index(x, y)] = vacuum;
            --chunk.occupied;
        };
        carve(c + 502, c); // 501 cells away: beyond the search radius
        TestShip s3;
        s3.Spawn(distant);
        Check(s3.position == xx::XYd{c + 2. - Ship::tipReach, double(c)}
              && distant.Get(c, c) == vacuum && distant.Get(c - 2, c - 2) == vacuum
              && distant.Get(c + 2, c) == terra::Dirt && distant.Get(c + 502, c) == vacuum,
              "spawn digs the launch area when the nearest gap is beyond 500 cells");
    }
}

void RoomTerrain() {
    for (Universe::Size size : {Universe::Size{20,12}, {22,16}, {26,12}, {40,12}, {256,256}}) {
        Universe gallery(size);
        Ship ship;
        gallery.FillTreasureRoom();
        ship.Spawn(gallery);
        Check(gallery.chunks[0].occupied == 48 && gallery.cargo.total == 0, "all samples survive spawn");
        int count = 0;
        for (int y=0; y<size.y; ++y) for (int x=0; x<size.x; ++x) {
            Cell cell = gallery.Get(x,y);
            if (cell == vacuum) continue;
            Check(HasTreasure(cell) && gallery.GetHealth(x,y) == Universe::MaxHealth(cell), "full health treasure sample");
            Check(y+1 < size.y && gallery.Get(x,y+1) == vacuum && (x < size.x/2-2 || x >= size.x/2+2),
                  "clear caption row and launch corridor");
            Check(gallery.TileIndex(x,y)/terra::atlasCols == cell, "gallery uses matching atlas row");
            ++count;
        }
        BrokenTiles broken;
        gallery.Dig({0,0,DigCircle::maxRadius}, nullptr, &broken);
        Check(count == 48 && broken.treasureCount == 48 && gallery.cargo.total == 48 && !gallery.chunks[0].cells,
              "gallery samples are independently collectable");
        for (int id=0; id<terra::materialCount; ++id)
            Check(gallery.cargo.counts[id] == (HasTreasure(Cell(id)) ? 1u : 0u), "exactly one sample per two-layer material");
        gallery.FillTreasureRoom();
        Check(!gallery.cargo.total && gallery.chunks[0].occupied == 48, "gallery refill resets cargo");
    }
    std::puts("PASS gallery: 48 distinct two-layer materials, spawn, captions, pickup and refill");
    Universe room({26,12});
    Ship s;
    Check(room.chunks.size()==1 && room.IsRoom(), "room has an independent single chunk");
    for (int id=terra::Surface; id<terra::materialCount; ++id) {
        auto kind = Cell(id);
        room.FillRoom(kind);
        s.Spawn(room);
        Check(s.position==xx::XYd{13 - (Ship::tipReach - Ship::sternReach) * .5, 6}
              && s.Interpolate(0).position==s.position && !s.heading,
              "room spawn centers the hull and first rendered pose agrees");
        for (int y=0; y<room.size.y; ++y) for (int x=0; x<room.size.x; ++x) {
            Cell expected = x>=11 && x<15 && y>=4 && y<8 ? vacuum : kind;
            Check(room.Get(x,y)==expected && room.GetHealth(x,y)==Universe::MaxHealth(expected),
                  "refill restores every tile at full health except the launch area");
        }
        s.position = {15. - Ship::tipReach, 6};
        for (int i=0; i<12; ++i) s.Tick(room,{},true);
        Check(room.GetHealth(15,6)==Universe::MaxHealth(kind)-1, "room uses regular drill damage");
        room.Dig({0,0,2});
        Check(room.Get(0,0)==vacuum && room.Get(3,0)==kind, "room brush clips at the corner");
    }
    room.Dig({13,6,DigCircle::maxRadius});
    Check(!room.chunks[0].cells && !room.chunks[0].health, "large brush can clear a whole room");
    for (double angle : {0.,pi*.5,pi,-pi*.5}) {
        s.Spawn(room);
        s.heading = angle;
        for (int i=0; i<300; ++i) s.Tick(room,{1,0},false);
        auto tip = s.position + xx::XYd{std::cos(angle),std::sin(angle)}*s.PhysicalTipReach();
        double gap = std::min({tip.x,tip.y,room.size.x-tip.x,room.size.y-tip.y});
        Check(gap>=-1e-7 && gap<1e-5 && !s.forwardSpeed, "all four room edges stop a moving ship");
    }
    room.FillRoom(terra::Dirt);
    Check(room.chunks[0].occupied==26*12 && room.GetHealth(25,11)==10, "submit restores a completely cleared room");
    std::puts("PASS test room: all solid materials, HP reset, drill, brush, spawn and four boundaries");
}

void Tunnel() {
    Universe world;
    for (xx::XY input : {xx::XY{1,0}, {1,1}, {0,-1}, {-1,1}, {-1,0}, {.8f,.35f}}) {
        auto& chunk = world.chunks[0];
        chunk = {};
        chunk.cells = std::make_unique<Universe::Cells>();
        chunk.cells->fill(terra::Dirt);
        chunk.occupied = Universe::side * Universe::side;
        for (int y=126; y<130; ++y) for (int x=126; x<130; ++x) world.Dig({x,y,0});
        TestShip s;
        s.position = {128.5,128};
        Ship::Input follow{.target=s.position+xx::XYd(input)*40};
        s.tuning.drill = {50,10,30};
        for (int i=0; i<240; ++i) {
            s.Advance(world,follow,false,1.f/60);
            Check(terra::Empty(world.Get(int(s.position.x),int(s.position.y))), "tunnel stays open under hull");
        }
        double progress = (s.position.x-128.5)*input.x + (s.position.y-128)*input.y;
        if (progress < 3.) std::printf("input %.2f,%.2f at %.5f,%.5f heading %.4f\n", input.x,input.y,s.position.x,s.position.y,s.heading);
        Check(progress >= 3., "sustained mining in solid terrain");
    }
}

void Settings() {
    std::istringstream legacy("length 1.2345\nunknown 4\nwidth 9\nfade_start 0.92\nfade_end 0.45\n");
    auto s = ShipSettings::Read(legacy);
    Check(s.drill.rotationFramesPerSecond == 50 && s.drill.damage == 1 && s.drill.hitsPerSecond == 10,
          "missing drill settings use defaults");
    Check(s.exhaust.length == 1.2345f && s.exhaust.width == 2.2f, "legacy precision and limits");
    Check(s.exhaust.tailFadeEnd >= s.exhaust.tailFadeStart + .01f, "load repairs reversed fade");
    s.exhaust.tailFadeEnd = .45f;
    s.FixFadeRange(true);
    Check(std::abs(s.exhaust.tailFadeStart - .44f) < 1e-6f, "fade end moves start");
    std::istringstream limits("drill_speed 201\ndrill_damage 4.7\ndrill_hps 0\n");
    auto d = ShipSettings::Read(limits).drill;
    Check(d.rotationFramesPerSecond == 180 && d.damage == 5 && d.hitsPerSecond == 1, "integer drill controls");
    for (auto& def : settings) {
        auto r = def.range;
        Check(std::abs(r.FromSlider(-1)-r.min) < 1e-6f && std::abs(r.FromSlider(2)-r.max) < 1e-6f,
              "slider endpoints");
        def.get(s) = r.FromSlider(.37);
        Check(r.FromSlider(r.Normalize(def.get(s))) == def.get(s), "slider quantization stable");
    }
    s.FixFadeRange();
    std::stringstream data;
    s.Write(data);
    auto loaded = ShipSettings::Read(data);
    for (auto& def : settings) Check(def.get(s) == def.get(loaded), "all tuning fields round-trip");

    std::istringstream fractureInput("crack_cells 99\ncrack_branches -3\ncrack_jagged 1.5\n"
                                     "debris_life 0.8\ndebris_playback 5\nunknown 4\n");
    auto fractal = FractureSettings::Read(fractureInput);
    Check(fractal.crackCells == 10 && fractal.crackBranches == 0
          && std::abs(fractal.crackJaggedness - 1.5f) < 1e-6f
          && std::abs(fractal.debrisLife - .8f) < 1e-6f
          && fractal.debrisPlayback == 3.f
          && fractal.debrisSpeed == 1.f,
          "fracture settings clamp, keep defaults and ignore unknown keys");
    for (auto& def : fractureSettings) {
        auto r = def.range;
        Check(std::abs(r.FromSlider(-1)-r.min) < 1e-6f && std::abs(r.FromSlider(2)-r.max) < 1e-6f,
              "fracture slider endpoints");
        def.get(fractal) = r.FromSlider(.37);
        Check(r.FromSlider(r.Normalize(def.get(fractal))) == def.get(fractal),
              "fracture slider quantization stable");
    }
    std::stringstream fractureData;
    fractal.Write(fractureData);
    auto fractureLoaded = FractureSettings::Read(fractureData);
    for (auto& def : fractureSettings)
        Check(def.get(fractal) == def.get(fractureLoaded), "all fracture fields round-trip");
    auto root = std::filesystem::temp_directory_path()
              / ("terra_star_ship3_settings_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::remove_all(root);
    {
        SettingsStore store;
        store.Open(SettingsPath(root));
        Check(store.LoadShip().drill.rotationFramesPerSecond == 50, "missed settings use defaults");
        store.SaveShip(s);
        store.SaveFracture(fractal);
        auto shipFromDisk = store.LoadShip();
        for (auto& def : settings)
            Check(def.get(s) == def.get(shipFromDisk), "ship settings persist in settings.mdb");
        auto fractureFromDisk = store.LoadFracture();
        for (auto& def : fractureSettings)
            Check(def.get(fractal) == def.get(fractureFromDisk), "fracture settings persist in settings.mdb");
    }
    {
        SettingsStore reopened;
        reopened.Open(SettingsPath(root));
        auto shipFromDisk = reopened.LoadShip();
        auto fractureFromDisk = reopened.LoadFracture();
        for (auto& def : settings)
            Check(def.get(s) == def.get(shipFromDisk), "ship settings reopen from settings.mdb");
        for (auto& def : fractureSettings)
            Check(def.get(fractal) == def.get(fractureFromDisk), "fracture settings reopen from settings.mdb");
    }
    std::filesystem::remove_all(root);
    std::puts("PASS settings: legacy files, slider ranges, fade constraints, fracture settings and round-trip");
}

void LabEstimates() {
    Universe world;
    for (int rate : {1,7,10,23,30}) {
        for (auto id : {int(terra::Dirt), terra::firstRock, terra::firstMetal, terra::firstGem, terra::firstCrystal}) {
            Put(world,130,128,terra::Cell(id));
            Ship s;
            s.position = {130. - Ship::tipReach,128.5};
            s.tuning.drill = {50,4,float(rate)};
            int ticks = s.tuning.drill.TicksToBreak(world.GetHealth(130,128));
            for (int i = 1; i < ticks; ++i) s.Tick(world,{},true);
            Check(world.GetHealth(130,128) > 0, "lab estimate: still intact a tick before");
            s.Tick(world,{},true);
            Check(world.Get(130,128) == vacuum, "lab estimate: break on predicted tick");
        }
    }
    std::puts("PASS lab estimates: all five tiers at 1, 7, 10, 23 and 30 hits/s");
}

void FixedStep() {
    SimulationClock clock;
    Check(clock.Advance(1./240) == 0 && clock.fraction == .5, "high refresh retains partial tick");
    Check(clock.Advance(1./240) == 1 && clock.fraction == 0, "partial ticks combine");
    Check(clock.Advance(5.) == 30, "bounded catch-up after suspension");

    Universe world;
    Ship s;
    s.position = {128,128};
    s.heading = pi-.01;
    s.Tick(world,{1,1},false);
    auto pose = s.Interpolate(.5);
    Check(pose.heading > pi && std::abs(pose.position.x-(128+s.position.x)*.5) < 1e-10,
          "interpolate position and short turn through angle wrap");

    // Mixed render intervals sum to one second. Compare every tick against
    // a run with no rendering, including a turn, a wall and a 7 Hz drill.
    Universe reference;
    for (auto* w : {&world,&reference}) for (int y=117; y<=139; ++y) Put(*w,132,y,terra::Cell(48));
    TestShip a;
    Ship b;
    a.position = b.position = {130. - Ship::tipReach,128.5};
    a.tuning.drill = b.tuning.drill = {92,2,7};
    for (int second=0; second<3; ++second) {
        Ship::Input input{1.,second < 2 ? 0. : 1.};
        for (int ms : {1,3,4,9,16,20,37,60,75,100,125,150,180,220}) {
            int before = a.ticks;
            a.Advance(world,input,false,ms*.001);
            a.PrepareRotation(a.clock.fraction);
            for (int i=before; i<a.ticks; ++i) b.Tick(reference,input,false);
            Check(a.position == b.position && a.heading == b.heading && a.forwardSpeed == b.forwardSpeed &&
                  a.RotationSpeed() == b.RotationSpeed() && world.GetHealth(132,128) == reference.GetHealth(132,128),
                  "jittered frame pacing equals logic-only run");
        }
        Check(a.ticks == (second+1)*120, "no lost time on uneven render frames");
        if (second == 1) Check(world.GetHealth(132,128) == 32, "seven hits per second after impact");
    }
    std::puts("PASS mixed 1-220 ms frames: 360 fixed ticks, identical to logic-only run");
}
void FogOfWar() {
    Universe legacy;
    Check(legacy.IsExplored(128,128) && legacy.IsExplored(Universe::width-1,Universe::width-1),
          "hand-built worlds remain fully explored");
    Universe world;
    world.Fill(2026);
    Check(!world.bodies.empty() && !world.giants.empty(), "plan keeps the star catalogue");
    int generated = 0;
    for (auto& chunk : world.chunks) generated += chunk.generated;
    Check(generated == Universe::count, "plan generates every terrain chunk up front");
    constexpr int c = Universe::width / 2;
    Check(!world.IsExplored(c,c) && world.chunks[Universe::Id(c,c)].generated,
          "world starts fully generated under fog");
    int revealed = world.RevealCircle(c + .5, c, Ship::initialVisionRadius);
    Check(revealed > 0 && world.IsExplored(c,c) && world.IsExplored(c+59,c) && !world.IsExplored(c+64,c),
          "ship vision reveals only its radius");
    auto& center = world.chunks[Universe::Id(c,c)];
    Check(center.generated && center.cells && center.revision == 1,
          "revealed chunk was already generated and is marked for saving");
    Check(world.Get(c,c) != vacuum, "generated spawn chunk contains its planet terrain");

    // The same seed produces identical baked chunks.
    Universe other;
    other.Fill(2026);
    other.RevealCircle(c + .5, c, Ship::initialVisionRadius);
    Check(world.bodies.size() == other.bodies.size()
          && *world.chunks[Universe::Id(c,c)].cells == *other.chunks[Universe::Id(c,c)].cells,
          "asset baking is deterministic");

    // Fog only marks minimap exploration: generated terrain stays interactive
    // even before the vision circle reaches it.
    int hx = 0, hy = 0;
    for (int y = c; y < c+200 && !hx; ++y)
        for (int x = c+20; x < c+200; ++x)
            if (!world.IsExplored(x, y) && world.Get(x, y) != vacuum) { hx = x; hy = y; break; }
    Check(hx && Universe::Id(hx, hy) == Universe::Id(c, c), "unexplored terrain exists in the generated chunk");
    auto hp = world.GetHealth(hx, hy);
    Check(hp > 1 && !world.Damage(hx, hy, 1) && world.GetHealth(hx, hy) == hp - 1,
          "unexplored generated terrain can be damaged");
    BrokenTiles hiddenCuts;
    world.Dig({hx, hy, 0},nullptr,&hiddenCuts);
    Check(world.Get(hx, hy) == vacuum, "unexplored generated terrain can be mined");
    Check(!world.IsExplored(hx, hy), "mining does not mark minimap exploration");
    world.RevealCircle(hx, hy, 4);
    Check(world.IsExplored(hx, hy), "ship vision marks nearby minimap fog as explored");
    auto revision = world.exploredRevision;
    Check(world.RevealCircle(c + .5, c, Ship::initialVisionRadius) == 0
          && world.exploredRevision == revision, "repeating a reveal is a no-op");

    // The reveal circle spans 60 tiles around the ship centre.
    Universe probe;
    probe.Fill(2026);
    constexpr int px = 202, py = 202;
    probe.RevealCircle(px, py, Ship::initialVisionRadius);
    Check(probe.IsExplored(px+60, py) && !probe.IsExplored(px+64, py),
          "vision radius covers 60 tiles");

    // Camera bounds keep the hull between 1/4 and 1/50 of viewport height.
    auto [minZoom, maxZoom] = Ship::ZoomLimits(720.f);
    Check(std::abs(Ship::visualHeight / Universe::tile - 410.*Ship::lengthInCells/668) < 1e-5 &&
          std::abs(Ship::visualHeight * maxZoom / 720.f - Ship::maxScreenFraction) < 1e-5f
          && std::abs(Ship::visualHeight * minZoom / 720.f - Ship::minScreenFraction) < 1e-5f,
          "camera zoom limits match ship screen-size fractions");

    Universe bulk;
    Body probeBody{12345, 23456, 180, 2, 12345};
    bulk.chunks.clear();
    bulk.chunks.resize(Universe::count);
    bulk.bodies = {probeBody};
    bulk.IndexGiants();
    Check(bulk.GenerateAll(), "generate all fills missing chunks");
    bool allGenerated = true;
    for (auto const& chunk : bulk.chunks) allGenerated &= chunk.generated;
    Check(allGenerated && !bulk.chunks[0].cells && bulk.chunks[0].occupied == 0,
          "generate all marks every chunk generated including empty space");
    Check(!bulk.GenerateAll(), "generate all is a no-op once the map is generated");
    std::puts("PASS fog: baked planning, ship vision radius, minimap-only fog, open mining, determinism and zoom bounds");
}

void ViewportReveal() {
    Universe world;
    world.Fill(2026);
    int revealed = world.RevealRect(200, 300, 208, 304);
    Check(revealed == 2, "rect reveal touches every intersected fog block");
    Check(world.IsExplored(200, 300) && world.IsExplored(207, 303)
          && !world.IsExplored(208, 300) && !world.IsExplored(200, 304),
          "rect reveal matches block intersection");
    Check(world.chunks[Universe::Id(200, 300)].generated,
          "rect reveal prepares terrain on demand");
    auto revision = world.exploredRevision;
    Check(revision == 1 && world.RevealRect(200, 300, 208, 304) == 0
          && world.exploredRevision == revision,
          "repeated rect reveal is a no-op");
    Check(world.RevealRect(-100, -100, -10, -10) == 0
          && world.RevealRect(Universe::width + 10.0, 0, Universe::width + 20.0, 10) == 0,
          "outside rect reveal does nothing");
    Check(world.RevealRect(209.5, 301.5, 210.5, 302.5) == 1
          && world.IsExplored(208, 300) && !world.IsExplored(212, 300),
          "partial overlap reveals only touched blocks");

    // 100x viewport rectangle around the spawn at default near view.
    Universe wide;
    wide.Fill(2026);
    double c = Universe::width * .5;
    double halfW = 26.6667 * 50.0, halfH = 15.0 * 50.0;
    int huge = wide.RevealRect(c - halfW, c - halfH, c + halfW, c + halfH);
    Check(huge > 200000 && wide.IsExplored(int(c) - 1200, int(c) - 600)
          && !wide.IsExplored(int(c) - 1500, int(c) - 600),
          "100x viewport rectangle reveals the scaled area");
    auto wideRevision = wide.exploredRevision;
    Check(wide.RevealRect(c - halfW, c - halfH, c + halfW, c + halfH) == 0
          && wide.exploredRevision == wideRevision,
          "repeating the 100x viewport reveal is a no-op");
    std::puts("PASS viewport reveal: block intersection, idempotence, bounds and 100x rect");
}

void MinimapZoom() {
    Minimap linked;
    linked.Reset();
    Check(!linked.independentZoom && linked.reduction == Minimap::defaultReduction,
          "minimap starts linked to the main view");
    float r = Minimap::LinkedReduction(26.6667f, 15.f);
    float coverage = float(Minimap::resolution) * r / 48.f;
    Check(Minimap::linkedViewScale == 20.f
          && std::abs(coverage - Minimap::linkedViewScale * 26.6667f) < 1e-2f,
          "linked minimap covers 20x the main screen view");
    Check(Minimap::LinkedReduction(20.f, 50.f) == Minimap::LinkedReduction(50.f, 20.f)
          && std::abs(float(Minimap::resolution) * Minimap::LinkedReduction(20.f, 50.f) / 48.f - 1000.f) < 1e-2f,
          "linked coverage follows the larger viewport axis");
    Check(Minimap::LinkedReduction(.01f, .01f) == Minimap::minReduction
          && Minimap::LinkedReduction(1e6f, 1e6f) == Minimap::maxReduction,
          "linked zoom clamps to the 1/100..1/10000 range");
    auto linkedWheel = linked.OnMouseWheel({1138,142}, {1280,720}, 1.f, 1);
    Check(linkedWheel && linked.reduction == Minimap::defaultReduction
          && linked.independentReduction == Minimap::defaultReduction,
          "linked minimap consumes the wheel without independent zoom");
    linked.independentReduction = 400.f;
    linked.SetIndependentZoom(true);
    Check(linked.independentZoom && linked.reduction == 400.f,
          "independent mode restores the saved minimap zoom");

    Minimap map;
    for (float scale : {.75f, 1.f, 1.5f}) {
        auto wheel = [&](float x, float y, double steps) {
            return map.OnMouseWheel(xx::XY{x,y}*scale, xx::XY{1280,720}*scale, scale, steps);
        };
        map.Reset();
        map.SetIndependentZoom(true);
        Check(!wheel(1019,142,1) && !wheel(1256,142,1) && !wheel(1138,23,1) && !wheel(1138,260,1)
              && map.CellsPerTexel()==1000.f/48.f, "outside the minimap the wheel reaches the camera");
        map.hasCenter = true;
        Check(wheel(1138,142,1) && map.reduction==800 && !map.hasCenter,
              "zooming in immediately invalidates a stationary minimap");
        Check(wheel(1138,142,-1) && map.reduction==1000, "wheel down reverses zoom");
        Check(wheel(1020,24,50) && wheel(1021,25,1) && map.CellsPerTexel()==100.f/48.f,
              "panel padding consumes the wheel at maximum zoom");
        Check(wheel(1255,259,-50) && wheel(1255,259,-1) && map.CellsPerTexel()==10000.f/48.f,
              "minimum zoom does not pass wheel events through to the camera");
        Check(wheel(1138,142,.5) && map.reduction<10000 && map.reduction>8000,
              "fractional wheel steps zoom the minimap smoothly");
    }
    std::puts("PASS minimap: linked 20x view, independent wheel, scaled bounds, refresh and 1/100 to 1/10000 limits");
}

void MinimapDrag() {
    Minimap map;
    Check(map.CellsPerTexel() == Minimap::defaultReduction / 48.f,
          "minimap defaults to its configured reduction");
    Check(Minimap::Contains({1100, 100}, {1280, 720}, 1.f)
          && !Minimap::Contains({600, 300}, {1280, 720}, 1.f)
          && !Minimap::Contains({1256, 100}, {1280, 720}, 1.f),
          "minimap hit test covers the top-right panel exclusively");
    auto delta = map.DragWorldDelta({10.f, -5.f}, 1.f);
    double cpt = double(Minimap::defaultReduction) / 48.0;
    Check(std::abs(delta.x + 10.0 * cpt) < 1e-9 && std::abs(delta.y - 5.0 * cpt) < 1e-9,
          "minimap drag converts screen pixels at its current reduction");
    map.reduction = 100.f;
    delta = map.DragWorldDelta({10.f, -5.f}, 1.f);
    cpt = 100.0 / 48.0;
    Check(std::abs(delta.x + 10.0 * cpt) < 1e-9 && std::abs(delta.y - 5.0 * cpt) < 1e-9,
          "minimap drag follows the wheel-zoomed reduction");
    map.reduction = Minimap::defaultReduction;
    auto farFrame = Minimap::ViewportFrameSize(26.6667f, 15.f, 1.f, 1000.f);
    Check(std::abs(farFrame.x - 6.f) < 1e-4f && std::abs(farFrame.y - 4.f) < 1e-4f,
          "viewport frame keeps a visible minimum at 1/1000");
    auto nearFrame = Minimap::ViewportFrameSize(100.f, 50.f, 1.f, 100.f);
    Check(std::abs(nearFrame.x - 48.f) < 1e-3f && std::abs(nearFrame.y - 24.f) < 1e-3f,
          "viewport frame matches main screen cells at the minimap reduction");
    std::puts("PASS minimap drag: panel hit test, drag sign, reduction scaling and viewport frame");
}

void FlightIntoFog() {
    constexpr int c = Universe::width/2, edge = c + Universe::side, y = c+64;
    Universe world;
    world.Fill(2026);
    auto& next = world.chunks[Universe::Id(edge,y)];
    Ship s;
    s.Spawn(world, Ship::Pose{{edge-100.,double(y)},0});
    Check(world.IsExplored(edge-100,y) && next.generated, "restored vision stays local while terrain is baked");
    // Cut a clear approach into the chunk containing the planet to the east.
    world.Dig({edge-100,y,10});
    bool prepared = next.cells && !terra::Empty(world.Get(c+391,y));
    Check(prepared, "distant planet is interactive before exploration");
    for (int tick=0; tick<6*SimulationClock::hz; ++tick) {
        s.Tick(world,{1,0},false);
        if (s.position.x < edge) world.Dig({int(s.position.x),y,5});
        if (s.position.x >= edge-10) break;
    }
    Check(prepared && s.position.x >= edge-10 && world.IsExplored(edge,y),
          "normal flight reveals the prepared chunk at vision range");
    Check(world.chunks[Universe::Id(edge+Universe::side,y)].generated, "distant chunks remain baked");

    // At 100x the ship moves 15 cells per tick. Check the full width of the trail.
    s.ghostExpandsVision = true;
    s.forwardSpeed = Ship::speed * Ship::ghostSpeedMultiplier;
    int start = int(s.position.x);
    for (int i=0; i<80; ++i) {
        s.Tick(world,{1,0},false,true,nullptr,true);
        int x = int(s.position.x);
        Check(s.VisionRadius()==6000 && world.chunks[Universe::Id(x+6020,y)].generated,
              "ghost flight reveals already baked terrain beyond the expanded 6000-cell vision");
        for (int j=x-14; j<=x; ++j)
            Check(world.IsExplored(j,y) && world.IsExplored(j,y+5999) && world.IsExplored(j,y-5999),
                  "continuous swept vision at full speed");
    }
    Check(s.position.x>=start+1200 && !world.IsExplored(start+600,y+6005),
          "ghost vision stops beyond 6000 cells plus fog block rounding");
    s.Tick(world,{},false);
    Check(s.VisionRadius()==60 && world.IsExplored(start+600,y+5999),
          "releasing Space restores normal sight and preserves explored terrain");
    s.position = {double(c),double(c+8192)};
    s.Tick(world,{},false);
    Check(world.IsExplored(c+59,c+8192) && !world.IsExplored(c+64,c+8192),
          "new terrain uses the original reveal radius after ghost flight");

    Universe seam;
    seam.Fill(2026);
    auto& left = seam.chunks[Universe::Id(c-1,c)];
    left.renderDirty = false;
    auto old = seam.TileIndex(c-1,c);
    seam.RevealCircle(c-Ship::initialVisionRadius,c-Ship::initialVisionRadius,Ship::initialVisionRadius);
    Check(!left.renderDirty && old==seam.TileIndex(c-1,c) && !seam.IsExplored(c,c),
          "diagonal fog reveal leaves baked terrain and its light maps unchanged");
    std::puts("PASS flight into fog: 60/6000-cell sight, 1200-cell ghost sweep, release and baked terrain");
}

void PlanetEditing() {
    constexpr int s = Universe::side, c = s/2;
    PlanetDocument doc;
    Universe room({s,s});
    Universe::Cells original, cells;
    Universe::Cells generated;
    doc.Current().recipe.Generate(generated);
    doc.Current().Render(original);
    Check(original[0] == vacuum && original[Universe::Index(c,c)] == generated[Universe::Index(c,c)]
          && !terra::Empty(original[Universe::Index(c+3,c)]), "planet render keeps the center intact");
    for (int type = 0; type < std::size(Body::names); ++type) {
        PlanetRecipe recipe{type, type % 2 ? PlanetRecipe::minRadius : PlanetRecipe::maxRadius,
                            7 + type, type * 40, 200 - type * 40};
        doc.SetRecipe(recipe);
        doc.Current().Render(cells);
        doc.Current().Fill(room);
        Check(room.chunks.front().cells && *room.chunks.front().cells == cells && cells != original,
              "all planet families render deterministically across the editor and trial");
    }
    doc.Undo();
    Check(!doc.Dirty() && !doc.CanUndo() && doc.CanRedo(), "one slider drag is one history entry");
    auto baseRecipe = doc.Current().recipe;
    doc.Paint({2,2,0},terra::Gold);
    doc.EndGesture();
    Check(doc.Current().paint[Universe::Index(2,2)] == PlanetDesign::natural && !doc.CanUndo(),
          "painting outside the sphere is rejected without creating history");
    int row = c - 50;
    int insideCount = 0;
    for (int x = 0; x < s; ++x) insideCount += baseRecipe.ContainsCell(x, row);
    Check(insideCount > 0 && insideCount < s, "sphere clips the stroke horizontally");
    DigCircle first{0,row,0}, last{s-1,row,0};
    doc.Paint(first,terra::Gold);
    doc.Paint(last,terra::Gold,&first);
    doc.Paint({c,c,1},terra::Gold);
    doc.EndGesture();
    doc.Current().Render(cells);
    int goldCount = 0;
    bool outsideClean = true;
    for (int x = 0; x < s; ++x) {
        auto kind = cells[Universe::Index(x,row)];
        if (kind == terra::Gold) ++goldCount;
        if (!baseRecipe.ContainsCell(x,row) && kind != vacuum) outsideClean = false;
    }
    Check(goldCount == insideCount && outsideClean && cells[Universe::Index(c,c)] == terra::Gold && !doc.CanRedo(),
          "continuous paint clips to the sphere and paints the center");
    doc.Undo();
    Check(!doc.Dirty(), "a blocked stroke does not create history");
    doc.Redo();
    doc.Paint({c+4,c,1},vacuum);
    doc.EndGesture();
    doc.SetRecipe({4,110,99,200,0});
    doc.EndGesture();
    doc.Current().Render(cells);
    Check(cells[Universe::Index(c-20,row)] == terra::Gold
          && cells[Universe::Index(c+4,c)] == vacuum
          && cells.back() == vacuum && doc.Current().paint[Universe::Index(2,2)] == PlanetDesign::natural,
          "paint and tunnels inside the new sphere survive regeneration; outside paint stays clipped");
    doc.Paint({c+4,c,1},PlanetDesign::natural);
    doc.Current().Fill(room);
    Check(!terra::Empty(room.Get(c+4,c)), "restore brush reveals generated rock");
    Ship ship;
    ship.Spawn(room);
    DigCircle goldCell{c-20,row,0};
    Check(room.Get(goldCell.x,goldCell.y) == terra::Gold, "trial renders painted gold inside the sphere");
    room.Dig(goldCell);
    Check(room.cargo.total == 1 && room.Get(goldCell.x,goldCell.y) == vacuum, "trial uses real mining and cargo");
    doc.Current().Fill(room);
    Check(room.Get(goldCell.x,goldCell.y) == terra::Gold && !room.cargo.total, "trial reset leaves draft intact");
    doc.ClearPaint(true);
    doc.Current().Fill(room);
    Check(!room.chunks.front().cells && !room.chunks.front().occupied, "blank planet contains no stale tiles");
    doc.Undo();
    {
        PlanetDocument shrink;
        shrink.SetRecipe({0,120,7,100,100});
        shrink.Paint({10,c,0},terra::Silver);
        shrink.Paint({c+10,c,0},terra::Silver);
        shrink.EndGesture();
        Check(shrink.Current().paint[Universe::Index(10,c)] == terra::Silver
              && shrink.Current().paint[Universe::Index(c+10,c)] == terra::Silver,
              "paint inside a large sphere is accepted near its rim");
        shrink.SetRecipe({0,32,7,100,100});
        shrink.EndGesture();
        Check(shrink.Current().paint[Universe::Index(10,c)] == PlanetDesign::natural
              && shrink.Current().paint[Universe::Index(c+10,c)] == terra::Silver,
              "shrinking the radius clips out-of-range paint");
        shrink.Current().Render(cells);
        Check(cells[Universe::Index(10,c)] == vacuum, "clipped paint no longer renders outside the sphere");
    }
    std::vector<uint8_t> savedBytes;
    doc.SaveWith([&](PlanetDesign const& design) { savedBytes = design.Encode(); });
    doc.Paint({c+10,c+10,2},terra::Iron);
    doc.EndGesture();
    doc.SaveWith([&](PlanetDesign const& design) { savedBytes = design.Encode(); });
    PlanetDocument loaded;
    loaded.LoadDesign(PlanetDesign::Decode(savedBytes));
    Check(!loaded.Dirty() && !doc.Dirty() && loaded.Current() == doc.Current(), "blueprint encode/decode and document save round trip");
    for (int i = 0; i < 3; ++i) {
        auto bad = savedBytes;
        if (i == 0) bad.resize(40);
        else bad[i == 1 ? 12 : 50] = i == 1 ? uint8_t('9') : uint8_t(254);
        bool rejected = false;
        try { loaded.LoadDesign(PlanetDesign::Decode(bad)); } catch (std::exception const&) { rejected = true; }
        Check(rejected && loaded.Current() == doc.Current(), "corrupt blueprint rejected without losing current work");
    }
    {
        PlanetDocument restoreDoc;
        restoreDoc.SetRecipe({0, 60, 7, 100, 100});
        restoreDoc.Paint({c, c, 2}, terra::Gold);
        restoreDoc.EndGesture();
        restoreDoc.SaveWith([](PlanetDesign const&) {});
        restoreDoc.Paint({c, c, 2}, vacuum);
        restoreDoc.EndGesture();
        Check(restoreDoc.Dirty() && restoreDoc.Current().paint[Universe::Index(c,c)] == vacuum,
              "alt+B test starts from a dirty draft");
        restoreDoc.RestoreSaved({c, c, 2});
        Check(restoreDoc.Current().paint[Universe::Index(c,c)] == terra::Gold && !restoreDoc.Dirty(),
              "alt+B restore brush returns planet cells to the saved paint layer");
    }
    {
        PlanetDocument caveDoc;
        caveDoc.SetRecipe({0, 60, 7, 100, 100});
        caveDoc.Paint({c, c, 1}, terra::Cave);
        caveDoc.EndGesture();
        caveDoc.Current().Render(cells);
        auto caveBytes = caveDoc.Current().Encode();
        auto caveDecoded = PlanetDesign::Decode(caveBytes);
        Check(caveDoc.Current().paint[Universe::Index(c,c)] == terra::Cave
              && cells[Universe::Index(c,c)] == terra::Cave && cells[Universe::Index(c+1,c)] == terra::Cave
              && caveDecoded.paint[Universe::Index(c,c)] == terra::Cave,
              "cave (id 1) can be hand-painted on planets and survives blueprint encode/decode");
    }
    for (int i = 0; i < 45; ++i) {
        doc.Paint({c-20+i,c+10,0},terra::Silver);
        doc.EndGesture();
    }
    int steps = 0;
    while (doc.CanUndo()) { doc.Undo(); ++steps; }
    Check(steps == PlanetDocument::historyLimit, "planet history remains bounded");
    std::puts("PASS planet editor: generation, sphere-clipped paint, undo/redo, blueprint validation and isolated mining");
}
void SaveSafety() {
    namespace fs = std::filesystem;
    auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto root = fs::temp_directory_path() / ("ts3_safety_" + std::to_string(stamp));
    {
        DataDirectoryLock first, other, duplicate;
        Check(!first.Acquire(root) && !other.Acquire(root / "other"), "lock independent roots");
        Check(duplicate.Acquire(root / ".").value() == ERROR_SHARING_VIOLATION,
              "alternate spelling cannot reopen a locked directory");
    }
    {
        DataDirectoryLock again;
        Check(!again.Acquire(root), "a leftover lock file is reusable");
        MapRepository maps;
        maps.Open(root);
        auto entry = maps.Create(123);
        auto staged = entry.path;
        staged += ".ts3-deleting";
        Universe w;
        Storage db;
        LoadProgress progress;
        db.Open(entry.path, w, entry.seed, progress);
        w.PaintDisk(255, 255, 0, terra::Gold);
        w.Damage(255, 255, 3);
        auto hp = w.GetHealth(255, 255);
        w.PaintDisk(256, 255, 0, terra::Silver);
        db.Save(w, true);
        w.PaintDisk(255, 255, 2, vacuum);
        Check(db.RestoreDisk(w, 255, 255, 2) == 2 && w.GetHealth(255, 255) == hp
              && w.Get(256, 255) == terra::Silver && w.chunks[0].occupied == 1,
              "restore material and partial HP across chunk boundaries");
        w.ResetEmpty(321); // Replace the unsaved world just like auto-fill.
        w.PaintDisk(255, 255, 2, terra::Gold);
        Check(db.RestoreDisk(w, 255, 255, 2) > 0 && w.GetHealth(255, 255) == hp
              && w.Get(255, 256) == vacuum && w.Get(256, 255) == terra::Silver
              && db.RestoreDisk(w, 255, 255, 2) == 0, "replacement restores HP-only edits and absent chunks");
        w.PaintDisk(256, 255, 0, terra::Iron);
        db.WriteWorld(w, progress);
        w.PaintDisk(256, 255, 0, vacuum);
        Check(db.RestoreDisk(w, 256, 255, 0) == 1 && w.Get(256, 255) == terra::Iron,
              "full commit changes restore baseline");
        w.PaintDisk(256, 255, 0, terra::Dirt);
        db.Save(w, true);
        w.PaintDisk(256, 255, 0, vacuum);
        Check(db.RestoreDisk(w, 256, 255, 0) == 1 && w.Get(256, 255) == terra::Dirt,
              "incremental commit changes restore baseline");
        db.Close();
        HANDLE held = CreateFileW(LockPath(entry.path).c_str(), GENERIC_READ, 0, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        Check(held != INVALID_HANDLE_VALUE, "hold LMDB lock file");
        bool failed = false;
        try { maps.Remove(entry.id); } catch (fs::filesystem_error const&) { failed = true; }
        CloseHandle(held);
        Check(failed && maps.ActiveId() == entry.id && maps.Find(entry.id) == entry && fs::exists(entry.path),
              "failed deletion preserves file, active id and cached index");
        fs::rename(entry.path, staged);
        maps.Open(root);
        Check(maps.Active() == entry && fs::exists(entry.path) && !fs::exists(staged),
              "restart restores a staged file before index commit");
        db.Open(entry.path, w, entry.seed, progress);
        Check(w.GetHealth(255, 255) == hp && w.Get(256, 255) == terra::Dirt,
              "recovered save contains restored health and edited cells");
        db.Close();
        Check(maps.Remove(entry.id) && !fs::exists(entry.path) && !fs::exists(LockPath(entry.path)),
              "successful deletion removes files");
        std::ofstream(staged) << "pending cleanup";
        maps.Open(root);
        Check(!maps.Find(entry.id) && !fs::exists(staged), "restart completes cleanup after index commit");
    }
    fs::remove_all(root);
    std::puts("PASS save safety: directory lock, brush baselines, failed deletion and crash recovery");
}

void FogCache() {
    Universe world;
    world.ResetEmpty(11);
    constexpr int side = Universe::fogSide, block = Universe::fogBlock;
    Universe::FogBits expected(Universe::fogBytes);
    int total{};
    for (int i = 0; i < 100; ++i) {
        double cx = (i * 47) % 211 + (i % 2) * .5, cy = (i * 11) % 106;
        double radius = (i * 19) % 96 + 1;
        int delta{};
        for (int y = std::max(0, int((cy-radius)/block)); y <= int((cy+radius)/block); ++y)
            for (int x = std::max(0, int((cx-radius)/block)); x <= int((cx+radius)/block); ++x) {
                double dx = cx - std::clamp(cx, double(x*block), double((x+1)*block));
                double dy = cy - std::clamp(cy, double(y*block), double((y+1)*block));
                if (dx*dx + dy*dy > radius*radius) continue;
                auto& byte = expected[(y*side+x)/8];
                uint8_t bit = uint8_t(1u << (x & 7));
                if (!(byte & bit)) ++delta;
                byte |= bit;
            }
        Check(world.RevealCircle(cx, cy, radius) == delta, "cached reveal agrees with block intersection count");
        total += delta;
    }
    Check(world.explored == expected, "cached fog matches reference bits");
    Check(world.RevealCircle(0, 0, 1200000) == side*side-total, "whole-map reveal counts only new blocks");
    auto revision = world.exploredRevision;
    Check(!world.RevealCircle(50, 80, 1200000) && !world.RevealRect(0, 0, 100, 100)
          && world.exploredRevision == revision, "full reveal is idempotent");
    world.ResetEmpty(12);
    Check(world.RevealRect(0, 0, 4, 4) == 1 && world.RevealCircle(2, 2, 1) == 0,
          "replacing a world resets the fog cache");
    std::puts("PASS fog cache: exact circle coverage, full map and reset");
}

void MapRepositoryStore() {
    namespace fs = std::filesystem;
    auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto root = fs::temp_directory_path() / ("terra_star_ship3_maps_" + std::to_string(stamp));
    fs::remove_all(root);
    {
        MapRepository maps;
        maps.Open(root);
        auto list = maps.List();
        Check(list.size() == 1 && list[0].id == 1 && list[0].path == root / "map_001.mdb"
              && list[0].seed == 2026 && maps.ActiveId() == 1
              && maps.Active().id == 1 && fs::exists(root / "maps.mdb"),
              "map repository creates maps.mdb with default map_001.mdb");
        Check(MapRepository::Name(2) == "地图 #002", "map names derive from ids");
        auto created = maps.Create(4242);
        Check(created.id == 2 && created.path == root / "map_002.mdb" && created.seed == 4242
              && created.name == "地图 #002" && maps.ActiveId() == 2 && maps.List().size() == 2
              && !fs::exists(created.path),
              "creating a map registers and focuses a new map without creating its save file");
        Check(maps.Rename(2, "  矿区 B  ") && maps.Find(2)->name == "矿区 B",
              "maps can be renamed with trimmed names");
        Check(maps.Rename(2, "   ") && maps.Find(2)->name == "地图 #002",
              "blank map rename restores its default name");
        maps.Rename(2, "持久地图");
        Check(maps.SetActive(1) && maps.ActiveId() == 1,
              "clicking a map updates the active default");
        Check(!maps.SetActive(99) && !maps.Find(99), "missing maps are rejected");
        maps.Open(root);
        auto reloaded = maps.List();
        Check(reloaded.size() == 2 && reloaded[0].id == 1
              && reloaded[0].name == "地图 #001"
              && reloaded[0].path == root / "map_001.mdb"
              && reloaded[1].id == 2 && reloaded[1].path == root / "map_002.mdb"
              && reloaded[1].seed == 4242 && reloaded[1].name == "持久地图"
              && maps.ActiveId() == 1,
              "map registry persists maps, names, seeds and the focused default across reopen");
        Check(maps.SetActive(2) && maps.Remove(2) && maps.List().size() == 1
              && maps.ActiveId() == 1 && maps.Active().id == 1,
              "removing the default map picks the first remaining map");
        Check(!maps.Remove(1), "the last remaining map cannot be removed");
    }
    auto freshRoot = fs::temp_directory_path() / ("terra_star_ship3_maps_fresh_" + std::to_string(stamp));
    fs::remove_all(freshRoot);
    {
        MapRepository maps;
        maps.Open(freshRoot);
        Check(maps.List().size() == 1 && maps.ActiveId() == 1
              && maps.Active().path == freshRoot / "map_001.mdb"
              && fs::exists(freshRoot / "maps.mdb"),
              "an empty data root starts with one blank default map");
    }
    {
        Universe room({26, 12});
        room.FillRoom(terra::Dirt);
        uint32_t before = room.chunks[0].occupied;
        int painted = room.PaintDisk(13, 6, 2, terra::Gold);
        Check(painted > 0 && room.Get(13, 6) == terra::Gold && room.Get(15, 6) == terra::Gold
              && room.Get(11, 6) == terra::Gold && room.Get(13, 8) == terra::Gold
              && room.Get(13, 9) == terra::Dirt && room.chunks[0].occupied == before
              && room.GetHealth(13, 6) == Universe::MaxHealth(terra::Gold),
              "map editing brush paints a disk and keeps chunk occupancy and health consistent");
        int erased = room.PaintDisk(13, 6, 2, vacuum);
        Check(erased == painted && room.Get(13, 6) == vacuum
              && room.chunks[0].occupied == before - uint32_t(erased)
              && room.GetHealth(13, 6) == 0,
              "map editing brush erases back to vacuum");
        int cavePainted = room.PaintDisk(13, 6, 2, terra::Cave);
        Check(cavePainted == painted && room.Get(13, 6) == terra::Cave
              && room.Get(15, 6) == terra::Cave && room.GetHealth(13, 6) == 0
              && room.chunks[0].occupied == before,
              "map brush can paint cave (id 1) as a passable occupied cell");
        Check(room.PaintDisk(25, 11, 2, terra::Gold) > 0 && room.Get(25, 11) == terra::Gold
              && room.Get(26, 11) == vacuum && room.Get(25, 12) == vacuum,
              "map brush clips at room edges without touching outside cells");
        room.PaintDisk(13, 6, 2, terra::Dirt);
        auto saved = *room.chunks[0].cells;
        room.PaintDisk(13, 6, 2, terra::Silver);
        Check(room.Get(13, 6) == terra::Silver, "map brush paints a second material");
        int restored = room.PaintDiskCells(13, 6, 2, [&](int x, int y) { return saved[Universe::Index(x, y)]; });
        Check(restored > 0 && room.Get(13, 6) == terra::Dirt && room.Get(12, 6) == terra::Dirt
              && room.Get(14, 6) == terra::Dirt,
              "map Alt+B restore brush writes the saved cells back");
    }
    fs::remove_all(root);
    fs::remove_all(freshRoot);
    std::puts("PASS map repository: registry, names/rename, remove fallback, create, focus/default, seeds and reopen");
}

void Persistence() {
    namespace fs = std::filesystem;
    constexpr int c = Universe::width / 2;
    auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto root = fs::temp_directory_path() / ("terra_star_ship3_test_" + std::to_string(stamp));
    auto dir = root / "map_001.mdb";
    fs::remove_all(root);
    Universe::FogBits fogBefore;
    std::unique_ptr<Universe::Cells> cellsBefore;
    size_t bodiesBefore{};
    Universe::Cargo mined;
    {
        Universe world;
        LoadProgress progress;
        Storage storage;
        storage.Open(dir, world, 2026, progress);
        Check(world.seed == 2026 && world.bodies.empty() && world.giants.empty()
              && world.explored.size() == Universe::fogBytes,
              "fresh save opens as a blank map without auto-generating");
        bool blankVoid = true;
        for (auto const& chunk : world.chunks)
            if (!chunk.generated || chunk.cells || chunk.occupied) blankVoid = false;
        Check(blankVoid && world.Get(c, c) == vacuum && world.chunks[Universe::Id(c, c)].generated,
              "fresh map stores only generated vacuum chunks");
        // Populate the blank map explicitly (like the editor auto-fill) to
        // obtain a baked world for the persistence round trip.
        world.Fill(2026, PlanetLibrary::BuiltIn(), {});
        storage.WriteWorld(world, progress);
        bodiesBefore = world.bodies.size();
        Check(world.seed == 2026 && bodiesBefore > 0, "explicit fill creates the star catalogue");
        int generated = 0;
        for (auto& chunk : world.chunks) generated += chunk.generated;
        Check(generated == Universe::count, "explicit fill stores a completely baked map");
        world.RevealCircle(c + .5, c, Ship::initialVisionRadius);
        world.Dig({c, c, 0});
        storage.Save(world, false);
        world.RevealCircle(c + 300, c, 4);
        Check(world.IsExplored(c + 300, c), "second reveal clears distant fog");
        // Exhaust a whole chunk. Empty chunks remain sparse in the baked map.
        world.RevealCircle(c-128,c-128,182);
        world.Dig({c-128,c-128,182});
        Check(!world.chunks[Universe::Id(c-1,c-1)].cells, "mined chunk is completely empty");
        world.shipPose.valid = true;
        world.shipPose.x = c + 123.25;
        world.shipPose.y = c + 45.5;
        world.shipPose.heading = -1.25;
        world.shipPose.scale = 12.5;
        ++world.shipPose.revision;
        world.viewState.valid = true;
        world.viewState.zoom = 4.25;
        world.viewState.minimapReduction = 4000.0;
        ++world.viewState.revision;
        storage.Save(world, true);
        mined = world.cargo;
        Check(mined.total>128 && mined.savedTotal==mined.total,"mining during async save commits all cargo");
        Check(world.savedExploredRevision == world.exploredRevision, "save records fog revision");
        Check(world.shipPose.savedRevision == world.shipPose.revision, "save records ship pose revision");
        Check(world.viewState.savedRevision == world.viewState.revision, "save records view zoom revision");
        bool saved = true;
        for (auto& chunk : world.chunks)
            if (chunk.revision != chunk.savedRevision) saved = false;
        Check(saved, "save records every generated chunk");
        fogBefore = world.explored;
        auto& center = world.chunks[Universe::Id(c, c)];
        Check(center.generated && center.cells && world.Get(c, c) == vacuum, "dug spawn cell is saved");
        cellsBefore = std::make_unique<Universe::Cells>(*center.cells);
    }
    {
        Universe loaded;
        LoadProgress progress;
        Storage storage;
        storage.Open(dir, loaded, 999, progress);
        Check(loaded.seed == 2026 && loaded.bodies.size() == bodiesBefore, "reload restores the catalogue");
        Check(loaded.explored == fogBefore, "reload restores fog of war bits");
        Check(loaded.cargo.counts==mined.counts && loaded.cargo.total==mined.total && loaded.cargo.savedTotal==mined.total,
              "cargo and terrain survive the same save snapshot");
        Check(loaded.exploredRevision == 0 && loaded.savedExploredRevision == 0, "reload starts clean for saving");
        Check(loaded.chunks[Universe::Id(c-1,c-1)].generated && loaded.Get(c-1,c-1)==vacuum,
              "reload keeps an exhausted planet chunk empty");
        auto& center = loaded.chunks[Universe::Id(c, c)];
        Check(center.generated && center.cells && *center.cells == *cellsBefore,
              "reload restores generated terrain and edits");
        Check(loaded.shipPose.valid && loaded.shipPose.x == c + 123.25
              && loaded.shipPose.y == c + 45.5 && loaded.shipPose.heading == -1.25
              && loaded.shipPose.scale == 12.5
              && loaded.shipPose.revision == loaded.shipPose.savedRevision,
              "reload restores ship position, heading and scale");
        Check(loaded.viewState.valid && loaded.viewState.zoom == 4.25
              && loaded.viewState.minimapReduction == 4000.0
              && loaded.viewState.revision == loaded.viewState.savedRevision,
              "reload restores the saved camera and minimap zoom");
        Check(loaded.IsExplored(c + 300, c) && !loaded.IsExplored(c + 1000, c),
              "reload keeps explored and hidden regions distinct");
        auto& distant = loaded.chunks[Universe::Id(c + 1000, c)];
        Check(distant.generated, "reload keeps the complete baked map hidden by fog");
        storage.Save(loaded, true);
        Check(loaded.savedExploredRevision == loaded.exploredRevision, "unchanged reload saves as a no-op");

        Universe fresh;
        fresh.Fill(777, PlanetLibrary::BuiltIn(), {});
        storage.WriteWorld(fresh, progress);
        loaded = std::move(fresh);
        Check(loaded.seed == 777 && !loaded.bodies.empty(), "replacement fill creates a new catalogue");
        int generated = 0;
        for (auto& chunk : loaded.chunks) generated += chunk.generated;
        bool fogEmpty = loaded.explored.size() == Universe::fogBytes;
        for (auto byte : loaded.explored) if (byte) fogEmpty = false;
        Check(generated == Universe::count && fogEmpty && !loaded.shipPose.valid && !loaded.viewState.valid,
              "replacement fill leaves terrain baked, fog hidden and ship pose/zoom reset");
    }
    {
        Universe reloaded;
        LoadProgress progress;
        Storage storage;
        storage.Open(dir, reloaded, 1, progress);
        Check(reloaded.seed == 777, "replacement world persists");
        Check(!reloaded.cargo.total, "catalogue without a cargo record opens with an empty hold");
        int generated = 0;
        for (auto& chunk : reloaded.chunks) generated += chunk.generated;
        Check(generated == Universe::count && reloaded.chunks[Universe::Id(c, c)].cells != nullptr
              && !reloaded.shipPose.valid && !reloaded.viewState.valid,
              "replacement save stores baked terrain without old pose/zoom");
    }
    {
        // Loaded worlds are self-contained: opening one never reads, validates
        // or recreates the planet library.
        auto root = fs::temp_directory_path() / ("terra_star_ship3_library_free_" + std::to_string(stamp));
        auto worldDir = root / "map_001.mdb";
        fs::remove_all(root);
        Universe::Cells sample{};
        uint64_t savedSeed{};
        size_t savedBodies{};
        {
            Universe world; LoadProgress progress; Storage storage;
            storage.Open(worldDir, world, 2026, progress);
            Check(!fs::exists(root / "planets.mdb") && !fs::exists(root / "planet-library.ts2l")
                  && world.bodies.empty() && fs::exists(worldDir),
                  "fresh map opens blank without reading or creating planets.mdb");
            PlanetRepository repository;
            auto source = PlanetLibrary::FromRepository(repository, root);
            world.Fill(2026, source, {});
            storage.WriteWorld(world, progress);
            Check(fs::exists(root / "planets.mdb") && world.bodies.size() > 0,
                  "auto-fill reads planets.mdb instead of building planet-library.ts2l");
            savedSeed = world.seed;
            savedBodies = world.bodies.size();
            int sampleChunk = -1;
            for (uint32_t i = 0; i < Universe::count; ++i)
                if (world.chunks[i].cells) { sampleChunk = int(i); break; }
            Check(sampleChunk >= 0, "auto-fill bakes terrain");
            sample = *world.chunks[sampleChunk].cells;
            storage.Save(world, true);
        }
        fs::remove_all(root / "planets.mdb");
        fs::remove_all(LockPath(root / "planets.mdb"));
        {
            Universe world; LoadProgress progress; Storage storage;
            storage.Open(worldDir, world, 999, progress);
            Check(world.seed == savedSeed && world.bodies.size() == savedBodies,
                  "existing save loads without the planet library");
            Check(world.planetLibrary == nullptr, "loaded world keeps no runtime planet library");
            Check(!fs::exists(root / "planets.mdb"),
                  "loading does not recreate a deleted planet repository");
            int sampleChunk = -1;
            for (uint32_t i = 0; i < Universe::count; ++i)
                if (world.chunks[i].cells) { sampleChunk = int(i); break; }
            Check(sampleChunk >= 0 && *world.chunks[sampleChunk].cells == sample,
                  "terrain stays identical without the planet library");
        }
        fs::remove_all(root);
    }
    fs::remove_all(root);
    std::puts("PASS persistence: blank fresh save, fog + terrain round trip, no-op save and full replacement");
}
}

void ShipScaling() {
    Universe empty;
    Ship s;
    s.Reset();
    Check(s.VisionRadius() == Ship::initialVisionRadius && Ship::initialVisionRadius == 60.,
          "base ship sight starts at 60 tiles");
    s.SetScale(2.5, empty);
    Check(std::abs(s.scale-2.5) < 1e-12
          && std::abs(s.TipReach()-2.5*Ship::tipReach) < 1e-12
          && std::abs(s.SternReach()-2.5*Ship::sternReach) < 1e-12
          && std::abs(s.LengthInCells()-2.5*Ship::lengthInCells) < 1e-12
          && std::abs(s.CellsPerPixel()-2.5*Ship::designToCells) < 1e-12
          && std::abs(s.DrillRadiusCells()-2.5*Ship::drillRadius*Ship::designToCells) < 1e-12
          && std::abs(s.ReboundHeight()-2.5*Ship::reboundHeight) < 1e-12
          && std::abs(s.VisionRadius()-2.5*Ship::initialVisionRadius) < 1e-12,
          "runtime ship scale multiplies hull, drill, recoil and sight geometry linearly");
    Check(!s.ghostExpandsVision, "ghost vision expansion defaults off");
    s.Tick(empty, {}, false, true, nullptr, true);
    Check(std::abs(s.VisionRadius()-150.) < 1e-9,
          "ghost mode keeps the scaled base sight while the switch is off");
    s.Tick(empty, {}, false);
    Check(std::abs(s.VisionRadius()-150.) < 1e-9,
          "leaving ghost mode keeps the scaled sight");
    s.ghostExpandsVision = true;
    s.Tick(empty, {}, false, true, nullptr, true);
    Check(std::abs(s.VisionRadius()-15000.) < 1e-9,
          "ghost vision switch on multiplies the scaled sight radius");
    s.Tick(empty, {}, false);
    Check(std::abs(s.VisionRadius()-150.) < 1e-9,
          "leaving ghost mode restores sight from the ship scale");
    s.ghostExpandsVision = false;
    s.Reset();
    Check(!s.ghostExpandsVision && s.VisionRadius() == Ship::initialVisionRadius,
          "reset keeps the ghost vision switch off and restores base sight");
    s.ScaleByWheel(1, empty);
    Check(std::abs(s.scale-1.25) < 1e-12, "Ctrl-wheel up enlarges the ship");
    s.ScaleByWheel(-1, empty);
    Check(std::abs(s.scale-1.) < 1e-12, "Ctrl-wheel down returns to the minimum size");
    s.ScaleByWheel(-10, empty);
    Check(s.scale == Ship::minScale, "ship scale cannot shrink below its current base size");
    s.ScaleByWheel(1000, empty);
    Check(s.scale == Ship::maxScale && Ship::maxScale == 200., "ship scale reaches 200x");
    Check(std::abs(s.VisionRadius()-Ship::maxScale*Ship::initialVisionRadius) < 1e-9,
          "ship sight grows linearly to 12000 tiles at 200x");
    s.Reset();
    Check(s.scale == 1. && s.VisionRadius() == Ship::initialVisionRadius,
          "reset returns the ship to base size and sight");

    constexpr int sc = Universe::width / 2;
    Universe scaledFog;
    scaledFog.Fill(2026);
    Ship bigSight;
    bigSight.Spawn(scaledFog, Ship::Pose{{sc + .5, double(sc)}, 0, 2.5});
    Check(bigSight.scale == 2.5 && bigSight.VisionRadius() == 150.
          && scaledFog.IsExplored(sc + 148, sc) && !scaledFog.IsExplored(sc + 156, sc),
          "spawned 2.5x ship reveals fog at its 150-tile sight instead of the base 60");

    Universe growFog;
    growFog.Fill(2026);
    Ship growSight;
    growSight.Spawn(growFog, Ship::Pose{{sc + .5, double(sc)}, 0});
    Check(!growFog.IsExplored(sc + 148, sc), "base sight leaves fog beyond 60 tiles");
    growSight.SetScale(2.5, growFog);
    growSight.Tick(growFog, {}, false, false);
    Check(growSight.VisionRadius() == 150. && growFog.IsExplored(sc + 148, sc)
          && !growFog.IsExplored(sc + 156, sc),
          "scaling the ship up expands its revealed circle on the next logic tick");

    Universe ghostFog;
    ghostFog.Fill(2026);
    Ship ghostOff;
    ghostOff.Spawn(ghostFog, Ship::Pose{{sc + .5, double(sc)}, 0, 2.5});
    ghostOff.Tick(ghostFog, {}, false, true, nullptr, true);
    Check(ghostOff.VisionRadius() == 150. && ghostFog.IsExplored(sc + 148, sc)
          && !ghostFog.IsExplored(sc + 156, sc),
          "default ghost flight reveals only the scaled base radius");

    Universe savedWorld;
    Ship restored;
    restored.Spawn(savedWorld, Ship::Pose{{130.25,128.5},1.25,12.5});
    Check(restored.scale == 12.5 && restored.Interpolate(0).scale == 12.5,
          "saved pose restores runtime ship scale");

    Universe wall;
    Put(wall,130,128,terra::Cell(48));
    Ship big;
    big.tuning.drill = {50,10,10};
    big.SetScale(4, wall);
    big.position = {130. - big.TipReach(), 128.5};
    for (int i=0; i<12; ++i) big.Tick(wall,{},true);
    Check(wall.GetHealth(130,128) < 50 && big.drilling,
          "scaled ship drills at its scaled tip reach");

    Universe snug;
    Put(snug,130,128,terra::Cell(48));
    Ship grow;
    grow.position = {130 - Ship::tipReach - .05, 128.5};
    grow.SetScale(4, snug);
    auto p = grow.position;
    grow.Tick(snug,{-1,0},false);
    Check(grow.position.x < p.x && snug.GetHealth(130,128) == 50,
          "growing into rock escapes without drilling or getting trapped");

    auto [min0,max0] = Ship::ZoomLimits(720.f);
    auto [min200,max200] = Ship::ZoomLimits(720.f, 200.);
    Check(std::abs(min200*200.f - min0) < 1e-6f && std::abs(max200 - max0) < 1e-6f,
          "camera zoom-out limit expands with runtime ship scale");
    std::puts("PASS ship scaling: wheel steps, limits, linear sight growth, ghost vision switch, scaled collision/drill, escape and zoom-out");
}

void AngledWallDamage() {
    // At shallow approach angles the wide collar rim reaches a face before
    // the tip does; pressing forward must still drill it instead of sliding
    // along without damage.
    for (double deg : {62., 66., 72., 80.}) for (int side : {1,-1}) {
        Universe world;
        for (int gy=60; gy<=200; ++gy) Put(world,128,gy,terra::Cell(48));
        Ship s;
        s.tuning.drill = {50,10,10};
        s.heading = side*deg*pi/180;
        s.position = {128 - s.TipReach() - 1., 130};
        for (int i=0; i<360; ++i) s.Tick(world,{1,0},false);
        int lost = 0;
        for (int gy=60; gy<=200; ++gy) lost += 50 - world.GetHealth(128,gy);
        Check(lost > 0, "shallow-angle forward thrust damages the wall");
    }
    Universe floor;
    for (int gx=60; gx<=200; ++gx) Put(floor,gx,128,terra::Cell(48));
    Ship s;
    s.tuning.drill = {50,10,10};
    s.heading = 28*pi/180;
    s.position = {130, 128 - s.TipReach() - 1.};
    for (int i=0; i<360; ++i) s.Tick(floor,{1,0},false);
    int lost = 0;
    for (int gx=60; gx<=200; ++gx) lost += 50 - floor.GetHealth(gx,128);
    Check(lost > 0, "shallow-angle damage works against horizontal faces too");
    std::puts("PASS angled drilling: collar rim contact cuts walls at shallow angles");
}

void DrillDamageZone() {
    Check(Ship::physicalTipReach < Ship::tipReach && Ship::tipReach < Ship::damageTipReach
          && std::abs(Ship::physicalDrillBaseRadius - Ship::drillBaseRadius*Ship::drillPhysicsScale) < 1e-12
          && std::abs(Ship::damageDrillBaseRadius - Ship::drillBaseRadius*Ship::drillDamageScale) < 1e-12,
          "drill collision shrinks inward and the damage zone expands outward");
    Universe world;
    for (int y = 126; y <= 130; ++y) Put(world,128,y,terra::Cell(terra::firstCrystal));
    Ship s;
    s.tuning.drill = {50,1,10};
    s.SetScale(8, world);
    s.heading = 0;
    s.position = {128 - s.PhysicalTipReach() - .5, 127.99};
    for (int i = 0; i < 120; ++i) s.Tick(world,{1,0},false);
    Check(std::abs(s.position.x + s.PhysicalTipReach() - 128.) < 1e-4 && !s.forwardSpeed,
          "physical drill cone stops at the wall");
    Check(world.GetHealth(128,127) < 50 && world.GetHealth(128,128) < 50,
          "expanded damage zone hits multiple tiles simultaneously");
    Check(world.GetHealth(128,126) == 50 && world.GetHealth(128,129) == 50,
          "damage zone only hits intersected tiles");
    std::puts("PASS drill damage zone: shrunk physics, expanded multi-tile damage, bounded hits");
}

void Cracks() {
    auto f = MakeTileFracture(15,5);
    auto g = MakeTileFracture(15,5);
    auto same = [](xx::XY a, xx::XY b) {
        return std::abs(a.x-b.x) < 1e-6f && std::abs(a.y-b.y) < 1e-6f;
    };
    bool deterministic = f.cracks.size() == g.cracks.size()
                      && f.shards.size() == g.shards.size();
    if (deterministic) {
        for (size_t i=0; i<f.cracks.size(); ++i) {
            deterministic &= f.cracks[i].points.size() == g.cracks[i].points.size()
                          && std::abs(f.cracks[i].stage-g.cracks[i].stage) < 1e-7f
                          && std::abs(f.cracks[i].width-g.cracks[i].width) < 1e-7f;
            for (size_t k=0; k<f.cracks[i].points.size() && deterministic; ++k)
                deterministic &= same(f.cracks[i].points[k], g.cracks[i].points[k]);
        }
        for (size_t i=0; i<f.shards.size(); ++i) {
            deterministic &= f.shards[i].triangles.size() == g.shards[i].triangles.size();
            for (size_t k=0; k<f.shards[i].triangles.size() && deterministic; ++k)
                for (int q=0; q<3; ++q)
                    deterministic &= same(f.shards[i].triangles[k][q], g.shards[i].triangles[k][q]);
        }
    }
    bool inside = true, bends = false;
    for (auto const& line : f.cracks) {
        inside &= line.points.size() >= 2;
        bends |= line.points.size() >= 3;
        for (auto p : line.points)
            inside &= p.x >= 0.f && p.x <= 1.f && p.y >= 0.f && p.y <= 1.f;
    }
    Check(deterministic && inside && bends && f.cracks.size() >= 10 && f.shards.size() >= 4,
          "complete tile fracture network is deterministic, jagged and inside the tile");

    bool stagesValid = !f.cracks.empty() && f.cracks.front().stage == 0.f;
    float previousStage = -1.f;
    int distinctStages = 0;
    for (auto const& line : f.cracks) {
        stagesValid &= line.stage >= previousStage && line.stage < .96f;
        if (line.stage > previousStage + 1e-6f) ++distinctStages;
        previousStage = line.stage;
    }
    bool hasEarly = false, hasLate = false;
    for (auto const& line : f.cracks) {
        hasEarly |= line.stage <= .05f;
        hasLate |= line.stage >= .65f;
    }
    Check(stagesValid && distinctStages >= 10 && hasEarly && hasLate,
          "crack lines are assigned to distinct progressive health stages");
    FractureSettings dense;
    dense.crackCells = 10.f;
    dense.crackBranches = 0.f;
    auto fd = MakeTileFracture(15,5,dense);
    Check(fd.shards.size() > f.shards.size(), "fracture settings change the generated network density");

    double area = 0;
    for (auto const& shard : f.shards) for (auto const& tri : shard.triangles) {
        auto a = tri[1]-tri[0], b = tri[2]-tri[0];
        area += std::abs(double(a.x)*b.y - double(a.y)*b.x) * .5;
    }
    Check(std::abs(area-1.0) < 1e-3, "shard triangulation covers the whole tile");

    Universe room({26,12});
    room.FillRoom(Cell(48));
    BrokenTiles broken;
    broken.tiles[0] = {15,5,(uint16_t)room.TileIndex(15,5)};
    broken.count = 1;
    TileDebris debris;
    debris.Tick(broken);
    auto const& burst = debris.bursts.back();
    bool alongCracks = burst.pieces.size() == f.shards.size();
    for (size_t i=0; i<burst.pieces.size() && alongCracks; ++i) {
        alongCracks &= burst.pieces[i].triangles.size() == f.shards[i].triangles.size();
        for (size_t k=0; k<burst.pieces[i].triangles.size() && alongCracks; ++k)
            for (int q=0; q<3; ++q)
                alongCracks &= same(burst.pieces[i].triangles[k][q], f.shards[i].triangles[k][q]);
    }
    Check(alongCracks && burst.ticks == 0, "tile pieces break apart along the complete crack network");
    std::puts("PASS cracks: complete Voronoi-like network, staged lines, matching debris pieces");
}

void PlanetRepositoryStore() {
    namespace fs = std::filesystem;
    auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto root = fs::temp_directory_path() / ("terra_star_ship3_repo_" + std::to_string(stamp));
    auto worldDir = root;
    fs::remove_all(root);
    fs::create_directories(worldDir);
    auto const& assets = PlanetLibrary::BuiltIn()->Assets();
    Check(assets.size() == 240, "built-in catalogue has 240 placeholder planets");
    for (int i = 0; i < PlanetRepository::tierCount; ++i) {
        Check(PlanetRepository::TierForRadius(PlanetRepository::tierRadii[i]) == i, "tier radius maps to its tier");
        Check(PlanetRepository::MeasuredRadius(PlanetRepository::tierRadii[i]) == PlanetRepository::TierRadiusMax(i),
              "tier maximum is measured from the jagged ring mask");
    }
    Check(PlanetRepository::TierRadiusMax(0) == 34 && PlanetRepository::TierRadiusMax(1) == 63
          && PlanetRepository::TierRadiusMax(2) == 94 && PlanetRepository::TierRadiusMax(3) == 115
          && PlanetRepository::TierRadiusMax(4) == 126, "measured tier maxima cover the drawn rings");
    Check(PlanetRepository::TierForRadius(32) == 0 && PlanetRepository::TierForRadius(33) == 1
          && PlanetRepository::TierForRadius(60) == 1 && PlanetRepository::TierForRadius(61) == 2
          && PlanetRepository::TierForRadius(90) == 2 && PlanetRepository::TierForRadius(91) == 3
          && PlanetRepository::TierForRadius(110) == 3 && PlanetRepository::TierForRadius(111) == 4
          && PlanetRepository::TierForRadius(120) == 4, "tier boundaries use measured ring radii");
    PlanetDesign sample;
    sample.recipe = {1, 88, 321, 120, 60};
    sample.paint[100] = terra::Gold;
    Check(PlanetDesign::Decode(sample.Encode()) == sample, "TS2PLANET byte encoding round trips");
    PlanetEditorMemo sampleMemo{2.5f, 140.25f, 111.5f, 7.f, terra::Silver, true, 94};
    Check(PlanetEditorMemo::Decode(sampleMemo.Encode()) == sampleMemo, "editor memo encoding round trips");
    bool badMemoRejected{};
    auto badMemoBytes = sampleMemo.Encode();
    badMemoBytes[0] = 'X';
    try { PlanetEditorMemo::Decode(badMemoBytes); } catch (std::exception const&) { badMemoRejected = true; }
    Check(badMemoRejected, "corrupt editor memo is rejected");
    auto badCapBytes = sampleMemo.Encode();
    badCapBytes[22] = 200;
    badMemoRejected = false;
    try { PlanetEditorMemo::Decode(badCapBytes); } catch (std::exception const&) { badMemoRejected = true; }
    Check(badMemoRejected, "invalid radius cap is rejected");
    {
        PlanetRepository repo;
        Check(!repo.Ready(), "repository starts closed");
        repo.Open(worldDir);
        Check(repo.Ready() && fs::exists(PlanetRepository::MdbPath(worldDir)),
              "repository creates planets.mdb");
        auto entries = repo.List();
        std::array<int, PlanetRepository::tierCount> counts{};
        for (auto const& entry : entries) ++counts[PlanetRepository::TierForRadius(entry.recipe.radius)];
        bool mapped = entries.size() == assets.size() && entries.front().id == 1 && entries.back().id == 240;
        for (size_t i = 0; i < assets.size() && i < entries.size(); ++i)
            if (entries[i].id != int(i + 1) || entries[i].recipe != assets[i].recipe) mapped = false;
        Check(mapped && (counts == std::array<int, 5>{48, 48, 48, 48, 48}),
              "fresh repositories seed built-in placeholders evenly across tiers");
        Check(entries.front().name == PlanetRepository::Name(assets.front().recipe, 1),
              "entries default to their derived catalogue name");
        bool loose{};
        std::error_code ec;
        for (std::filesystem::directory_iterator it(worldDir, ec), end;
             !ec && it != end; it.increment(ec))
            if (it->path().filename().string().starts_with("planet-")) loose = true;
        Check(!loose, "repository stores planets only in planets.mdb");
        Check(fs::file_size(PlanetRepository::MdbPath(worldDir)) < 2 * 1024 * 1024,
              "zstd-compressed placeholder values keep planets.mdb small");
        auto design = repo.Load(1);
        Check(design.recipe == assets.front().recipe && design.paint == PlanetDesign{}.paint,
              "placeholders start as generated recipes with the natural paint layer");
        PlanetEditorMemo loadedMemo;
        Check(!repo.LoadEditorMemo(1, loadedMemo), "unedited planets have no editor state");
        Check(repo.NextId() == 241, "next id follows the largest stored planet");
        Check(PlanetRepository::Name({0, 60, 1, 100, 100}, 7) == "冰晶星  #007"
              && PlanetRepository::TierTitle(0).find("尺寸等级 1") != std::string::npos,
              "names and tier titles are readable");
        Check(repo.Contains(1) && !repo.Contains(9999), "contains distinguishes stored planets");
        repo.Rename(1, "  测试星球  ");
        Check(repo.DisplayName(1, assets.front().recipe) == "测试星球" && repo.List().front().name == "测试星球",
              "rename stores a trimmed custom name");
        repo.Rename(1, "   ");
        Check(repo.DisplayName(1, assets.front().recipe) == PlanetRepository::Name(assets.front().recipe, 1),
              "blank rename restores the derived name");
        repo.Rename(2, "持久名称");
        PlanetEditorMemo removedMemo{1.5f, 130.25f, 126.75f, 4.f, terra::Iron, true};
        repo.SaveEditorMemo(1, removedMemo);
        Check(repo.LoadEditorMemo(1, loadedMemo) && loadedMemo == removedMemo,
              "edited planets keep their editor state");
        Check(repo.Remove(1) && !repo.Contains(1) && repo.List().size() == assets.size() - 1,
              "removing a planet deletes its LMDB entry");
        Check(!repo.LoadEditorMemo(1, loadedMemo), "removing a planet drops its editor state");
        Check(!repo.Remove(1), "removing a missing planet returns false");
        int id = repo.Create(sample);
        Check(id == 241 && repo.Contains(id) && repo.Load(id) == sample, "new planets join the LMDB repository");
        repo.Rename(id, "旧名称");
        Check(repo.Remove(id) && repo.Create(sample) == id
              && repo.DisplayName(id, sample.recipe) == PlanetRepository::Name(sample.recipe, id),
              "reused highest planet id does not inherit a name");
        sample.recipe.seed = 777;
        repo.Save(2, sample);
        Check(repo.Load(2) == sample, "saving updates the compressed value");
        PlanetEditorMemo savedMemo{2.5f, 140.25f, 111.5f, 7.f, terra::Silver, true, 94};
        repo.Save(2, sample, savedMemo);
        Check(repo.Load(2) == sample && repo.LoadEditorMemo(2, loadedMemo) && loadedMemo == savedMemo,
              "saving an edited planet stores its editor state");
        repo.Close();
        Check(!repo.Ready(), "closing releases the LMDB environment");
        repo.Open(worldDir);
        Check(!repo.Contains(1) && repo.Contains(241) && repo.Load(2) == sample
              && repo.LoadEditorMemo(2, loadedMemo) && loadedMemo == savedMemo
              && repo.DisplayName(2, sample.recipe) == "持久名称",
              "reopening keeps edits, editor state, custom names and does not reseed deleted placeholders");
        Check(repo.List().size() == assets.size(), "reopened repository keeps the same entry count");
        Check(!repo.Remove(9999), "removing a missing planet fails cleanly");
        repo.Close();
    }
    fs::remove_all(root);

    auto worldRoot = fs::temp_directory_path() / ("terra_star_ship3_world_repo_" + std::to_string(stamp));
    auto repoWorldDir = worldRoot;
    auto repoWorldMap = repoWorldDir / "map_001.mdb";
    fs::remove_all(worldRoot);
    {
        PlanetRepository repo;
        repo.Open(repoWorldDir);
        Check(repo.Remove(1), "prepare repository with a missing low id");
        Universe world;
        LoadProgress progress;
        {
            Storage storage;
            storage.Open(repoWorldMap, world, 2026, progress);
            Check(!fs::exists(worldRoot / "planet-library.ts2l") && world.bodies.empty()
                  && world.planetLibrary == nullptr,
                  "new maps start blank without touching the planet repository");
            storage.Save(world, true);
            auto source = PlanetLibrary::FromRepository(repo, repoWorldDir);
            Check(source && source->Assets().size() == 239
                  && !source->Find(1) && source->Find(2) && source->Find(240),
                  "auto-fill library is built from planets.mdb entries");
            world.Fill(777, source, {});
            storage.WriteWorld(world, progress);
            Check(world.seed == 777 && world.planetLibrary
                  && world.planetLibrary->Assets().size() == 239,
                  "auto-fill uses the planets.mdb library and persists");
            storage.Save(world, true);
        }
        repo.Close();
    }
    fs::remove_all(worldRoot);
    std::puts("PASS planet repository: LMDB storage, zstd values, tier grouping, removal, names and world generation");
}
void WorldFill() {
    namespace fs = std::filesystem;
    constexpr int c = Universe::width / 2;
    auto library = PlanetLibrary::BuiltIn();

    std::array<float, 5> ratios{0.f, .5f, 1.f, 0.f, 1.f};
    auto filtered = library->Filtered(4242, ratios);
    std::array<int, 5> counts{};
    for (auto const& asset : filtered.Assets()) ++counts[asset.tier];
    Check(counts == std::array<int, 5>{0, 24, 48, 0, 48}
          && !filtered.HasTier(0) && !filtered.HasTier(3) && filtered.HasTier(1)
          && filtered.HasTier(2) && filtered.HasTier(4),
          "tier inclusion ratios keep the requested share of each planet tier");
    auto filteredAgain = library->Filtered(4242, ratios);
    bool sameFilter = filtered.Assets().size() == filteredAgain.Assets().size();
    for (size_t i = 0; i < filtered.Assets().size() && sameFilter; ++i)
        sameFilter = filtered.Assets()[i].id == filteredAgain.Assets()[i].id;
    Check(sameFilter, "tier filtering is deterministic for a map seed");

    Universe base;
    base.Fill(2026, library, {});
    Universe repeat;
    repeat.Fill(2026, library, {});
    Check(!base.bodies.empty() && !base.giants.empty() && base.bodies.size() == repeat.bodies.size()
          && base.bodies.front().x == repeat.bodies.front().x
          && base.bodies.front().y == repeat.bodies.front().y
          && base.bodies.front().radius == repeat.bodies.front().radius
          && base.bodies.front().seed == repeat.bodies.front().seed,
          "auto-fill creates a deterministic body catalogue");
    int sampleChunk = -1;
    for (int id = 0; id < Universe::count && sampleChunk < 0; ++id)
        if (base.chunks[id].cells) sampleChunk = id;
    Check(sampleChunk >= 0 && repeat.chunks[sampleChunk].cells
          && *base.chunks[sampleChunk].cells == *repeat.chunks[sampleChunk].cells,
          "auto-fill bakes deterministic terrain chunks");

    Universe planned;
    planned.Fill(2026, library);
    Check(planned.bodies.size() == base.bodies.size()
          && planned.bodies.front().x == base.bodies.front().x
          && planned.bodies.front().seed == base.bodies.front().seed,
          "Plan remains the default full-layout entry point");

    WorldFillParams noGiants;
    noGiants.tierRatio = {1.f, 1.f, 1.f, 1.f, 0.f};
    Universe smallWorld;
    smallWorld.Fill(2026, library, noGiants);
    bool tiersOk = !smallWorld.bodies.empty();
    for (auto const& b : smallWorld.bodies) {
        auto* asset = smallWorld.planetLibrary->Find(b.seed);
        int tier = PlanetLibrary::TierForRadius(b.radius);
        if (!asset || int(asset->tier) != tier || tier == 4) tiersOk = false;
    }
    Check(tiersOk && smallWorld.giants.empty() && smallWorld.bodies.size() < base.bodies.size(),
          "a 0% tier ratio removes that tier from auto-fill and selections stay in-tier");

    WorldFillParams large;
    large.size = 2.f;
    Universe scaled;
    scaled.Fill(2026, library, large);
    Check(!scaled.bodies.empty() && scaled.bodies.front().x == c && scaled.bodies.front().y == c
          && scaled.bodies.front().radius == 348,
          "total size multiplier scales body radii and home spacing");

    WorldFillParams sparse;
    sparse.density = .5f;
    Universe halfDense;
    halfDense.Fill(2026, library, sparse);
    Check(!halfDense.bodies.empty() && halfDense.bodies.size() < base.bodies.size(),
          "density multiplier scales generated body counts");

    WorldFillParams noHome;
    noHome.homeSystem = false;
    Universe wild;
    wild.Fill(2026, library, noHome);
    bool noCenter = !wild.bodies.empty();
    for (auto const& b : wild.bodies)
        if (b.x == c && b.y == c) noCenter = false;
    Check(noCenter, "home system toggle removes the fixed starting cluster");

    WorldFillParams none;
    none.tierRatio = {0.f, 0.f, 0.f, 0.f, 0.f};
    Universe empty;
    empty.Fill(2026, library, none);
    Check(empty.bodies.empty() && empty.giants.empty(), "0% across every tier generates no bodies");
}

void BlankMap() {
    namespace fs = std::filesystem;
    auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto root = fs::temp_directory_path() / ("terra_star_ship3_blank_" + std::to_string(stamp));
    auto dir = root / "map_001.mdb";
    fs::remove_all(root);
    constexpr int c = Universe::width / 2;
    {
        Universe world;
        LoadProgress progress;
        Storage storage;
        storage.Open(dir, world, 777, progress);
        Check(fs::exists(dir) && !fs::exists(root / "planets.mdb"),
              "opening a new map creates a blank save without reading planets.mdb");
        bool allVacuum = world.seed == 777 && world.bodies.empty() && world.giants.empty()
                         && world.explored.size() == Universe::fogBytes;
        for (auto const& chunk : world.chunks)
            if (!chunk.generated || chunk.cells || chunk.occupied) allVacuum = false;
        Check(allVacuum && world.Get(c, c) == vacuum,
              "new map is an empty generated vacuum world with hidden fog");
        storage.Save(world, true);
    }
    {
        Universe loaded;
        LoadProgress progress;
        Storage storage;
        storage.Open(dir, loaded, 999, progress);
        Check(loaded.seed == 777 && loaded.bodies.empty() && loaded.Get(c, c) == vacuum
              && loaded.chunks[Universe::Id(c, c)].generated && !loaded.chunks[Universe::Id(c, c)].cells
              && loaded.explored.size() == Universe::fogBytes,
              "blank map round trips without auto-generating");
    }
    std::vector<Body> savedBodies;
    Universe::Cells sample{};
    uint32_t sampleChunk{};
    {
        Universe world;
        LoadProgress progress;
        Storage storage;
        storage.Open(dir, world, 999, progress);
        WorldFillParams params;
        params.density = .5f;
        params.size = 1.f;
        params.homeSystem = true;
        params.tierRatio = {1.f, 1.f, 1.f, 0.f, 1.f};
        Universe filled;
        filled.Fill(777, PlanetLibrary::BuiltIn(), params);
        bool tierOk = !filled.bodies.empty();
        for (auto const& b : filled.bodies)
            if (PlanetLibrary::TierForRadius(b.radius) == 3) tierOk = false;
        int chunkId = -1;
        for (int id = 0; id < Universe::count && chunkId < 0; ++id)
            if (filled.chunks[id].cells) chunkId = id;
        Check(tierOk && !filled.giants.empty() && chunkId >= 0,
              "auto-fill builds a populated world from the chosen tiers");
        sampleChunk = uint32_t(chunkId);
        sample = *filled.chunks[chunkId].cells;
        savedBodies = filled.bodies;
        for (auto& chunk : filled.chunks) { chunk.revision = 1; chunk.savedRevision = 0; }
        storage.WriteWorld(filled, progress);
        Check(filled.seed == 777 && filled.savedExploredRevision == filled.exploredRevision
              && filled.shipPose.revision == filled.shipPose.savedRevision,
              "full save commits the replacement world metadata");
    }
    {
        Universe reloaded;
        LoadProgress progress;
        Storage storage;
        storage.Open(dir, reloaded, 123, progress);
        bool sameBodies = reloaded.seed == 777 && reloaded.bodies.size() == savedBodies.size();
        for (size_t i = 0; i < savedBodies.size() && sameBodies; ++i) {
            auto const& a = reloaded.bodies[i];
            auto const& b = savedBodies[i];
            sameBodies = a.x == b.x && a.y == b.y && a.radius == b.radius
                      && a.type == b.type && a.seed == b.seed;
        }
        Check(sameBodies && reloaded.chunks[sampleChunk].cells
              && *reloaded.chunks[sampleChunk].cells == sample,
              "filled world and terrain survive a full save round trip");
    }
    fs::remove_all(root);
    std::puts("PASS world fill: tier ratios, density, size, home toggle and blank map auto-fill save round trip");
}

void MapThumbnailLoad() {
    namespace fs = std::filesystem;
    auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto root = fs::temp_directory_path() / ("terra_star_ship3_thumb_" + std::to_string(stamp));
    fs::remove_all(root);

    auto missingFile = root / "missing" / "map_001.mdb";
    auto missing = LoadMapThumbnail(missingFile);
    Check(missing.size == mapThumbnailSize && missing.pixels.empty() && !missing.hasContent,
          "missing map files yield an empty thumbnail");

    Universe blank;
    LoadProgress progress;
    {
        Storage storage;
        storage.Open(missingFile, blank, 2026, progress);
    }
    auto blankThumb = LoadMapThumbnail(missingFile);
    Check(blankThumb.size == mapThumbnailSize && blankThumb.pixels.empty() && !blankThumb.hasContent,
          "blank map saves yield an empty thumbnail");

    auto filledFile = root / "filled" / "map_001.mdb";
    Universe world;
    {
        LoadProgress p;
        Storage storage;
        storage.Open(filledFile, world, 2026, p);
        world.Fill(2026, PlanetLibrary::BuiltIn(), {});
        storage.WriteWorld(world, p);
    }
    fs::permissions(filledFile, fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write,
                    fs::perm_options::remove);
    auto thumb = LoadMapThumbnail(filledFile);
    Check(thumb.pixels == MakeMapThumbnail(world).pixels, "session and disk thumbnail samples agree");
    fs::permissions(filledFile, fs::perms::owner_write, fs::perm_options::add);
    Check(thumb.hasContent && thumb.size == mapThumbnailSize
          && thumb.pixels.size() == size_t(mapThumbnailSize) * mapThumbnailSize * 4,
          "read-only filled maps yield a full RGBA thumbnail");
    int sampleChunk = -1;
    for (int id = 0; id < Universe::count; ++id) {
        int cx = id % Universe::cols, cy = id / Universe::cols;
        if (world.Get(cx * Universe::side + Universe::side / 2,
                      cy * Universe::side + Universe::side / 2) != vacuum) {
            sampleChunk = id;
            break;
        }
    }
    bool pixelSet{};
    if (sampleChunk >= 0) {
        auto* p = &thumb.pixels[size_t(sampleChunk) * 4];
        pixelSet = p[3] == 255 && !(p[0] == 5 && p[1] == 14 && p[2] == 29);
    }
    Check(sampleChunk >= 0 && pixelSet,
          "thumbnail pixels sample the real chunk-center terrain of the saved map");
    fs::remove_all(root);
    std::puts("PASS map thumbnail: missing/blank saves are empty and filled maps sample real terrain");
}

int main() {
    SaveSafety();
    FogCache();
    Universe world;
    Steering(world);
    Acceleration(world);
    GhostMode();
    Driving();
    PointerControls();
    MouseFollow();
    MouseAlongEdge();
    MouseBackOut();
    MouseUnderLedge();
    MouseInNotch();
    GamepadDriving();
    CameraLook();
    Shake();
    Mining(world);
    Breakthrough();
    ReverseCut();
    GroundAtlas();
    Treasures();
    Debris();
    Cracks();
    Collision(world);
    WingSteering();
    BladeSlide();
    CornerSteering();
    WallScrape();
    TorqueRecoil();
    ShipScaling();
    AngledWallDamage();
    DrillDamageZone();
    Health();
    Spawn();
    RoomTerrain();
    Tunnel();
    FixedStep();
    Settings();
    LabEstimates();
    FogOfWar();
    MinimapZoom();
    ViewportReveal();
    MinimapDrag();
    FlightIntoFog();
    PlanetEditing();
    PlanetRepositoryStore();
    MapRepositoryStore();
    WorldFill();
    BlankMap();
    MapThumbnailLoad();
    Persistence();
    std::puts("PASS steering, speed, rotation, damage, contact, sliding, spawn and terrain health");
}
