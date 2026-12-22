#include "simulation.h"
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

namespace cake {
using std::abs;
using std::max;
using std::min;

// Preserve Web Worker's FIFO ordering, including resets during an outstanding cut.
// Packaged tasks allow the UI to discard a future without waiting for its result.
struct Modeler {
    std::mutex mutex;
    std::condition_variable_any wake;
    std::deque<std::move_only_function<void(Volume&)>> queue;
    std::jthread thread{[this](std::stop_token stop) {
        Volume volume;
        for (;;) {
            std::unique_lock lock(mutex);
            wake.wait(lock, stop, [&] { return !queue.empty(); });
            if (stop.stop_requested()) return;
            auto job = std::move(queue.front());
            queue.pop_front();
            lock.unlock();
            job(volume);
        }
    }};

    template <class F> auto submit(F fn) {
        std::packaged_task task(std::move(fn));
        auto future = task.get_future();
        {
            std::lock_guard guard(mutex);
            queue.emplace_back(std::move(task));
        }
        wake.notify_one();
        return future;
    }
};

namespace {
bool completed(auto& job) {
    return job.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}
double blendAngle(double x, double y, double t) {
    return x + t * atan2(sin(y - x), cos(y - x));
}
} // namespace

Simulation::Simulation(Mesh const& mesh) : model(std::make_unique<Modeler>()), spoonMesh(mesh) {
    loading = model->submit([](Volume& v) { return v.initial(); });
    camera.update();
    help();
}
Simulation::~Simulation() = default;

bool Simulation::load() {
    if (original) return true;
    if (!completed(loading)) return false;
    original = gel = std::make_shared<Mesh>(loading.get());
    request(1.);
    return true;
}

void Camera::update() {
    double a = clamp((aspect - .65) / .85);
    look = {.036 + .041 * a, .635 - .115 * a, 0};
    span = max(4.97 + .47 * smooth((el - .57) / .62), 4.78 / aspect) / zoom;
    eye = look + (front() * cos(el) + up * sin(el)) * 11.8;
}

void Simulation::resize(double w, double h) {
    width = w;
    viewHeight = h;
    camera.aspect = w / h;
    camera.update();
    request();
}

void Simulation::impulse(Vec axis, double strength) {
    for (int k = 1; k <= 8; ++k)
        vel[k] += axis * (strength * (.32 + .68 * k / 8));
    cVel -= .46 * strength;
    sVel += .33 * strength;
    wVel -= .39 * strength;
    shakeTime = 2.84;
    ripple = max(ripple, min(1., strength * .68));
}

void Simulation::physics(double dt) {
    Vec pa = ((dest - tray) * 420 - pv * 30).limit(115);
    pv += pa * dt;
    tray += pv * dt;
    double energy = pa.length();
    std::array<Vec, 9> acc;
    for (int k = 1; k <= 8; ++k) {
        int t = min(8, k + 1);
        auto p = pos[k], v = vel[k];
        auto a = (pos[k - 1] + pos[t] - p * 2) * 6540;
        a += (vel[k - 1] + vel[t] - v * 2) * 38 - v * 4.4 - pa * .96;
        double len = p.length();
        if (len > .245) a += p * (-4900 * sq((len - .245) / .21));
        acc[k] = a;
    }
    for (int k = 1; k <= 8; ++k) {
        vel[k] = (vel[k] + acc[k] * dt).limit(10.2);
        pos[k] = (pos[k] + vel[k] * dt).limit(.445);
    }
    cVel += dt * (-compression * 505 - cVel * 6.7 - .24 * energy - pressure * 52);
    compression = clamp(compression + dt * cVel, -.082, .082);
    sVel += dt * (-shear * 384 - sVel * 6.6 - pa.x * .23);
    shear = clamp(shear + dt * sVel, -.064, .064);
    wVel += dt * (-warp * 530 - wVel * 7.8 + pa.z * .26);
    warp = clamp(warp + dt * wVel, -.064, .064);
    ripple = clamp(ripple * exp(-dt * 3) + dt * energy * .19);
}

void Simulation::applySway() {
    if (fruitOnBite) return;
    auto h = pos[8];
    garnish.p = garnishOrigin + h;
    garnish.p.y += height * compression - (garnishOrigin.dot(h) * .176 + h.dot(h) * .19);
    garnish.r = Rotation::X(-h.z * .177) * Rotation::Z(h.x * .177);
    Vec d = garnishOrigin - press;
    garnish.p += push * (pressure * exp(-d.dot(d) * 4.5));
}

bool Simulation::busy() const {
    return phase == Phase::Press || phase == Phase::Lift || phase == Phase::Return;
}
bool Simulation::dragging() const {
    return pointer.kind != Drag::None;
}
void Simulation::request(double seconds) {
    dirtyFor = max(dirtyFor, seconds);
}

void Simulation::help(std::wstring_view text) {
    if (!text.empty()) {
        hint = text;
        return;
    }
    switch (mode) {
    case Mode::Shake:
        hint = L"拖动瓷盘或轻点，让布丁晃一晃";
        break;
    case Mode::Scoop:
        hint = phase == Phase::Hold ? L"拖动银勺看切面，轻点布丁再挖一勺" : L"在布丁上按住，松开挖起一勺";
        break;
    case Mode::Orbit:
        hint = L"拖动旋转视角，滚轮或双指缩放";
        break;
    }
}

void Simulation::setMode(Mode m) {
    mode = m;
    cursor = m == Mode::Scoop ? Cursor::Cross : Cursor::Grab;
    if (m == Mode::Scoop && phase == Phase::Idle) {
        phase = Phase::Aim;
        aim.reset();
        servo = .95;
    }
    if (m != Mode::Scoop && phase == Phase::Aim) {
        phase = Phase::Idle;
        aim.reset();
        servo = .9;
    }
    if (m != Mode::Scoop && pointer.kind == Drag::DragSpoon) pointer = {};
    help();
    dirtyEnv = true;
    request(1.1);
}

Ray Simulation::ray(double x, double y) const {
    auto dir = (camera.look - camera.eye).unit();
    auto r = camera.right(), vertical = r.cross(dir);
    double scale = camera.span / viewHeight;
    return {camera.eye - tray,
            (dir * 11.8 + r * ((x - width * .5) * scale) + vertical * ((viewHeight * .5 - y) * scale)).unit()};
}

std::optional<Hit> Simulation::hit(double x, double y) const {
    return gel ? ray(x, y).intersect(*gel) : std::nullopt;
}

bool Simulation::onSpoon(double x, double y) const {
    Ray r = ray(x, y);
    return r.intersect(spoonMesh, spoon.transform()) || (bite && r.intersect(*bite, morsel));
}

Vec Simulation::direction(double side) const {
    return (camera.right() * (.829 * side) + camera.front() * .56).unit();
}
Pose Simulation::aimAt(Hit t) const {
    double side = t.p.dot(camera.right()) < -.56 ? -1 : 1;
    auto along = direction(side);
    auto p = t.p + along * .558;
    p.y = max(.114, t.p.y + .025 + .114 * t.n.y);
    return {p, -atan2(along.z, along.x), .105 * side, .247};
}
void Simulation::freeAim(double x, double y) {
    Ray r = ray(x, y);
    Vec f = camera.front(), d = direction(1);
    double t = (1.8 - camera.eye.dot(f)) / r.dir.dot(f);
    if (t < 0) return;
    Vec p = camera.eye + r.dir * t + camera.right() * .28;
    p.y = clamp(p.y, .20, 2.31);
    aim = Pose{p, -atan2(d.z, d.x), .105, .16};
}
Pose Simulation::ready() const {
    Vec d = direction(1);
    Vec p = camera.right() * min(1.91, 1.73 * max(.82, camera.aspect) / .9) + camera.front() * 1.11 + up * 1.43;
    return {p, -atan2(d.z, d.x), .143, .18};
}

void Simulation::begin(Hit t, bool hold) {
    if (busy()) return;
    if (phase == Phase::Hold) {
        phase = Phase::Return;
        phaseTime = 0;
        held = false;
        action.pending = t;
        action.returnOrigin = spoon.p;
        help(L"正在送出这一勺…");
        request(1);
        return;
    }
    setMode(Mode::Scoop);
    phase = Phase::Press;
    phaseTime = 0;
    held = hold;
    auto [p, n] = t;
    action = {};
    auto& a = action;
    a.side = p.dot(camera.right()) < -.56 ? -1 : 1;
    a.center = cutCenter(p);
    Vec along = a.along = direction(a.side);
    a.rot = -atan2(along.z, along.x);
    a.approach = p + along * .546 + n * .044;
    a.approach.y = max(.13, a.approach.y - .046);
    a.into = a.center + along * .064;
    a.into.y = max(.054, a.center.y - .486);
    double roomLeft = max(4.97 * camera.aspect, 4.78) * .433 / camera.zoom - .70;
    a.dst =
        camera.right() * (a.side * min({2.066, max(1.13, roomLeft), 1.311 + clamp(camera.aspect - .49) * .779}));
    a.dst += camera.front() * 1.14;
    a.dst.y = 1.464 + (1 - clamp((camera.aspect - .6) * 1.2)) * .58;
    if (roomLeft < 1.85) a.dst.y = max(a.dst.y, 1.78);
    a.origin = spoon;
    a.geometry = model->submit([p, along](Volume& v) { return v.carve(p, along); });
    press = p;
    pressure = 0;
    push = n * (-.62) - along * .31 - up * .65;
    help(hold ? L"松开银勺，挖起这一块" : L"银勺正在切入…");
    request(2.4);
}

void Simulation::detach() {
    auto& a = action;
    if (!completed(a.geometry)) {
        phaseTime = .695;
        return;
    }
    auto result = a.geometry.get();
    if (!result) {
        phase = Phase::Aim;
        pressure = 0;
        help(L"请在还没挖过的地方再试一次");
        aim.reset();
        servo = 1;
        return;
    }
    gel = std::make_shared<Mesh>(std::move(result->remaining));
    bite = std::make_shared<Mesh>(std::move(result->piece));
    pivot = bite->pivot();
    morsel = {};
    if (!fruitOnBite && fruitVisible && (a.center - garnishOrigin).length() < .49 && a.center.y > 1.11) {
        fruitOnBite = true;
        garnish.p = mix(garnishOrigin, a.center, .28);
        garnish.p.y = height + .003;
    }
    a.originBowl = spoon.p;
    a.dig = {pivot.x, max(.045, pivot.y - .016), pivot.z};
    a.startPressure = pressure;
    phase = Phase::Lift;
    phaseTime = 0;
    dirtyEnv = false;
    help(L"提起银勺…");
    impulse(a.along, -1.16);
}

void Simulation::carry() {
    double u = phase == Phase::Lift ? smooth(phaseTime / .20) : 1;
    morsel.r = Rotation::X(.036 * u) * Rotation::Z(action.side * -.061 * u);
    morsel.p = mix(pivot, spoon.p + up * .030, u) - morsel.r.apply(pivot);
}

void Simulation::dismiss() {
    if (phase != Phase::Hold) return;
    phase = Phase::Return;
    phaseTime = 0;
    action.pending.reset();
    action.returnOrigin = spoon.p;
    help();
    request(1.45);
}

void Simulation::stepSpoon(double dt) {
    auto& a = action;
    double t = phaseTime += dt;
    switch (phase) {
    case Phase::Idle:
    case Phase::Aim:
        if (servo > 0) {
            Pose target = phase == Phase::Idle ? Pose{} : aim.value_or(ready());
            double k = 1 - exp(-dt * (pointer.kind == Drag::DragSpoon ? 31 : 18));
            spoon = {mix(spoon.p, target.p, k), blendAngle(spoon.rot, target.rot, k),
                     mix(spoon.roll, target.roll, k), mix(spoon.slant, target.slant, k)};
            servo -= dt;
            if (servo <= 0) dirtyEnv = true;
        }
        break;
    case Phase::Press: {
        if (held && phaseTime > .53) phaseTime = .53;
        double u = smooth(phaseTime / .30), s = smooth((phaseTime - .27) / .44);
        Vec p = mix(a.origin.p, a.approach, u);
        p.y += min(1.65, (a.origin.p - a.approach).length() * .27) * sin(pi * u);
        p = mix(p, a.into, s) + a.along * (.056 * sin(pi * s));
        spoon = {p, blendAngle(a.origin.rot, a.rot, u), mix(a.origin.roll, a.side * (.23 - .15 * s), u),
                 mix(a.origin.slant, .257 - .213 * s, u)};
        pressure = .271 * smooth((phaseTime - .24) / .335) * (1 - .34 * smooth((phaseTime - .58) / .15));
        if (phaseTime >= .705) detach();
        break;
    }
    case Phase::Lift: {
        double u = smooth(t / .87), s = smooth(t / .17), l = smooth(t / .52);
        Vec p = mix(mix(a.originBowl, a.dig, s), a.dst, u);
        p.y += sin(pi * l) * (.284 + .06 * (1 - a.center.y)) + .068 * sin(tau * u);
        p += a.along * (sin(pi * u) * .10);
        spoon = {p, a.rot, a.side * (.055 + .025 * sin(pi * u)), .038 + .046 * u};
        pressure = a.startPressure * exp(-t * 8.1) * cos(19 * t);
        if ((t > .57 && t - dt <= .57) || (t > .79 && t - dt <= .79)) dirtyEnv = true;
        double w = .138 * sin(19 * t) * exp(-2.95 * t);
        jiggle = {w * a.side, w * .63, w * .34};
        jiggleW = w * .29;
        carry();
        if (t > .88) {
            phase = Phase::Hold;
            phaseTime = 0;
            pressure = 0;
            dirtyEnv = true;
            help();
        }
        break;
    }
    case Phase::Hold: {
        Vec delta = a.hand - a.follow;
        if (delta.dot(delta) > 1e-6) {
            a.follow = mix(a.follow, a.hand, 1 - exp(-dt * 20));
            spoon.p = a.dst + a.follow;
            Vec dx = a.hand - a.follow;
            jiggle = {clamp(-dx.x * .39, -.17, .17), clamp(-dx.y * .25, -.15, .15), clamp(-dx.z * .25, -.15, .15)};
            jiggleW = 0;
            carry();
        } else {
            jiggle = jiggle * exp(-dt * 12);
            jiggleW *= exp(-dt * 12);
        }
        break;
    }
    case Phase::Return: {
        spoon.p = a.returnOrigin + (camera.right() * (a.side * 5.4) + up * 1.38) * smooth(t / .38);
        carry();
        if (t >= .38) {
            bite.reset();
            if (fruitOnBite) {
                fruitVisible = false;
                fruitOnBite = false;
            }
            auto pending = a.pending;
            jiggle = {};
            jiggleW = 0;
            phase = mode == Mode::Scoop ? Phase::Aim : Phase::Idle;
            phaseTime = 0;
            spoon.p = ready().p + camera.right() * 3.2;
            aim.reset();
            servo = 1.2;
            dirtyEnv = true;
            help();
            if (pending) begin(*pending);
        }
        break;
    }
    }
}

void Simulation::reset() {
    if (!original) return;
    cancel();
    dest = pv = tray = {};
    pos = {};
    vel = {};
    shear = sVel = warp = wVel = cVel = compression = shakeTime = accumulator = 0;
    pressure = ripple = settling = 0;
    settle = 1;
    jiggle = {};
    jiggleW = 0;
    bite.reset();
    if (gel != original || phase == Phase::Press) model->submit([](Volume& v) { v.reset(); });
    gel = original;
    garnish = {garnishOrigin};
    fruitVisible = true;
    fruitOnBite = false;
    camera = {};
    resize(width, viewHeight);
    phase = Phase::Idle;
    action = {};
    aim.reset();
    servo = 0;
    setMode(Mode::Shake);
    spoon = {};
    applySway();
    dirtyEnv = true;
    request(.7);
}

void Simulation::knock(double x) {
    Vec v = camera.right() * (x > width * .5 ? -.83 : .83) - camera.front() * .49;
    pv += v * 3.62;
    impulse(v, -2.94);
    request(2.92);
}

void Simulation::space() {
    if (mode == Mode::Scoop) {
        auto t = hit(width * .55, viewHeight * .43);
        if (!t) t = hit(width * .47, viewHeight * .55);
        if (t) begin(*t);
    } else
        knock(0);
}
void Simulation::arrows(int x, int y) {
    camera.ta += x * .115;
    camera.te = clamp(camera.te + y * .087, .208, 1.19);
    viewChange = .65;
    request(.68);
}
void Simulation::magnify(double scale) {
    camera.tz = clamp(scale, .72, 1.78);
    viewChange = .55;
    request(.6);
}

void Simulation::down(double x, double y, bool orbit) {
    if (busy() || dragging()) return;
    Drag kind = Drag::Shake;
    if (orbit || mode == Mode::Orbit)
        kind = Drag::Orbit;
    else if (onSpoon(x, y) && !(phase == Phase::Aim && hit(x, y))) {
        setMode(Mode::Scoop);
        if (phase == Phase::Hold)
            kind = Drag::Carry;
        else {
            kind = Drag::DragSpoon;
            help(L"把银勺拖到布丁上，松开挖取");
        }
    } else if (mode == Mode::Scoop) {
        if (auto point = hit(x, y)) {
            begin(*point, true);
            kind = Drag::Dig;
        } else if (phase == Phase::Hold) {
            dismiss();
            kind = Drag::Dismiss;
        } else {
            kind = Drag::DragSpoon;
            freeAim(x, y);
            servo = .7;
        }
    }
    pointer = {kind, x, y, camera.ta, camera.te, action.hand};
    request(1);
    hover.reset();
}

void Simulation::move(double x, double y) {
    if (!dragging()) {
        if (!busy()) hover = Vec{x, y};
        return;
    }
    double dx = x - pointer.x, dy = y - pointer.y;
    double scale = max(4.97 / viewHeight, 4.78 / width) / camera.zoom;
    if (std::hypot(dx, dy) > 4) pointer.moved = true;
    switch (pointer.kind) {
    case Drag::Shake:
        dest = camera.right() * (.44 * tanh(dx * scale / .46)) +
               camera.front() * (.30 * tanh(1.17 * dy * scale / .33));
        shakeTime = 2.64;
        break;
    case Drag::Orbit:
        camera.ta = pointer.lastAz - dx * 5.15 / width;
        camera.te = clamp(pointer.lastEl + dy * 2.09 / viewHeight, .208, 1.19);
        viewChange = .5;
        break;
    case Drag::DragSpoon:
        hover = Vec{x, y};
        break;
    case Drag::Carry: {
        Vec hand = pointer.initialHand + camera.right() * (dx * scale * .82) - up * (dy * scale * .91);
        Vec at = action.dst + hand;
        double xx = clamp(at.dot(camera.right()), -2.85, 2.85);
        Vec p = camera.right() * xx + camera.front() * max(1.21, at.dot(camera.front()));
        p.y = clamp(at.y, abs(xx) < 1.80 ? 1.68 : .28, 2.37);
        action.hand = p - action.dst;
        break;
    }
    default:
        break;
    }
    request(.55);
}

void Simulation::release(double x, double y, bool cancelled) {
    switch (pointer.kind) {
    case Drag::Shake:
        dest = {};
        if (!pointer.moved && !cancelled)
            knock(x);
        else
            shakeTime = 2.72;
        break;
    case Drag::Dig:
        held = false;
        break;
    case Drag::DragSpoon:
        if (auto target = cancelled ? std::nullopt : hit(x, y))
            begin(*target);
        else {
            help();
            aim.reset();
            servo = .72;
        }
        break;
    case Drag::Carry:
        if (!pointer.moved && !cancelled) dismiss();
        dirtyEnv = true;
        break;
    default:
        break;
    }
    pointer = {};
    hover.reset();
    request(.88);
}
void Simulation::cancel() {
    if (dragging()) release(0, 0, true);
    hover.reset();
    held = false;
    dest = {};
}
void Simulation::leave() {
    hover.reset();
    if (!dragging() && phase == Phase::Aim) {
        aim.reset();
        servo = .8;
        request(.88);
    }
}

void Simulation::observe() {
    if (!hover) return;
    auto [x, y, z] = *hover;
    hover.reset();
    if (phase == Phase::Aim) {
        auto h = hit(x, y);
        bool drag = pointer.kind == Drag::DragSpoon;
        if (h)
            aim = aimAt(*h);
        else if (drag)
            freeAim(x, y);
        else
            aim.reset();
        servo = .61;
        request(.66);
        cursor = h ? Cursor::Cross : drag ? Cursor::Grab : Cursor::Hand;
    } else if (mode != Mode::Orbit)
        cursor = onSpoon(x, y) ? Cursor::Hand : mode == Mode::Scoop ? Cursor::Cross : Cursor::Grab;
}

bool Simulation::tick(double dt) {
    pendingTime += max(0., dt);
    bool changed = false;
    // Avoid losing a tick when frame deltas sum to a tick boundary with rounding error.
    while (pendingTime + 1e-12 >= updateInterval) {
        pendingTime -= updateInterval;
        changed |= update();
    }
    return changed;
}

bool Simulation::update() {
    constexpr double dt = updateInterval;
    time += dt;
    observe();
    if (dirtyFor <= 0 && shakeTime <= 0 && !busy() && servo <= 0 && viewChange <= 0 && settling >= 1) return false;
    if (settling < 1) {
        settling = min(1., settling + dt * (busy() ? 1.65 : .224));
        settle = pow(1 - settling, 2.1);
    }
    dirtyFor -= dt;
    viewChange -= dt;
    auto& c = camera;
    if (abs(c.az - c.ta) + abs(c.el - c.te) + abs(c.zoom - c.tz) > .00001) {
        double k = 1 - exp(-dt * 21);
        c.az = mix(c.az, c.ta, k);
        c.el = mix(c.el, c.te, k);
        c.zoom = mix(c.zoom, c.tz, k);
        c.update();
        if (phase == Phase::Aim) {
            servo = .52;
            aim.reset();
        }
    }
    if (phase != Phase::Idle || servo > 0) stepSpoon(dt);
    if (shakeTime > 0 || busy() || pointer.kind == Drag::Shake) {
        accumulator += dt;
        while (accumulator >= 1. / 240) {
            physics(1. / 240);
            accumulator -= 1. / 240;
        }
        applySway();
        shakeTime -= dt;
        if (shakeTime <= 0 && shakeTime + dt > 0) dirtyEnv = true;
    }
    return true;
}
} // namespace cake
