#include "ship.h"

#include <cmath>
#include <numbers>

namespace terra_star {
namespace {

using namespace xx;
constexpr double pi = std::numbers::pi;
constexpr double maxTurn = Ship::turnDegreesPerSecond * pi / 180. * SimulationClock::step;
constexpr int frameWidth = 704, frameHeight = 368, columns = 4, rows = 6;
// Collision and exhaust use the original design coordinates. In shipkit.py the
// 07 camera scales about the frame center to fit the wider spinning blade.
constexpr float atlasScale = .8f;
// DrawOutline expands the inset rectangle by ceil(thickness + 1) before anchoring.
constexpr float outline = 6 * atlasScale;
constexpr int inset = int(outline) + (outline > int(outline)) + 1;
static_assert(inset <= 8); // transparent padding checked by blender/pack.py
constexpr int spriteWidth = frameWidth - 2 * inset, spriteHeight = frameHeight - 2 * inset;
constexpr int stern = 14, shipLength = 682 - stern;
// Keep the pivot at the same place on the sprite (sternReach is also scaled).
constexpr float pivot = stern + shipLength * float(Ship::sternReach / Ship::lengthInCells);
constexpr float pivotX = .5f + (pivot / frameWidth - .5f) * atlasScale;
constexpr float nozzleOffset = pivot - 22;

} // namespace

Ship::Input Ship::DriveInput(xx::GameBase const& game, std::optional<xx::XYd> target) {
    auto const& buttons = game.joy.btns;
    auto held = [&](int key, int arrow, int dpad) {
        return game.keyboard[key] || game.keyboard[arrow] || buttons[dpad];
    };
    bool forward = held(GLFW_KEY_W, GLFW_KEY_UP, GLFW_GAMEPAD_BUTTON_DPAD_UP);
    bool reverse = held(GLFW_KEY_S, GLFW_KEY_DOWN, GLFW_GAMEPAD_BUTTON_DPAD_DOWN);
    bool left = held(GLFW_KEY_A, GLFW_KEY_LEFT, GLFW_GAMEPAD_BUTTON_DPAD_LEFT);
    bool right = held(GLFW_KEY_D, GLFW_KEY_RIGHT, GLFW_GAMEPAD_BUTTON_DPAD_RIGHT);
    // A released trigger is -1. Combining by absolute magnitude would let
    // a second, idle controller mask a partly depressed trigger.
    float x = 0, lt = -1, rt = -1;
    for (auto const& pad : game.joys) {
        float axis = pad.axes[GLFW_GAMEPAD_AXIS_LEFT_X];
        if (std::abs(axis) > std::abs(x)) x = axis;
        lt = std::max(lt,pad.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER]);
        rt = std::max(rt,pad.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER]);
    }
    constexpr float deadZone = .16f;
    if (forward || reverse || left || right || lt > -1 || rt > -1 || std::abs(x) > deadZone) {
        double steer = std::copysign(std::max(0.f,std::abs(x)-deadZone)/(1-deadZone),x);
        return {forward || reverse ? forward-reverse : (lt-rt)*.5,
                left || right ? right-left : steer};
    }
    return {.target=target};
}

namespace {

// Cross sections of the 24-frame silhouette in design coordinates. Keep the
// nozzle, fins and collar separate from the narrowing cutting cone.
struct Station { double x, radius; };
constexpr Station profile[]{
    // Round the nozzle lip inside its one-cell turning radius. A square lip
    // would lock the ship against a flat wall after backing up to it.
    {14, 0}, {17, 36}, {46, 49}, {74, 71}, {76, 143}, {141, 143},
    {201, 88}, {238, 86}, {293, 120}, {309, Ship::drillRadius}, {682, 0}
};
constexpr size_t wingAft = 4, wingFore = 5; // x=76 and 141 in the silhouette
struct Section { XYd left, right; };
using Footprint = std::array<Section, std::size(profile)>;

XYd Direction(double angle) { return {std::cos(angle), std::sin(angle)}; }

Footprint MakeFootprint(XYd center, XYd forward, double scale) {
    double cellsPerPixel = Ship::designToCells * scale;
    double sternReach = Ship::sternReach * scale;
    Footprint shape;
    for (size_t i = 0; i < shape.size(); ++i) {
        auto [x, radius] = profile[i];
        auto axis = center + forward * ((x - stern) * cellsPerPixel - sternReach);
        auto side = XYd{-forward.y, forward.x} * (radius * cellsPerPixel);
        shape[i] = {axis - side, axis + side};
    }
    // Keep the body unchanged; shrink only the red drill cone for physics.
    auto centroid = (shape[9].left + shape[9].right + shape[10].left) * (1./3.);
    auto shrink = [&](XYd p) { return centroid + (p - centroid) * Ship::drillPhysicsScale; };
    shape[9] = {shrink(shape[9].left), shrink(shape[9].right)};
    shape[10] = {shrink(shape[10].left), shrink(shape[10].right)};
    return shape;
}

struct DrillDamage { Section base; XYd tip; };

// The expanded damage zone around the physical (already shrunk) drill cone.
// The centroid is invariant under scaling, so relative to the physical cone
// the damage zone grows by 1.02 / 0.98.
DrillDamage MakeDamageDrill(Footprint const& shape) {
    auto centroid = (shape[9].left + shape[9].right + shape[10].left) * (1./3.);
    constexpr double inflate = Ship::drillDamageScale / Ship::drillPhysicsScale;
    auto grow = [&](XYd p) { return centroid + (p - centroid) * inflate; };
    return {{grow(shape[9].left), grow(shape[9].right)}, grow(shape[10].left)};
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
    if (top < -eps || bottom > world.size.y + eps) return true;
    int endY = int(std::ceil(bottom - eps));
    for (int y = int(std::floor(top + eps)); y < endY; ++y) {
        double lo = world.size.x, hi = 0;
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
        if (lo < -eps || hi > world.size.x + eps) return true;
        int endX = int(std::ceil(hi - eps));
        for (int x = int(std::floor(lo + eps)); x < endX; ++x)
            if (!terra::Empty(world.Get(x, y))) return true;
    }
    return false;
}

// Separating-axis overlap between a convex polygon and one tile.
bool ConvexIntersectsCell(XYd const* pts, size_t count, int cx, int cy) {
    std::array<XYd,4> cell{XYd{cx,cy}, XYd{cx+1,cy}, XYd{cx+1,cy+1}, XYd{cx,cy+1}};
    auto overlaps = [&](XYd axis) {
        if (axis.x*axis.x + axis.y*axis.y < 1e-18) return true;
        double qlo = 1e300, qhi = -1e300, clo = 1e300, chi = -1e300;
        for (size_t i = 0; i < count; ++i) {
            double d = pts[i].x*axis.x + pts[i].y*axis.y;
            qlo = std::min(qlo,d); qhi = std::max(qhi,d);
        }
        for (auto p : cell) {
            double d = p.x*axis.x + p.y*axis.y;
            clo = std::min(clo,d); chi = std::max(chi,d);
        }
        return qhi >= clo && chi >= qlo;
    };
    if (!overlaps({1,0}) || !overlaps({0,1})) return false;
    for (size_t i = 0; i < count; ++i) {
        auto a = pts[i], b = pts[(i+1)%count];
        if (!overlaps({a.y-b.y, b.x-a.x})) return false;
    }
    return true;
}

bool Blocked(Universe const& world, Footprint const& from, Footprint const& to, size_t firstStation = 0) {
    // Test the cutting cone first: it is usually the only obstruction.
    for (size_t i = from.size()-1; i > firstStation; --i) {
        if (BlockedSection(world, {from[i-1].left, from[i-1].right, from[i].left, from[i].right,
                                   to[i-1].left, to[i-1].right, to[i].left, to[i].right})) return true;
    }
    return false;
}

// Include the last safe pose returned by sweep bisection.
constexpr double contactSlop = .00001;

bool CanSlide(XYd move) {
    return std::abs(move.x) > contactSlop && std::abs(move.y) > contactSlop;
}

// The steering motor drives the wing into the wall at omega cross r.
// Cancel the inward component at the fastest closing point. At a tile
// corner the wing itself supplies the contact normal.
XYd WingReaction(Universe const& world, Footprint const& shape, XYd center, XYd velocity, double omega) {
    XYd reaction{};
    double fastest = 0;
    auto solid = [&](int x, int y) {
        return x < 0 || y < 0 || x >= world.size.x || y >= world.size.y || !terra::Empty(world.Get(x,y));
    };
    auto contact = [&](XYd p, XYd normal) {
        auto r = p - center;
        auto v = velocity + XYd{-omega*r.y,omega*r.x};
        double closing = -(v.x*normal.x + v.y*normal.y);
        if (closing > fastest) {
            fastest = closing;
            reaction = normal*closing;
        }
    };
    for (size_t i : {wingAft,wingFore}) {
        for (auto p : {shape[i].left,shape[i].right}) {
            int x = int(std::round(p.x)), y = int(std::round(p.y));
            for (int side : {-1,1}) {
                if (std::abs(p.x-x) < contactSlop && solid(x-(side>0),int(std::floor(p.y)))) contact(p,{side,0});
                if (std::abs(p.y-y) < contactSlop && solid(int(std::floor(p.x)),y-(side>0))) contact(p,{0,side});
            }
        }
    }
    auto corner = [&](XYd a, XYd b) {
        // Each wing segment is shorter than a cell. Only the grid vertex
        // nearest its midpoint can be touching the interior of the edge.
        auto mid = (a+b)*.5;
        XYd p{std::round(mid.x),std::round(mid.y)};
        auto edge = b-a, d = p-a;
        double along = d.x*edge.x + d.y*edge.y;
        if (along <= 0 || along >= edge.x*edge.x + edge.y*edge.y) return;
        auto n = XYd{-edge.y,edge.x} / std::hypot(edge.x,edge.y);
        if (std::abs(d.x*n.x + d.y*n.y) < contactSlop && solid(int(p.x)-(n.x>0),int(p.y)-(n.y>0)))
            contact(p,n);
    };
    for (size_t i = wingAft; i <= wingFore+1; ++i) {
        corner(shape[i-1].left, shape[i].left);
        corner(shape[i].right, shape[i-1].right);
    }
    return reaction;
}

// Clip a cutting edge against a nearby cell, starting at its leading end.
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

enum class CuttingEdges { Cone, Rear, Both };

// Boundary contacts on the physical (shrunk) collision footprint.
template<typename F>
void PhysicalDrillContacts(Universe const& world, Footprint const& shape, F&& contact, CuttingEdges edges = CuttingEdges::Cone) {
    auto tip = shape.back().left;
    auto [a,b] = shape[shape.size()-2];
    // Only the two exposed shoulders between the rim and the fixed collar
    // can cut in reverse. A line across the whole base would include the hull.
    auto [c,d] = shape[shape.size()-3];
    auto lo = a, hi = a;
    auto include = [&](XYd p) {
        lo = {std::min(lo.x,p.x),std::min(lo.y,p.y)};
        hi = {std::max(hi.x,p.x),std::max(hi.y,p.y)};
    };
    include(b);
    if (edges != CuttingEdges::Rear) include(tip);
    if (edges != CuttingEdges::Cone) { include(c); include(d); }
    int x0 = std::max(0, int(std::floor(lo.x - contactSlop)));
    int y0 = std::max(0, int(std::floor(lo.y - contactSlop)));
    int x1 = std::min(world.size.x-1, int(std::floor(hi.x + contactSlop)));
    int y1 = std::min(world.size.y-1, int(std::floor(hi.y + contactSlop)));
    for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
        if (terra::Empty(world.Get(x,y))) continue;
        XYd point;
        bool front = edges != CuttingEdges::Rear && (Touches(tip,a,x,y,point) || Touches(tip,b,x,y,point));
        if (!front && (edges == CuttingEdges::Cone || (!Touches(a,c,x,y,point) && !Touches(b,d,x,y,point)))) continue;
        // At a corner prefer the face facing the drill, including seams
        // where the tip is cutting two adjacent tiles simultaneously.
        auto offset = point - XYd{x+.5, y+.5};
        auto back = front ? (a+b)*.5 - tip : tip - (a+b)*.5;
        bool verticalFace = std::abs(offset.x) >= .5-contactSlop*2 &&
            (std::abs(offset.y) < .5-contactSlop*2 || offset.x*back.x >= offset.y*back.y);
        XYd normal = verticalFace ? XYd{std::copysign(1., offset.x),0} : XYd{0,std::copysign(1.,offset.y)};
        contact(x,y,point,normal);
    }
}

// Area contacts in the expanded mining/damage zone: every solid tile
// intersecting the grown drill cone (or rear shoulder) is reported, so one
// hit can cut many adjacent tiles at once.
template<typename F>
void DamageDrillContacts(Universe const& world, Footprint const& shape, F&& contact, CuttingEdges edges = CuttingEdges::Cone) {
    auto damage = MakeDamageDrill(shape);
    auto [shoulderL, shoulderR] = shape[shape.size()-3];
    std::array<XYd,3> front{damage.base.left, damage.tip, damage.base.right};
    std::array<XYd,4> rear{shoulderL, shoulderR, damage.base.right, damage.base.left};
    bool useFront = edges != CuttingEdges::Rear;
    bool useRear = edges != CuttingEdges::Cone;
    XYd lo{1e300,1e300}, hi{-1e300,-1e300};
    auto include = [&](XYd p) {
        lo = {std::min(lo.x,p.x),std::min(lo.y,p.y)};
        hi = {std::max(hi.x,p.x),std::max(hi.y,p.y)};
    };
    if (useFront) for (auto p : front) include(p);
    if (useRear) for (auto p : rear) include(p);
    int x0 = std::max(0, int(std::floor(lo.x - contactSlop)));
    int y0 = std::max(0, int(std::floor(lo.y - contactSlop)));
    int x1 = std::min(world.size.x-1, int(std::floor(hi.x + contactSlop)));
    int y1 = std::min(world.size.y-1, int(std::floor(hi.y + contactSlop)));
    for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
        if (terra::Empty(world.Get(x,y))) continue;
        bool frontHit = useFront && ConvexIntersectsCell(front.data(), front.size(), x, y);
        bool rearHit = useRear && ConvexIntersectsCell(rear.data(), rear.size(), x, y);
        if (!frontHit && !rearHit) continue;
        XYd point{};
        bool found = false;
        auto tryEdge = [&](XYd a, XYd b) {
            if (found) return true;
            XYd p;
            if (Touches(a,b,x,y,p)) { point = p; found = true; }
            return found;
        };
        if (frontHit) {
            tryEdge(damage.tip, damage.base.left);
            tryEdge(damage.tip, damage.base.right);
            tryEdge(damage.base.left, damage.base.right);
            tryEdge(damage.base.right, damage.base.left);
        }
        if (rearHit) {
            tryEdge(damage.base.left, shoulderL);
            tryEdge(damage.base.right, shoulderR);
            tryEdge(shoulderL, damage.base.left);
            tryEdge(shoulderR, damage.base.right);
            tryEdge(shoulderL, shoulderR);
            tryEdge(damage.base.right, damage.base.left);
        }
        if (!found) {
            XYd const* poly = frontHit ? front.data() : rear.data();
            size_t count = frontHit ? front.size() : rear.size();
            for (size_t i = 0; i < count; ++i) {
                auto p = poly[i];
                if (p.x >= x-contactSlop && p.x <= x+1+contactSlop
                    && p.y >= y-contactSlop && p.y <= y+1+contactSlop) {
                    point = p;
                    found = true;
                    break;
                }
            }
        }
        if (!found) point = {x+.5, y+.5};
        auto offset = point - XYd{x+.5, y+.5};
        bool onBoundary = std::abs(offset.x) >= .5-contactSlop*2
                       || std::abs(offset.y) >= .5-contactSlop*2;
        auto back = frontHit
            ? (damage.base.left + damage.base.right)*.5 - damage.tip
            : damage.tip - (damage.base.left + damage.base.right)*.5;
        XYd normal;
        if (onBoundary) {
            bool verticalFace = std::abs(offset.x) >= .5-contactSlop*2 &&
                (std::abs(offset.y) < .5-contactSlop*2 || offset.x*back.x >= offset.y*back.y);
            normal = verticalFace ? XYd{std::copysign(1., offset.x),0} : XYd{0,std::copysign(1.,offset.y)};
        } else {
            auto center = frontHit
                ? (damage.tip + damage.base.left + damage.base.right) * (1./3.)
                : (shoulderL + shoulderR + damage.base.left + damage.base.right) * .25;
            auto dir = center - point;
            double length = std::hypot(dir.x, dir.y);
            normal = length > 1e-12 ? dir * (1./length) : XYd{0,1};
        }
        contact(x,y,point,normal);
    }
}

// Direction along a single contacting blade, toward the tip. A head-on
// hit, face contact, collar rim or opposing contacts have no single edge
// to follow. Sliding along a blade only applies when a tile corner touches
// the middle of a cutting edge; sliding off the rim or along a face would
// break contact before the drill can cut it.
XYd ContactEdge(Universe const& world, Footprint const& shape) {
    auto tip = shape.back().left;
    auto [baseA, baseB] = shape[shape.size()-2];
    constexpr double eps = 4 * contactSlop;
    auto atCorner = [&](int x, int y, XYd point) {
        double ox = std::abs(point.x - (x + .5));
        double oy = std::abs(point.y - (y + .5));
        return ox >= .5 - eps && oy >= .5 - eps;
    };
    XYd edge{};
    bool blocked = false;
    PhysicalDrillContacts(world, shape, [&](int x, int y, XYd point, XYd) {
        bool atBase = std::hypot(point.x-baseA.x,point.y-baseA.y) < 1e-3
                   || std::hypot(point.x-baseB.x,point.y-baseB.y) < 1e-3;
        if (point == tip || atBase || !atCorner(x,y,point) || !edge.IsZeroSimple()) blocked = true;
        edge = tip - point;
    });
    return blocked ? XYd{} : edge;
}

XYd BladeSlide(Universe const& world, Footprint const& shape, XYd remaining) {
    auto edge = ContactEdge(world, shape);
    if (edge.IsZeroSimple()) return {};
    double along = remaining.x*edge.x + remaining.y*edge.y;
    return edge * (std::max(0., along) / (edge.x*edge.x + edge.y*edge.y));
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
    scale = 1.;
    forwardSpeed = 0;
    revealedRadius = -1.;
    ghosting = false;
    escapingTerrain = false;
    wingVelocity = {};
    exhaust = {};
    drilling = false;
    rebound = {};
    previous = {position, heading};
    drillFrame = frameAdvance = 0;
    spinTicks = hitPhase = sparkPhase = slideTicks = 0;
    sparkSeed = 0x6d2b79f5u;
    sparks.clear();
    sparkDraws.clear();
    contactDraws.clear();
    contacts.clear();
    movedThisTick = false;
    PrepareRotation(0);
}

namespace {

bool FindNearestEmptyCell(Universe const& world, double entryX, double entryY, double maxDistance,
                          int& outX, int& outY) {
    int minX = std::max(0, int(std::floor(entryX - maxDistance)));
    int maxX = std::min(world.size.x - 1, int(std::floor(entryX + maxDistance)));
    int minY = std::max(0, int(std::floor(entryY - maxDistance)));
    int maxY = std::min(world.size.y - 1, int(std::floor(entryY + maxDistance)));
    double limit2 = maxDistance * maxDistance;
    double best2 = limit2 + 1.;
    bool found = false;
    int bestX = 0, bestY = 0;
    for (int y = minY; y <= maxY; ++y) {
        double dy = (y + .5) - entryY;
        for (int x = minX; x <= maxX; ++x) {
            double dx = (x + .5) - entryX;
            double d2 = dx * dx + dy * dy;
            if (d2 > limit2 || (found && d2 >= best2)) continue;
            if (!terra::Empty(world.Get(x, y))) continue;
            found = true;
            best2 = d2;
            bestX = x;
            bestY = y;
        }
    }
    if (!found) return false;
    outX = bestX;
    outY = bestY;
    return true;
}

} // namespace

void Ship::Spawn(Universe& world, std::optional<Pose> pose) {
    Reset();
    int cx = world.size.x / 2, cy = world.size.y / 2;
    bool digLaunch{};
    if (pose) {
        scale = std::clamp(pose->scale, minScale, maxScale);
        position = pose->position;
        heading = std::remainder(pose->heading, 2*pi);
    } else {
        position = {cx + 2. - tipReach, double(cy)};
        int cellX{}, cellY{};
        if (world.IsRoom()) {
            // Center the hull in the room's cleared launch area.
            position = {cx - (tipReach - sternReach) * .5, double(cy)};
            digLaunch = true;
        } else if (FindNearestEmptyCell(world, position.x, position.y, spawnSearchRadius, cellX, cellY)) {
            position = {cellX + .5, cellY + .5};
        } else {
            digLaunch = true;
        }
    }
    previous = {position, heading};
    revealedRadius = VisionRadius();
    revealedX = position.x;
    revealedY = position.y;
    world.RevealCircle(position.x, position.y, revealedRadius);
    if (pose) {
        escapingTerrain = true;
        return;
    }
    // Rooms and worlds with no nearby gap leave pivot room and place the tip
    // flush against the right wall of the carved 4x4 launch area.
    if (digLaunch) world.ClearLaunchArea();
}

void Ship::SetScale(double value, Universe const& world) {
    if (!std::isfinite(value)) return;
    value = std::clamp(value, minScale, maxScale);
    if (value == scale) return;
    scale = value;
    rebound = {};
    wingVelocity = {};
    contacts.clear();
    hitPhase = sparkPhase = slideTicks = 0;
    auto hull = MakeFootprint(position, Direction(heading), scale);
    escapingTerrain = Blocked(world, hull, hull);
}

void Ship::ScaleByWheel(double steps, Universe const& world) {
    SetScale(scale * std::pow(1.25, steps), world);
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

Ship::Pose Ship::Interpolate(double fraction) const {
    return {previous.position + (position-previous.position)*fraction,
            previous.heading + std::remainder(heading-previous.heading, 2*pi)*fraction, scale};
}

Ship::Motion Ship::TurnAround(Universe const& world, xx::XYd delta, double error, bool ghost) const {
    if (ghost) return {.turn = std::copysign(maxTurn, error), .limit = 0};
    auto axis = Direction(heading);
    auto start = MakeFootprint(position,axis,scale);
    // Preview the whole swing, including the peaks of the tip's arc at
    // each axis crossing. Tick still sweeps the actual motion in detail.
    constexpr double stride = pi/12;
    auto blocked = [&](double arc, size_t firstStation = 0) {
        auto from = start;
        int sign = arc>0 ? 1 : -1;
        int index = int(std::floor(sign*heading/stride))+1;
        double end = sign*(heading+arc);
        for (;; ++index) {
            double angle = std::min(index*stride,end);
            auto to = MakeFootprint(position,Direction(sign*angle),scale);
            if (Blocked(world,from,to,firstStation)) return true;
            if (angle == end) return false;
            from = to;
        }
    };
    double turn = std::copysign(maxTurn,error);
    if (!blocked(error)) return {0,turn,0};

    // Ignore tiny gaps opened by a moving wing. Reversing into those gaps
    // pins the stern again before the drill has room to swing around.
    const double room = (Ship::tipReach - Ship::sternReach) * scale;
    auto clear = [&](XYd move) { return !Blocked(world,start,MakeFootprint(position+move,axis,scale)); };
    if (clear(axis*-room)) return {-1,0,reverseSpeed};

    // Only slide along a face if the first reverse step can move along it
    // and the slide takes us closer to the cursor.
    constexpr double step = SimulationClock::step;
    auto back = axis*(-.5*acceleration*step*step);
    if (CanSlide(back) && ((back.x*delta.x > 0 && clear({std::copysign(room,back.x),0})) ||
                           (back.y*delta.y > 0 && clear({0,std::copysign(room,back.y)})))) {
        double reverseTurn = error - std::copysign(pi,error);
        return {-1,std::clamp(reverseTurn,-maxTurn,maxTurn),reverseSpeed};
    }

    // For a near tie, prefer the side that avoids cutting while facing
    // away from the cursor. End both probes perpendicular to the target
    // so steering doesn't move the cutoff and flip the choice each tick.
    if (std::abs(error) > pi-stride) {
        double quarter = std::copysign(pi/2,error);
        constexpr size_t collar = std::size(profile)-2;
        if (blocked(error-quarter,collar) && !blocked(error-3*quarter,collar)) turn = -turn;
    }
    return {.turn=turn, .limit=0, .advanceIfBlocked=clear(axis*.1)};
}

Ship::Motion Ship::ResolveInput(Universe const& world, Input const& input, bool ghost, double speedCap) const {
    if (!input.target) {
        double turn = input.steering * maxTurn;
        auto drive = input.throttle > 0 ? Direction(heading+turn)*input.throttle : xx::XYd{};
        return {input.throttle, turn, speedCap, drive};
    }

    constexpr double tolerance = .02;
    auto target = *input.target;
    bool outsideX = target.x < 0 || target.x >= world.size.x;
    bool outsideY = target.y < 0 || target.y >= world.size.y;
    if (outsideX || outsideY) {
        // Leave enough clearance for the widest part of the drill to run
        // parallel to a wall, including at a corner.
        const double inset = profile[std::size(profile)-2].radius * CellsPerPixel() + tolerance;
        target.x = std::clamp(target.x,inset,world.size.x-inset);
        target.y = std::clamp(target.y,inset,world.size.y-inset);
    }
    auto delta = target - FollowPosition();
    // Aim a few cells ahead along the wall. This brings the drill onto
    // the outer row early, then follows it all the way to the cursor.
    auto along = [this](double tangent,double normal) {
        double reach = std::max(3*TipReach(),2*std::abs(normal));
        return std::clamp(tangent,-reach,reach);
    };
    if (outsideY && !outsideX) delta.x = along(delta.x,delta.y);
    if (outsideX && !outsideY) delta.y = along(delta.y,delta.x);
    // Once aligned, only travel the distance beyond the tip's radius.
    double distance = std::hypot(delta.x,delta.y);
    if (distance < tolerance) return {.limit = 0};
    double error = std::remainder(std::atan2(delta.y,delta.x) - heading, 2*pi);
    if (std::abs(error) > pi/2) return TurnAround(world,delta,error,ghost);
    double turn = std::clamp(error,-maxTurn,maxTurn);
    double gap = distance - TipReach();
    if (std::abs(gap) <= tolerance) return {0,turn,0};
    // Turn first for large changes of bearing. Cap speed by remaining
    // distance even when arriving at full speed or moving the mouse back.
    double alignment = std::max(0., 2.*std::cos(error)-1.);
    double limit = alignment * std::min(gap > 0 ? speedCap : 3., damping*std::abs(gap));
    double thrust = limit > 0 ? std::copysign(1.,gap) : 0.;
    return {thrust,turn,limit,delta*(std::max(0.,thrust)/distance)};
}

Ship::Impact Ship::Tick(Universe& world, Input const& input, bool drill, bool enabled, BrokenTiles* broken, bool ghost) {
    auto impact = Move(world,input,drill,enabled,broken,ghost);
    if (!world.explored.empty()) {
        double radius = VisionRadius();
        auto delta = position - XYd{revealedX, revealedY};
        double distance = std::hypot(delta.x, delta.y);
        // Fog blocks are 4 cells wide: revealing every tick at cruise speed
        // only rescans the same huge circle. Publish again after roughly one
        // cell of travel, when the sight radius changes, or on the first tick.
        if (revealedRadius != radius || distance >= 1.) {
            // Sample long ghost flights so the swept circle stays continuous.
            // The spacing keeps the chord sagitta well below one cell.
            double spacing = std::max(double(Universe::fogBlock), std::sqrt(2. * std::max(radius, 1.)));
            int steps = std::max(1, int(std::ceil(distance / spacing)));
            for (int i=1; i<steps; ++i) {
                auto p = XYd{revealedX, revealedY} + delta * (double(i)/steps);
                world.RevealCircle(p.x,p.y,radius);
            }
            world.RevealCircle(position.x,position.y,radius);
            revealedX = position.x;
            revealedY = position.y;
            revealedRadius = radius;
        }
    }
    return impact;
}

Ship::Impact Ship::Move(Universe& world, Input const& input, bool drill, bool enabled, BrokenTiles* broken, bool ghost) {
    constexpr double step = SimulationClock::step;
    constexpr int hz = SimulationClock::hz;
    static const double decay = std::exp(-damping * step);
    Impact impact;
    previous = {position, heading};
    movedThisTick = false;
    TickRotation();
    TickSparks();
    if (!enabled) {
        forwardSpeed = 0;
        wingVelocity = {};
        drill = false;
    }
    exhaust.power = 0;

    // Space (ghost mode): ignore terrain collisions and multiply the speed cap
    // and acceleration by 100. If Space is released while overlapping solid
    // terrain, keep flying without collisions at normal speed until the hull
    // is free, so the ship can never get stuck inside rock.
    ghosting = enabled && ghost;
    // Never infer ghost mode from a normal blade contact in a tight opening.
    if (ghosting) escapingTerrain = true;
    else if (escapingTerrain) {
        auto hull = MakeFootprint(position, Direction(heading), scale);
        escapingTerrain = Blocked(world, hull, hull);
    }
    double boost = ghosting ? ghostSpeedMultiplier : 1.;
    auto [throttle,turn,limit,drive,advanceIfBlocked] =
        enabled ? ResolveInput(world, input, escapingTerrain, speed * boost) : Motion{};
    if (escapingTerrain) {
        bool backing = throttle < 0 || (!throttle && forwardSpeed < 0);
        drilling = false;
        hitPhase = sparkPhase = slideTicks = 0;
        contacts.clear();
        rebound = {};
        wingVelocity = {};
        double sign = backing ? -1. : 1.;
        if (backing) limit = std::min(limit, reverseSpeed * boost);
        double desired = limit * std::abs(throttle);
        double accel = acceleration * boost;
        double before = std::clamp(sign * forwardSpeed, 0., limit);
        double after;
        if (before <= desired) {
            after = std::min(desired, before + accel * step);
        } else {
            constexpr double friction = 1.;
            after = desired + std::max(0., (before - desired + friction) * decay - friction);
        }
        forwardSpeed = sign * after;
        if (turn) heading = std::remainder(heading + turn, 2*pi);
        auto move = Direction(heading - turn*.5) * (sign * (before + after) * .5 * step);
        position += move;
        // Terrain is ignored, but the ship still stays inside the universe.
        position.x = std::clamp(position.x, 1., double(world.size.x) - 1.);
        position.y = std::clamp(position.y, 1., double(world.size.y) - 1.);
        movedThisTick = position != previous.position;
        if (!backing) exhaust.power = float(std::min(1., after / speed));
        return impact;
    }

    bool backing = throttle < 0 || (!throttle && forwardSpeed < 0);
    // Mouse-follow reverses to get out of tight spots without excavating them.
    bool reverseCut = throttle < 0 && !input.target;
    drilling = drill || reverseCut || (!backing && (throttle || turn || forwardSpeed));
    auto cuttingEdges = backing ? CuttingEdges::Rear : CuttingEdges::Cone;
    if (!drilling) {
        hitPhase = sparkPhase = slideTicks = 0;
        contacts.clear();
    }
    if (!drilling && !turn && !throttle && !forwardSpeed && !rebound.duration && wingVelocity.IsZeroSimple()) return impact;

    int rate = std::clamp(int(tuning.drill.hitsPerSecond), 0, hz);
    auto damage = uint16_t(std::clamp(int(tuning.drill.damage), 1, 65535));
    auto shape = MakeFootprint(position, Direction(heading), scale);
    auto strike = [&](int x, int y, xx::XYd point, xx::XYd normal) {
        impact.hit = true;
        if (!world.Damage(x,y,damage,broken)) return false;
        impact.destroyed = true;
        SpawnSpark(point,normal,true);
        return true;
    };
    // Only an advancing cutting edge gets an immediate first strike. A
    // harder tile already being drilled still owes its final timed hit.
    auto advancing = [&] { return rate && (backing ? reverseCut : throttle > 0 || forwardSpeed > 0); };
    auto shatter = [&](int x, int y, xx::XYd point, xx::XYd normal) {
        if (world.GetHealth(x,y) > damage) return false;
        if (Universe::MaxHealth(world.Get(x,y)) > damage &&
            std::any_of(contacts.begin(),contacts.end(),[&](auto const& c) { return c.x==x && c.y==y; })) return false;
        return strike(x,y,point,normal);
    };
    // Each trial sweeps the complete hull from the last valid pose. Stop
    // within contactSlop, even when a fast step would pass through a corner.
    auto sweep = [&](xx::XYd move, double turn) {
        if (move.IsZeroSimple() && !turn) return 1.;
        auto pose = [&](double t) { return MakeFootprint(position + move*t, Direction(heading + turn*t), scale); };
        // For a turn, the convex hull of the two poses can span empty
        // space between the old tip and the new collar. Refine suspect
        // intervals in travel order. Only rotations need to retry beyond
        // a blocked interval; translation sweeps are exact.
        double extent = std::abs(move.x) + std::abs(move.y) + TipReach()*std::abs(turn);
        double fraction = 0, hi = 1;
        while (fraction < 1.) {
            auto next = pose(hi);
            if (Blocked(world, shape, next)) {
                if ((hi-fraction)*extent > contactSlop*.5) {
                    hi = (hi+fraction)*.5;
                    continue;
                }
                if (!turn || Blocked(world, next, next)) {
                    // Only cut from the last valid pose, never from a probe.
                    // Re-sweep the unspent movement against the remaining hull contacts.
                    if (!advancing()) break;
                    bool opened = false;
                    DamageDrillContacts(world,shape,[&](int x, int y, xx::XYd point, xx::XYd normal) {
                        opened |= shatter(x,y,point,normal);
                    },cuttingEdges);
                    if (!opened) break;
                    hi = 1.;
                    continue;
                }
            }
            shape = next;
            double stride = hi-fraction;
            fraction = hi;
            hi = std::min(1., fraction + (turn ? 2*stride : stride));
        }
        position += move*fraction;
        heading = std::remainder(heading + turn*fraction, 2*pi);
        return fraction;
    };
    // While scraping, steer along the available face even if the drill has
    // blocked rotation. The other axis is still swept against the whole hull.
    auto scrape = [&](xx::XYd normal) {
        forwardSpeed = 0;
        auto tangent = xx::XYd{normal.x ? 0. : drive.x, normal.y ? 0. : drive.y};
        double travel = sweep(tangent * (scrapeSpeed * step), 0);
        exhaust.power = float((std::abs(tangent.x)+std::abs(tangent.y)) * scrapeSpeed * travel / speed);
    };
    if (!wingVelocity.IsZeroSimple()) {
        static const double drag = std::exp(-wingDrag * step);
        wingVelocity *= drag;
        if (std::abs(wingVelocity.x)+std::abs(wingVelocity.y) < .01) wingVelocity = {};
    }
    bool oblique = std::abs(drive.x) > 1e-6 && std::abs(drive.y) > 1e-6;
    if (backing) rebound = {}; // reverse immediately from the current gap
    if (rebound.duration) {
        auto n = rebound.normal;
        bool pressing = oblique && drive.x*n.x + drive.y*n.y < 0;
        // A short out-and-back arc, finished before the next possible hit.
        // Use the actual swept distance in case the stern also touches rock.
        double t = pressing ? double(++rebound.elapsed)/rebound.duration : 1.;
        auto delta = n * (4*t*(1-t)*ReboundHeight()) - rebound.offset;
        rebound.offset += delta * sweep(delta, 0);
        if (t < 1.) {
            scrape(n);
            movedThisTick = position != previous.position;
            hitPhase += rate;
            return impact; // preserve cadence and bars, no damage across the gap
        }
        rebound = {};
    }
    xx::XYd pressure{};
    // Move the hull and rotate it together: applying the sideways
    // momentum first can pin the drill before the wing reaches the wall.
    double left = 1. - sweep(wingVelocity*step, turn);
    // The contact can switch from one end of the wing to the other
    // within this tick. Spend only the time not already swept.
    for (int i = 0; i < 2 && left > 0 && turn; ++i) {
        auto reaction = WingReaction(world, shape, position, wingVelocity, turn*hz);
        if (reaction.IsZeroSimple()) break;
        wingVelocity += reaction * (1. + wingRestitution);
        left *= 1. - sweep(wingVelocity*(left*step), turn*left);
    }
    // The steering motor has plenty of torque: when the drill tip or hull
    // (not the wings) stops a manual turn, turn the blocked rotation into a
    // backward recoil along the hull axis and retry. The ship is shoved off
    // the rock and finishes the turn instead of stalling in place.
    if (left > 0 && turn && !backing && !input.target) {
        auto axis = Direction(heading);
        double arc = TipReach() * std::abs(turn*left);
        // Scale the reaction with the hull, then try progressively longer
        // combined back-off + rotation steps. Larger ships need a longer
        // recoil for the same angular torque to clear the contact.
        double maxBack = reverseSpeed * scale * step;
        bool recoiled = false;
        for (int i = 0; i < 4 && left > 0; ++i) {
            double back = std::min(arc * (1.5 + .75*i), maxBack);
            double spent = sweep(axis * -back, turn*left);
            recoiled |= spent > 0;
            left *= 1. - spent;
        }
        if (left > 0) {
            // Shallow contact can need more backward room than one steering
            // step can rotate through. The torque still pushes the hull
            // straight back this tick, so the next tick can finish the turn.
            double moved = sweep(axis * -maxBack, 0);
            recoiled |= moved > 0;
            if (moved > 0) left *= 1. - sweep(0, turn*left);
        }
        if (recoiled) {
            // Torque wins over the engine this tick: cancel forward thrust so
            // A+W backs off and turns just like A alone instead of driving
            // straight back into the rock.
            forwardSpeed = 0;
            throttle = 0;
        }
    }
    if (left > 0) wingVelocity = {}; // opposed by another obstacle
    turn *= 1.-left;
    // Give the wings a chance to turn the hull first. Stop nudging as soon
    // as the full steering step succeeds, even if the turn is not finished.
    if (advanceIfBlocked && left > 0 && !backing) {
        throttle = 1;
        limit = scrapeSpeed;
    }
    if (oblique) {
        PhysicalDrillContacts(world, shape, [&](int x, int y, xx::XYd point, xx::XYd n) {
            if (advancing() && shatter(x,y,point,n)) return; // skip scraping soft walls
            if (point != shape.back().left) return; // blade contacts follow the cone below
            if (drive.x*n.x < 0) pressure.x = n.x;
            if (drive.y*n.y < 0) pressure.y = n.y;
        });
    }
    // A fast glancing impact carries momentum briefly. With sustained input
    // let drag take over so sliding cannot accelerate to cruise speed.
    bool pressing = !pressure.IsZeroSimple();
    constexpr int glideTicks = hz / 6;
    if (!pressing || forwardSpeed <= scrapeSpeed) slideTicks = 0;
    else if (slideTicks < glideTicks) ++slideTicks;
    bool scraping = pressing && forwardSpeed <= scrapeSpeed;
    if (scraping) {
        scrape(pressure);
    } else if (throttle || forwardSpeed) {
        // Travel along the turning arc. Cancel opposing thrust on a change
        // of direction; apply the same acceleration and drag in either gear.
        double sign = backing ? -1. : 1.;
        if (backing) limit = std::min(limit,reverseSpeed);
        double desired = limit * std::abs(throttle);
        if (slideTicks) desired = slideTicks < glideTicks ? std::min(desired, forwardSpeed) : 0.;
        double before = std::clamp(sign * forwardSpeed, 0., limit);
        double after;
        if (before <= desired) {
            after = std::min(desired, before + acceleration * step);
        } else {
            // Exponential drag plus a small constant resistance gives a
            // finite stop instead of creeping indefinitely at low speed.
            constexpr double friction = 1.;
            after = desired + std::max(0., (before - desired + friction) * decay - friction);
        }
        forwardSpeed = sign * after;
        auto move = Direction(heading - turn*.5) * (sign * (before + after) * .5 * step);
        auto fraction = sweep(move, 0);
        double travelSpeed = after;
        if (fraction < 1.) {
            // Keep tangential travel along a wall. A head-on hit consumes
            // momentum, so drilling through never launches the ship.
            auto remaining = move * (1.-fraction);
            // Don't let the axis slide pull the shoulder off the ledge before
            // its first timed hit. Hull-only contacts can still slide away.
            bool rearBlocked = false;
            if (reverseCut) PhysicalDrillContacts(world,shape,[&](int,int,xx::XYd,xx::XYd normal) {
                rearBlocked |= remaining.x*normal.x + remaining.y*normal.y < 0;
            },CuttingEdges::Rear);
            auto slide = backing ? xx::XYd{} : BladeSlide(world, shape, remaining);
            bool onBlade = !slide.IsZeroSimple();
            if (onBlade) {
                double travel = sweep(slide, 0);
                slide *= travel;
            } else if (!rearBlocked && CanSlide(move)) {
                slide.x = remaining.x * sweep({remaining.x,0}, 0);
                slide.y = remaining.y * sweep({0,remaining.y}, 0);
            }
            double distance = std::hypot(slide.x, slide.y);
            if (distance < contactSlop) forwardSpeed = travelSpeed = 0;
            else travelSpeed *= distance / std::hypot(remaining.x, remaining.y);
            if (onBlade) forwardSpeed = travelSpeed;
            impact.speedLost = after - travelSpeed;
        }
        if (!backing) exhaust.power = float(travelSpeed / speed);
    }
    movedThisTick = position != previous.position;
    if (!drilling) return impact;

    // Keep last tick's contacts until the final pose has been checked: a
    // step can end exactly flush without ever failing a collision probe.
    auto previousCount = contacts.size();
    // Integer phases preserve the cadence even for rates that don't divide 120.
    hitPhase += rate;
    sparkPhase += 30;
    bool hit = hitPhase >= hz, emit = sparkPhase >= hz;
    DamageDrillContacts(world, shape, [&](int x, int y, xx::XYd point, xx::XYd normal) {
        if (hit ? strike(x,y,point,normal) : advancing() && shatter(x,y,point,normal)) return;
        contacts.push_back({x,y,point});
        if (emit) SpawnSpark(point,normal,false);
    },drill ? CuttingEdges::Both : cuttingEdges);
    contacts.erase(contacts.begin(),contacts.begin()+previousCount);
    if (backing && !drill) drilling = !contacts.empty();
    if (contacts.empty()) hitPhase = sparkPhase = 0;
    else {
        if (hit) hitPhase -= hz;
        if (emit) sparkPhase -= hz;
        if (hit && scraping) {
            rebound.normal = pressure / std::hypot(pressure.x,pressure.y);
            rebound.duration = std::min(8, hz/rate - 1);
        }
    }
    return impact;
}

void Ship::PrepareDraw(Universe const& world, xx::Camera const& camera, Pose pose, double fraction) {
    PrepareRotation(fraction);
    drawCenter = camera.ToScreenPos(pose.position * Universe::tile);
    drawAngle = float(pose.heading);
    drawScale = std::max(22.f, float(Ship::lengthInCells * pose.scale) * Universe::tile * camera.scale) / shipLength;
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
            if (terra::Empty(world.Get(x,y))) continue; // removed by the brush after the collision tick
            contactDraws.push_back({camera.ToScreenPos(point * Universe::tile), pixels*.39f});
        }
    }

    debugLines.clear();
    debugBoxes.clear();
    debugMarkers.clear();
    if (showCollisionBoxes) {
        auto shape = MakeFootprint(pose.position, Direction(pose.heading), pose.scale);
        const xx::RGBA8 sectionColor{78,180,235,190};
        const xx::RGBA8 hullColor{95,255,155,225};
        const xx::RGBA8 wingColor{255,228,82,245};
        const xx::RGBA8 coneColor{255,170,70,235};
        const xx::RGBA8 cutColor{255,70,70,255};
        const xx::RGBA8 rearColor{255,95,235,255};
        const xx::RGBA8 damageColor{255,180,95,205};
        const xx::RGBA8 damageRearColor{255,150,235,170};
        auto toScreen = [&](XYd p) { return camera.ToScreenPos(p * Universe::tile); };
        auto addLine = [&](XYd a, XYd b, float thickness, xx::RGBA8 color) {
            auto sa = toScreen(a);
            auto sb = toScreen(b);
            if (std::hypot(sb.x-sa.x, sb.y-sa.y) < .25f) return;
            debugLines.push_back({sa, sb, thickness, color});
        };
        auto addMarker = [&](XYd p, float size, xx::RGBA8 color) {
            debugMarkers.push_back({toScreen(p), size, color});
        };
        auto addCellBox = [&](int x, int y, xx::RGBA8 fill, xx::RGBA8 border) {
            if (x < 0 || y < 0 || x >= world.size.x || y >= world.size.y) return;
            auto center = camera.ToScreenPos(xx::XYd{x+.5, y+.5} * Universe::tile);
            debugBoxes.push_back({center, {pixels, pixels}, fill, border});
        };
        // Cross-sections of the physical collision footprint. The red cone is
        // the 2% shrunk drill; body/wing stations stay at their original size.
        for (size_t i = 0; i < shape.size(); ++i) {
            bool wing = i == wingAft || i == wingFore;
            addLine(shape[i].left, shape[i].right, wing ? 1.8f : 1.2f,
                    i == shape.size()-1 ? coneColor : wing ? wingColor : sectionColor);
        }
        // Side rails: body, wing reaction edges, rear cutting rim and cone.
        for (size_t i = 1; i < shape.size(); ++i) {
            bool cone = i == shape.size()-1;
            bool rear = i == shape.size()-2;
            bool wing = i >= wingAft && i <= wingFore+1;
            auto color = cone ? cutColor : rear ? rearColor : wing ? wingColor : hullColor;
            float thickness = cone || rear ? 2.4f : wing ? 1.5f : 1.6f;
            addLine(shape[i-1].left, shape[i].left, thickness, color);
            addLine(shape[i-1].right, shape[i].right, thickness, color);
        }
        // Expanded 2% damage zone around the physical cone and rear rim.
        auto damage = MakeDamageDrill(shape);
        std::array<XYd,3> damageFront{damage.base.left, damage.tip, damage.base.right};
        auto [shoulderL, shoulderR] = shape[shape.size()-3];
        std::array<XYd,4> damageRear{shoulderL, shoulderR, damage.base.right, damage.base.left};
        for (size_t i = 0; i < damageFront.size(); ++i)
            addLine(damageFront[i], damageFront[(i+1)%damageFront.size()], 1.2f, damageColor);
        for (size_t i = 0; i < damageRear.size(); ++i)
            addLine(damageRear[i], damageRear[(i+1)%damageRear.size()], 1.f, damageRearColor);
        // Wing reaction points (corner probes use these four wing endpoints).
        addMarker(shape[wingAft].left, 5.5f, wingColor);
        addMarker(shape[wingAft].right, 5.5f, wingColor);
        addMarker(shape[wingFore].left, 5.5f, wingColor);
        addMarker(shape[wingFore].right, 5.5f, wingColor);
        addMarker(pose.position, 3.f, {235,248,255,235});
        // Solid tiles intersecting any convex section of the physical footprint.
        std::vector<uint64_t> solidCells;
        XYd lo{1e300,1e300}, hi{-1e300,-1e300};
        for (auto const& s : shape) for (auto p : {s.left, s.right}) {
            lo.x = std::min(lo.x,p.x); lo.y = std::min(lo.y,p.y);
            hi.x = std::max(hi.x,p.x); hi.y = std::max(hi.y,p.y);
        }
        int x0 = std::max(0, int(std::floor(lo.x))), y0 = std::max(0, int(std::floor(lo.y)));
        int x1 = std::min(world.size.x-1, int(std::floor(hi.x)));
        int y1 = std::min(world.size.y-1, int(std::floor(hi.y)));
        long long area = x1 >= x0 && y1 >= y0 ? (long long(x1-x0+1))*(y1-y0+1) : 0;
        if (area <= 4096) {
            int added = 0;
            for (int y = y0; y <= y1 && added < 256; ++y) for (int x = x0; x <= x1 && added < 256; ++x) {
                if (terra::Empty(world.Get(x,y))) continue;
                bool hit = false;
                for (size_t i = 1; i < shape.size() && !hit; ++i) {
                    std::array<XYd,4> quad{shape[i-1].left, shape[i-1].right,
                                           shape[i].right, shape[i].left};
                    hit = ConvexIntersectsCell(quad.data(), quad.size(), x, y);
                }
                if (!hit) continue;
                addCellBox(x, y, {255,64,64,28}, {255,92,92,225});
                solidCells.push_back((uint64_t(uint32_t(y)) << 32) | uint32_t(x));
                ++added;
            }
        }
        // Solid tiles only inside the expanded damage zone.
        auto addDamageCells = [&](XYd const* pts, size_t count) {
            XYd dlo = pts[0], dhi = pts[0];
            for (size_t i = 1; i < count; ++i) {
                dlo.x = std::min(dlo.x,pts[i].x); dlo.y = std::min(dlo.y,pts[i].y);
                dhi.x = std::max(dhi.x,pts[i].x); dhi.y = std::max(dhi.y,pts[i].y);
            }
            int dx0 = std::max(0, int(std::floor(dlo.x))), dy0 = std::max(0, int(std::floor(dlo.y)));
            int dx1 = std::min(world.size.x-1, int(std::floor(dhi.x)));
            int dy1 = std::min(world.size.y-1, int(std::floor(dhi.y)));
            long long cells = dx1 >= dx0 && dy1 >= dy0
                ? static_cast<long long>(dx1-dx0+1)*(dy1-dy0+1) : 0;
            if (cells > 4096) return;
            int added = 0;
            for (int y = dy0; y <= dy1 && added < 128; ++y) for (int x = dx0; x <= dx1 && added < 128; ++x) {
                if (terra::Empty(world.Get(x,y))) continue;
                if (!ConvexIntersectsCell(pts, count, x, y)) continue;
                uint64_t key = (uint64_t(uint32_t(y)) << 32) | uint32_t(x);
                if (std::find(solidCells.begin(), solidCells.end(), key) != solidCells.end()) continue;
                solidCells.push_back(key);
                addCellBox(x, y, {255,170,70,24}, {255,190,95,215});
                ++added;
            }
        };
        addDamageCells(damageFront.data(), damageFront.size());
        addDamageCells(damageRear.data(), damageRear.size());
        // Current drilling contacts: cell box plus exact contact point.
        for (auto const& c : contacts) {
            addCellBox(c.x, c.y, {255,190,75,32}, {255,205,90,240});
            addMarker(c.point, 6.f, {255,245,170,255});
        }
    }
    PrepareVisuals();
}

void Ship::PreparePreview(xx::XY center, xx::XY area, float power, double fraction) {
    PrepareRotation(fraction);
    // Frame the full plume so the ship stays still when changing preview speed.
    float left = nozzleOffset + 440 * tuning.exhaust.length;
    float right = frameWidth - pivot;
    drawScale = std::min(area.x / (left + right), area.y / std::max(frameHeight / atlasScale, 312 * tuning.exhaust.width));
    drawCenter = center.AddX((left - right) * drawScale * .5f);
    drawAngle = 0;
    exhaust.power = power;
    PrepareVisuals();
}

void Ship::PrepareVisuals() {
    if (drawScale <= atlasScale && exhaust.power <= 0) return;
    auto& game = *xx::GameBase::instance;
    auto clip = xx::XY{2, -2} / game.windowSize;
    float scalePx = drawScale / atlasScale;
    if (drawScale > atlasScale) {
        // Crossfade fixed ship-local grain frequencies so zooming never slides the texture.
        float octave = std::log2(scalePx);
        float band = std::floor(octave);
        detailParams = {clip, drawCenter, {float(drawFrame.x-inset), float(drawFrame.y-inset)},
                        {frameWidth,frameHeight}, {1.f/(columns*frameWidth), 1.f/(rows*frameHeight)},
                        scalePx, drawAngle, pivotX, outline, std::exp2(band), octave-band};
    }
    if (exhaust.power > 0) {
        xx::XY aft{-std::cos(drawAngle), -std::sin(drawAngle)};
        auto nozzle = drawCenter + aft * (nozzleOffset * drawScale);
        exhaust.nozzle = nozzle * clip + xx::XY{-1, 1};
        exhaust.tuning = tuning.exhaust;
        exhaust.along = aft * clip * (drawScale * (90 + 350 * exhaust.power) * tuning.exhaust.length);
        exhaust.across = xx::XY{-aft.y, aft.x} * clip * (drawScale * (65 + 91 * exhaust.power) * tuning.exhaust.width);
        exhaust.time = game.time;
    }
}

void Ship::Draw(xx::DX12Pipeline& detail, xx::Texture const& noise) const {
    if (!atlas) return;
    auto& game = *xx::GameBase::instance;
    if (drawScale > atlasScale) {
        game.ShaderEnd();
        detail.Bind();
        detail.SetConstants(0, &detailParams, sizeof(detailParams));
        xx::DXBindTexture(0, *atlas);
        xx::DXBindTexture(1, noise);
        detail.Draw(6);
        ++game.drawCall;
        game.drawVerts += 6;
    } else {
        game.Quad().DrawOutline(atlas.pointer, drawFrame, drawCenter,
            {pivotX, .5f}, drawScale / atlasScale, drawAngle, 1.f, xx::RGBA8_White, {5, 12, 26, 220}, outline);
    }
    auto& q = game.Quad();
    for (auto const& c : contactDraws)
        q.DrawGlow(c.point, c.glowRadius, {255,125,24,220}, 2.5f, 0.f, 2.5f);
    for (auto const& spark : sparkDraws) {
        q.DrawGlow(spark.position, spark.glowRadius, spark.glow, 3.f, 0.f, 1.8f);
        q.DrawRoundRect(spark.position, spark.size, 1, spark.color, 0, {}, {.5f, .5f}, spark.angle, 3.f);
    }
    for (auto const& box : debugBoxes)
        q.DrawRoundRect(box.center, box.size, 0.f, box.fill, 1.8f, box.border);
    for (auto const& line : debugLines) {
        auto d = line.b - line.a;
        float length = std::hypot(d.x, d.y);
        if (length < .1f) continue;
        float angle = std::atan2(d.y, d.x);
        auto center = (line.a + line.b) * .5f;
        q.DrawRoundRect(center, {length, line.thickness+2.f}, (line.thickness+2.f)*.5f,
                        {4,10,18,175}, 0, {}, {.5f,.5f}, angle);
        q.DrawRoundRect(center, {length, line.thickness}, line.thickness*.5f,
                        line.color, 0, {}, {.5f,.5f}, angle);
    }
    for (auto const& marker : debugMarkers)
        q.DrawRoundRect(marker.pos, {marker.size, marker.size}, marker.size*.5f, marker.color);
}

} // namespace terra_star
