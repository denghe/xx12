#pragma once
#include "volume.h"
#include "xx_fixed_clock.h"
#include <future>
#include <memory>
#include <string_view>

namespace cake {
struct Modeler;
enum class Mode { Shake, Scoop, Orbit };
enum class Phase { Idle, Aim, Press, Lift, Hold, Return };
enum class Cursor { Grab, Cross, Hand };

struct Pose {
    Vec p{2.435, .051, .535};
    double rot = -1.052, roll = .105, slant = .046;
    Transform transform() const { return {p, Rotation::Y(rot) * Rotation::X(roll) * Rotation::Z(slant)}; }
};
struct Camera {
    double az{}, el = .394, zoom = 1, ta{}, te = .394, tz = 1, aspect = 1, span = 4.97;
    Vec look, eye;
    Vec front() const { return {sin(az), 0, cos(az)}; }
    Vec right() const { return {cos(az), 0, -sin(az)}; }
    void update();
};
struct Action {
    double side{}, rot{}, startPressure{};
    Vec along, center, approach, into, dst, hand, follow, originBowl, dig, returnOrigin;
    Pose origin;
    std::optional<Hit> pending;
    std::future<std::optional<Cut>> geometry;
};

struct Simulation {
    static constexpr double updateInterval = xx::FixedClock<120>::step;

    explicit Simulation(Mesh const& spoonMesh);
    ~Simulation();
    Simulation(Simulation const&) = delete;
    Simulation& operator=(Simulation const&) = delete;
    bool load();
    // Accumulate render-frame time and run complete 120 Hz logic updates.
    bool tick(double dt);
    void resize(double w, double h);
    void setMode(Mode m);
    void reset();
    void dismiss();
    void space();
    void arrows(int x, int y);
    void magnify(double scale);
    void down(double x, double y, bool orbit);
    void move(double x, double y);
    void release(double x, double y, bool cancel = false);
    void leave();
    void cancel();
    void request(double seconds = .3);
    bool busy() const;
    bool dragging() const;
    Ray ray(double x, double y) const;
    std::optional<Hit> hit(double x, double y) const;
    bool onSpoon(double x, double y) const;

    std::shared_ptr<Mesh const> gel, bite;
    Camera camera;
    double width = 1, viewHeight = 1;
    Vec tray, press, push, pivot;
    double pressure{}, ripple{}, settle = 1, time{};
    std::array<Vec, 9> pos{};
    double compression{}, shear{}, warp{};
    Pose spoon;
    Transform morsel, garnish{garnishOrigin};
    Vec jiggle;
    double jiggleW{};
    bool fruitVisible = true, fruitOnBite = false, dirtyEnv = true;
    Mode mode = Mode::Shake;
    Phase phase = Phase::Idle;
    Cursor cursor = Cursor::Grab;
    std::wstring_view hint;

  private:
    enum class Drag { None, Shake, Orbit, Dig, DragSpoon, Carry, Dismiss };
    struct Pointer {
        Drag kind{};
        double x{}, y{}, lastAz{}, lastEl{};
        Vec initialHand;
        bool moved{};
    } pointer;
    std::unique_ptr<Modeler> model;
    std::future<Mesh> loading;
    std::shared_ptr<Mesh const> original;
    Mesh const& spoonMesh;
    std::array<Vec, 9> vel{};
    Vec dest, pv;
    double cVel{}, sVel{}, wVel{}, shakeTime{}, accumulator{}, settling{}, phaseTime{}, servo{}, dirtyFor{},
        viewChange{};
    xx::FixedClock<120> clock;
    bool held{};
    std::optional<Vec> hover;
    std::optional<Pose> aim;
    Action action;

    void help(std::wstring_view text = {});
    void knock(double x);
    void impulse(Vec axis, double strength);
    bool update();
    void physics(double dt);
    void applySway();
    Vec direction(double side) const;
    Pose aimAt(Hit t) const;
    Pose ready() const;
    void freeAim(double x, double y);
    void observe();
    void begin(Hit t, bool hold = false);
    void detach();
    void carry();
    void stepSpoon(double dt);
};
} // namespace cake
