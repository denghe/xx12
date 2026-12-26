#include "ship.h"
#include "xx_gamepad.h"

#include <cmath>
#include <numbers>

namespace terra_star {
namespace {

using namespace xx;
constexpr double pi = std::numbers::pi;
constexpr int frameWidth = 704, frameHeight = 368, columns = 4, rows = 6;
// DrawOutline expands the inset rectangle back to the full frame before anchoring.
constexpr int outline = 6, inset = outline + 1;
constexpr int spriteWidth = frameWidth - 2 * inset, spriteHeight = frameHeight - 2 * inset;
// The stern and tip are at x=14 and x=682. Place them 1 cell behind and
// 1.5 cells ahead of the ship's logical center, respectively.
constexpr int stern = 14, shipLength = 682 - stern;
constexpr float lengthInCells = 2.5f;
constexpr float pivotX = (stern + shipLength / lengthInCells) / frameWidth;

} // namespace

xx::XY Ship::DriveInput(xx::GameBase const& game) {
    auto const& buttons = game.joy.btns;
    auto held = [&](int key, int arrow, int dpad) {
        return game.keyboard[key] || game.keyboard[arrow] || buttons[dpad];
    };
    xx::XY digital{
        held(GLFW_KEY_D, GLFW_KEY_RIGHT, GLFW_GAMEPAD_BUTTON_DPAD_RIGHT)
            - held(GLFW_KEY_A, GLFW_KEY_LEFT, GLFW_GAMEPAD_BUTTON_DPAD_LEFT),
        held(GLFW_KEY_S, GLFW_KEY_DOWN, GLFW_GAMEPAD_BUTTON_DPAD_DOWN)
            - held(GLFW_KEY_W, GLFW_KEY_UP, GLFW_GAMEPAD_BUTTON_DPAD_UP)
    };
    if (!digital.IsZeroSimple()) return digital;

    // GameBase's combined axes have a per-axis dead zone. Read the cached
    // pair from one pad so a shallow heading keeps its small component.
    xx::XY stick{};
    for (int i = 0; i < game.joys.len; ++i) {
        xx::GamepadState pad;
        if (!xx::GamepadGetState(game.joys[i].jid, pad)) continue;
        xx::XY v{pad.axes[GLFW_GAMEPAD_AXIS_LEFT_X], pad.axes[GLFW_GAMEPAD_AXIS_LEFT_Y]};
        if (v.Mag2() > stick.Mag2()) stick = v;
    }
    return Ship::StickInput(stick);
}

namespace {

// Cross sections of the 24-frame silhouette in source pixels. Keep the
// nozzle, fins and collar separate from the narrowing cutting cone.
struct Station { double x, radius; };
constexpr Station profile[]{
    {14, 36}, {46, 49}, {74, 71}, {76, 143}, {141, 143},
    {201, 88}, {238, 86}, {293, 120}, {309, 144}, {682, 0}
};
struct Section { XYd left, right; };
using Footprint = std::array<Section, std::size(profile)>;

XYd Direction(double angle) { return {std::cos(angle), std::sin(angle)}; }

Footprint MakeFootprint(XYd center, XYd forward) {
    constexpr double cellsPerPixel = double(lengthInCells) / shipLength;
    Footprint shape;
    for (size_t i = 0; i < shape.size(); ++i) {
        auto [x, radius] = profile[i];
        auto axis = center + forward * ((x - stern) * cellsPerPixel - 1.);
        auto side = XYd{-forward.y, forward.x} * (radius * cellsPerPixel);
        shape[i] = {axis - side, axis + side};
    }
    return shape;
}

// Intersect the convex hull of a swept section with each unit-height row.
// The extreme X values are either vertices in the row or edge crossings
// at its borders. All hull edges are among these 28 pairs, so interior
// diagonals are harmless and no sorting or hull allocation is needed.
bool BlockedSection(Universe const& world, std::array<XYd, 8> const& points) {
    double top = points[0].y, bottom = top;
    for (auto p : points) {
        top = std::min(top, p.y);
        bottom = std::max(bottom, p.y);
    }
    constexpr double eps = 1e-8; // permit tangential movement along a face
    if (top < -eps || bottom > Universe::width + eps) return true;
    int endY = int(std::ceil(bottom - eps));
    for (int y = int(std::floor(top + eps)); y < endY; ++y) {
        double lo = Universe::width, hi = 0;
        auto include = [&](double x) { lo = std::min(lo, x); hi = std::max(hi, x); };
        for (size_t i = 0; i < points.size(); ++i) {
            auto a = points[i];
            if (a.y >= y && a.y <= y+1) include(a.x);
            for (size_t j = 0; j < i; ++j) {
                auto b = points[j];
                for (int edge : {y, y+1}) {
                    if ((a.y < edge) != (b.y < edge))
                        include(a.x + (b.x - a.x) * ((edge - a.y) / (b.y - a.y)));
                }
            }
        }
        if (lo < -eps || hi > Universe::width + eps) return true;
        int endX = int(std::ceil(hi - eps));
        for (int x = int(std::floor(lo + eps)); x < endX; ++x)
            if (!terra::Empty(world.Get(x, y))) return true;
    }
    return false;
}

bool Blocked(Universe const& world, Footprint const& from, Footprint const& to) {
    // Test the cutting cone first: it is usually the only obstruction.
    for (size_t i = from.size()-1; i > 0; --i) {
        if (BlockedSection(world, {from[i-1].left, from[i-1].right, from[i].left, from[i].right,
                                   to[i-1].left, to[i-1].right, to[i].left, to[i].right})) return true;
    }
    return false;
}

// Clip both cutting edges (tip first) against each nearby cell. The small
// tolerance includes the last safe pose returned by sweep bisection.
constexpr double contactSlop = .00001;
bool Touches(XYd tip, XYd base, int x, int y, XYd& point) {
    double enter = 0, exit = 1;
    auto clip = [&](double origin, double d, double lo) {
        double a = lo - contactSlop - origin, b = lo + 1 + contactSlop - origin;
        if (std::abs(d) < 1e-12) return a <= 0 && b >= 0;
        if (d < 0) std::swap(a,b);
        enter = std::max(enter, a / d);
        exit = std::min(exit, b / d);
        return enter <= exit;
    };
    auto edge = base - tip;
    if (!clip(tip.x, edge.x, x) || !clip(tip.y, edge.y, y)) return false;
    point = tip + edge * enter;
    return true;
}

template<typename F>
void DrillContacts(Universe const& world, Footprint const& shape, F&& contact) {
    auto tip = shape.back().left;
    auto [a,b] = shape[shape.size()-2];
    int x0 = std::max(0, int(std::floor(std::min({a.x,b.x,tip.x}) - contactSlop)));
    int y0 = std::max(0, int(std::floor(std::min({a.y,b.y,tip.y}) - contactSlop)));
    int x1 = std::min(Universe::width-1, int(std::floor(std::max({a.x,b.x,tip.x}) + contactSlop)));
    int y1 = std::min(Universe::width-1, int(std::floor(std::max({a.y,b.y,tip.y}) + contactSlop)));
    for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
        if (terra::Empty(world.Get(x,y))) continue;
        XYd point;
        if (!Touches(tip,a,x,y,point) && !Touches(tip,b,x,y,point)) continue;
        // At a corner prefer the face facing the drill, including seams
        // where the tip is cutting two adjacent tiles simultaneously.
        auto offset = point - XYd{x+.5, y+.5};
        auto back = (a+b)*.5 - tip;
        bool verticalFace = std::abs(offset.x) >= .5-contactSlop*2 &&
            (std::abs(offset.y) < .5-contactSlop*2 || offset.x*back.x >= offset.y*back.y);
        XYd normal = verticalFace ? XYd{std::copysign(1., offset.x),0} : XYd{0,std::copysign(1.,offset.y)};
        contact(x,y,point,normal);
    }
}

} // namespace

xx::Shared<xx::Texture> Ship::LoadAtlas() {
    auto res = FindResourceW(nullptr, L"MINER07", RT_RCDATA);
    auto data = res ? LockResource(LoadResource(nullptr, res)) : nullptr;
    if (!data) throw std::runtime_error("Missing MINER07 resource");
    try {
        auto sheet = xx::GameBase::instance->LoadTextureFromData(data, SizeofResource(nullptr, res));
        if (sheet->size != xx::XY{columns * frameWidth, rows * frameHeight})
            throw std::runtime_error("Unexpected MINER07 sheet dimensions");
        // Both frame dimensions are multiples of 16. Stop before neighboring frames mix.
        sheet->TryGenerateMipmap(5);
        sheet->SetParm(xx::TextureFilter::Linear);
        return sheet;
    } catch (std::string const& error) {
        throw std::runtime_error(error);
    }
}

void Ship::Reset() {
    position = {Universe::width * .5f, Universe::width * .5f};
    heading = 0;
    forwardSpeed = 0;
    exhaust = {};
    drilling = false;
    previous = {position, heading};
    drillFrame = frameAdvance = 0;
    spinTicks = hitPhase = sparkPhase = 0;
    sparkSeed = 0x6d2b79f5u;
    sparks.clear();
    sparkDraws.clear();
    contactDraws.clear();
    contacts.clear();
    movedThisTick = false;
    PrepareRotation(0);
}

void Ship::Spawn(Universe& world) {
    Reset();
    // Home is inside the central planet, also in pre-collision saves.
    // Leave pivot room and place the tip flush against the right wall.
    constexpr int center = Universe::width / 2;
    for (int y = center-2; y < center+2; ++y)
        for (int x = center-2; x < center+2; ++x)
            world.Dig({x,y,0});
    position.x += .5;
    previous.position = position;
}

void Ship::TickRotation() {
    double before = RotationSpeed();
    if (spinTicks < rampTicks) ++spinTicks;
    frameAdvance = (before + RotationSpeed()) * .5 * SimulationClock::step;
    drillFrame = std::fmod(drillFrame + frameAdvance, columns * rows);
}

void Ship::PrepareRotation(double fraction) {
    double phase = drillFrame - (1.-fraction) * frameAdvance;
    if (phase < 0) phase += columns * rows;
    int frame = int(phase) % (columns * rows);
    drawFrame = xx::UVRect{uint16_t(frame % columns * frameWidth + inset),
                           uint16_t(frame / columns * frameHeight + inset), spriteWidth, spriteHeight};
}

void Ship::SpawnSpark(xx::XYd point, xx::XYd normal, bool destroyed) {
    auto random = [&] {
        sparkSeed = sparkSeed * 1664525u + 1013904223u;
        return float(sparkSeed >> 8) * (1.f / 16777216.f);
    };
    xx::XYd tangent{-normal.y, normal.x};
    int count = destroyed ? 16 : 4;
    for (int i = 0; i < count && sparks.size() < 192; ++i) {
        // Two fans grazing the cut surface, always into the free half-space.
        double angle = .54 + random() * .93;
        auto direction = normal * std::cos(angle) + tangent * ((i%2 ? 1 : -1) * std::sin(angle));
        auto velocity = direction * (4. + random() * (destroyed ? 11. : 6.));
        float duration = .13f + random() * (destroyed ? .24f : .16f);
        sparks.push_back({point, velocity, duration, duration, .075f + random() * .15f,
                          float(std::atan2(velocity.y, velocity.x))});
    }
}

void Ship::TickSparks() {
    static const double decay = std::exp(-4.5 * SimulationClock::step);
    for (auto& spark : sparks) {
        spark.life -= float(SimulationClock::step);
        spark.position += spark.velocity * ((1. - decay) / 4.5);
        spark.velocity *= decay;
    }
    std::erase_if(sparks, [](auto const& s) { return s.life <= 0; });
}

xx::XY Ship::StickInput(xx::XY stick) {
    constexpr float deadZone = .16f;
    float length = stick.Mag();
    if (length <= deadZone) return {};
    float throttle = (std::min(length, 1.f) - deadZone) / (1.f - deadZone);
    return stick * (throttle / length);
}

Ship::Pose Ship::Interpolate(double fraction) const {
    return {previous.position + (position-previous.position)*fraction,
            previous.heading + std::remainder(heading-previous.heading, 2*pi)*fraction};
}

void Ship::Tick(Universe& world, xx::XY input, bool drill, bool enabled) {
    previous = {position, heading};
    movedThisTick = false;
    contacts.clear();
    TickRotation();
    TickSparks();
    if (!enabled) {
        forwardSpeed = 0;
        input = {};
        drill = false;
    }
    float throttle = std::min(1.f, input.Mag());
    exhaust.power = 0;
    drilling = throttle > 0 || forwardSpeed > 0 || drill;
    if (!drilling) {
        hitPhase = sparkPhase = 0;
        return;
    }

    constexpr double turnRate = turnDegreesPerSecond * pi / 180.;
    double target = throttle ? std::atan2(double(input.y), double(input.x)) : heading;
    constexpr double step = SimulationClock::step;
    static const double decay = std::exp(-damping * step);
    auto shape = MakeFootprint(position, Direction(heading));
    // Each trial sweeps the complete hull from the last valid pose. Stop
    // within contactSlop, even when a fast step would pass through a corner.
    auto sweep = [&](xx::XYd move, double turn) {
        if (move.IsZeroSimple() && !turn) return 1.;
        auto pose = [&](double t) { return MakeFootprint(position + move*t, Direction(heading + turn*t)); };
        auto next = pose(1);
        double fraction = 1.;
        if (Blocked(world, shape, next)) {
            fraction = 0;
            double hi = 1;
            double extent = std::abs(move.x) + std::abs(move.y) + 1.5*std::abs(turn);
            while ((hi-fraction)*extent > contactSlop*.5) {
                double mid = (hi+fraction)*.5;
                if (Blocked(world, shape, pose(mid))) hi = mid;
                else fraction = mid;
            }
            if (!fraction) return 0.;
            next = pose(fraction);
        }
        position += move*fraction;
        heading = std::remainder(heading + turn*fraction, 2*pi);
        shape = next;
        return fraction;
    };
    if (throttle || forwardSpeed) {
        double error = std::remainder(target - heading, 2*pi);
        double turn = std::clamp(error, -turnRate * step, turnRate * step);
        turn *= sweep({}, turn);
        // Travel along the turning arc. Brake on sharp turns and pivot in
        // place while the requested direction is behind the craft.
        double alignment = std::max(0., std::cos(error - turn * .5));
        double limit = speed * alignment * alignment;
        double desired = limit * throttle;
        double before = std::min(forwardSpeed, limit);
        if (before <= desired) {
            forwardSpeed = std::min(desired, before + acceleration * step);
        } else {
            // Exponential drag plus a small constant resistance gives a
            // finite stop instead of creeping indefinitely at low speed.
            constexpr double friction = 1.;
            forwardSpeed = desired + std::max(0., (before - desired + friction) * decay - friction);
        }
        auto move = Direction(heading - turn*.5) * ((before + forwardSpeed) * .5 * step);
        auto fraction = sweep(move, 0);
        double travelSpeed = forwardSpeed;
        if (fraction < 1.) {
            // Keep tangential travel along a wall. A head-on hit consumes
            // momentum, so drilling through never launches the ship.
            auto remaining = move * (1.-fraction);
            xx::XYd slide{};
            if (std::abs(move.x) > contactSlop && std::abs(move.y) > contactSlop) {
                slide.x = remaining.x * sweep({remaining.x,0}, 0);
                slide.y = remaining.y * sweep({0,remaining.y}, 0);
            }
            double distance = std::hypot(slide.x, slide.y);
            if (distance < contactSlop) forwardSpeed = travelSpeed = 0;
            else travelSpeed *= distance / std::hypot(remaining.x, remaining.y);
        }
        exhaust.power = float(travelSpeed / speed);
    }
    movedThisTick = position != previous.position;

    // Integer phases preserve the cadence even for rates that don't divide 120.
    constexpr int hz = SimulationClock::hz;
    hitPhase += std::clamp(int(tuning.drill.hitsPerSecond), 0, hz);
    sparkPhase += 30;
    bool hit = hitPhase >= hz, emit = sparkPhase >= hz;
    auto damage = uint16_t(std::clamp(int(tuning.drill.damage), 1, 65535));
    DrillContacts(world, shape, [&](int x, int y, xx::XYd point, xx::XYd normal) {
        bool destroyed = hit && world.Damage(x,y,damage);
        if (!destroyed) contacts.push_back({x,y,point});
        if (emit || destroyed) SpawnSpark(point,normal,destroyed);
    });
    if (contacts.empty()) hitPhase = sparkPhase = 0;
    else {
        if (hit) hitPhase -= hz;
        if (emit) sparkPhase -= hz;
    }
}

void Ship::PrepareDraw(Universe const& world, xx::Camera const& camera, Pose pose, double fraction) {
    PrepareRotation(fraction);
    drawCenter = camera.ToScreenPos(pose.position * Universe::tile);
    drawAngle = float(pose.heading);
    drawScale = std::max(22.f, lengthInCells * Universe::tile * camera.scale) / shipLength;
    sparkDraws.clear();
    sparkDraws.reserve(sparks.size());
    for (auto const& spark : sparks) {
        float t = spark.life / spark.duration;
        auto pos = camera.ToScreenPos(spark.position * Universe::tile);
        float size = std::max(2.f, spark.size * Universe::tile * camera.scale * (.4f + .6f*t));
        auto alpha = uint8_t(255*t*(2-t));
        sparkDraws.push_back({pos, {size, std::max(1.5f, size*.23f)}, spark.angle, size*1.25f,
            {255, uint8_t(108+145*t), uint8_t(24+185*t*t), alpha}, {255, 96, 12, alpha}});
    }
    contactDraws.clear();
    float pixels = Universe::tile * camera.scale;
    if (drilling && pixels >= 14) {
        for (auto [x,y,point] : contacts) {
            auto hp = world.GetHealth(x,y);
            if (!hp) continue; // removed by the brush after the collision tick
            auto full = Universe::MaxHealth(world.Get(x,y));
            auto bar = camera.ToScreenPos(xx::XYd{x+.12, y+.84} * Universe::tile);
            xx::XY track{pixels*.76f, std::max(3.f, pixels*.09f)};
            contactDraws.push_back({camera.ToScreenPos(point * Universe::tile), bar, track + 2.f,
                                    {track.x*hp/full, track.y}, pixels*.39f});
        }
    }
    PrepareExhaust();
}

void Ship::PreparePreview(xx::XY center, xx::XY area, float power, double fraction) {
    PrepareRotation(fraction);
    // Frame the full plume so the ship stays still when changing preview speed.
    float left = pivotX * frameWidth - 22 + 440 * tuning.exhaust.length;
    float right = (1 - pivotX) * frameWidth;
    drawScale = std::min(area.x / (left + right), area.y / std::max(float(frameHeight), 312 * tuning.exhaust.width));
    drawCenter = center.AddX((left - right) * drawScale * .5f);
    drawAngle = 0;
    exhaust.power = power;
    PrepareExhaust();
}

void Ship::PrepareExhaust() {
    if (exhaust.power > 0) {
        // Miner 07's nozzle is at (22,184) in the original 704x368 frame.
        auto& game = *xx::GameBase::instance;
        auto clip = xx::XY{2, -2} / game.windowSize;
        xx::XY aft{-std::cos(drawAngle), -std::sin(drawAngle)};
        auto nozzle = drawCenter + aft * ((pivotX * frameWidth - 22) * drawScale);
        exhaust.nozzle = nozzle * clip + xx::XY{-1, 1};
        exhaust.tuning = tuning.exhaust;
        exhaust.along = aft * clip * (drawScale * (90 + 350 * exhaust.power) * tuning.exhaust.length);
        exhaust.across = xx::XY{-aft.y, aft.x} * clip * (drawScale * (65 + 91 * exhaust.power) * tuning.exhaust.width);
        exhaust.time = game.time;
    }
}

void Ship::Draw() const {
    if (!atlas) return;
    auto& q = xx::GameBase::instance->Quad();
    q.DrawOutline(atlas.pointer, drawFrame, drawCenter,
        {pivotX, .5f}, drawScale, drawAngle, 1.f, xx::RGBA8_White, {5, 12, 26, 220}, outline);
    for (auto const& c : contactDraws) {
        q.DrawGlow(c.point, c.glowRadius, {255,125,24,220}, 2.5f, 0.f, 2.5f);
        q.DrawRoundRect(c.bar.AddX(-1), c.trackSize, 2, {11,18,28,228}, 0, {}, {0,.5f});
        q.DrawRoundRect(c.bar, c.fillSize, 1, {255,200,82,255}, 0, {}, {0,.5f});
    }
    for (auto const& spark : sparkDraws) {
        q.DrawGlow(spark.position, spark.glowRadius, spark.glow, 3.f, 0.f, 1.8f);
        q.DrawRoundRect(spark.position, spark.size, 1, spark.color, 0, {}, {.5f, .5f}, spark.angle, 3.f);
    }
}

} // namespace terra_star
