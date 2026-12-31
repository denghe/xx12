#include "coast.h"
#include "random.h"
#include "ScreenVS.h"
#include "SwashPS.h"
#include <numbers>

namespace water {
using namespace std;
using namespace xx;

void Swash::setupSpray() {
    Random rng(1643);
    sites.reserve(launchWidth * res);
    for (auto const& rock : shores[0].rocks) {
        auto [p, s, yaw] = rock;
        float x = max(0.f, float(abs(p.x) - 2.54)), z = max(0.f, float(abs(p.z) - 2.26));
        float length = sqrt(x * x + z * z);
        if (length < 1.05 || p.y + s.y < -.30) continue;
        x = copysign(x, p.x) / length;
        z = copysign(z, p.z) / length;
        for (int j = 0; j < 36 && sites.size() < launchWidth * res / 4; j++) {
            float a = rng.range(-1.25f, 1.25f);
            float dx = x * cos(a) - z * sin(a), dz = x * sin(a) + z * cos(a);
            sites.emplace_back(p.x + dx * s.x, p.z + dz * s.z, 1.f, rng.unit());
        }
    }
    for (int i = int(sites.size()); i < launchWidth * res; i++) {
        double r = .84 + rng.range(.18f, 1.42f);
        double corner = 2.54 + r * numbers::pi * .5;
        double u = rng.range(0, float(corner + 2.26));
        V2 p{float(min(u, 2.54)), float(2.26 + r)};
        if (u > corner)
            p = {float(2.54 + r), float(2.26 - (u - corner))};
        else if (u > 2.54) {
            float a = float((u - 2.54) / r);
            p = {2.54f + sin(a) * float(r), 2.26f + cos(a) * float(r)};
        }
        sites.emplace_back((i & 1) ? -p.x : p.x, (i & 2) ? -p.y : p.y, 0.f, rng.unit());
    }
    launches.texture.Init(launchWidth, res, DXGI_FORMAT_R32G32B32A32_FLOAT);
    launches.texture.Upload(sites.data(), launchWidth * sizeof(V4));
    launches.SetParm(TextureFilter::Nearest);
}

void Swash::setup() {
    shores[0].build(false);
    shores[1].build(true);
    setupSpray();
    for (auto& b : buffers) {
        b.texture.Init(atlasWidth, res, DXGI_FORMAT_R8G8B8A8_UNORM, true);
        b.SetParm(TextureFilter::Linear);
        float clear[4]{};
        DX12ClearTarget(b.texture, clear);
    }
    using B = DX12Binding;
    solver.Init(shaderScreenVS, shaderSwashPS,
                {B::CBV(0, D3D12_SHADER_VISIBILITY_PIXEL), B::Texture(0), B::Texture(1), B::Texture(2),
                 B::Sampler(0), B::Sampler(1)});
}

void Swash::advance(double dt, bool stage, bool storm, float tide, V4 track, Texture const* fixture) {
    bool fresh = latest[stage] < 0;
    if (!fresh && dt <= 0) return;
    int read = fresh ? 2 * int(stage) : latest[stage], write = read ^ 1;
    double step = min(dt, .067);
    seconds += step * (storm ? 1.25 : 1.);
    struct Flow {
        float extent, tide, seconds, dt;
        uint32_t fresh, stage, storm, pad;
        V4 track;
    } flow{shores[stage].extent, tide, float(seconds), float(step), fresh, stage, storm, 0, track};
    static_assert(sizeof(Flow) == 48);
    DX12BindRenderTarget(buffers[write].texture);
    DX12SetBlend(opaque);
    DX12BindTexture(0, fixture ? *fixture : buffers[read]);
    DX12BindTexture(1, launches);
    DX12BindTexture(2, shores[stage].chart);
    solver.SetConstants(0, &flow, sizeof(flow));
    solver.Bind();
    solver.Draw(3);
    DX12BindBackBuffer();
    DX12SetBlend({});
    latest[stage] = write;
}

float Swash::heave() const {
    double t = seconds;
    double phase = fmod(.207 * t + .038 * sin(.26 - .56 * t) + .048 * sin(.79 * t + .04) + .25, 1.) - .25;
    double pulse = smoothstep(-.125, .018, phase) * (1. - smoothstep(.045, .56, phase));
    return float(-.016 + .061 * pulse + .004 * sin(3.2 * t));
}

void Coast::setup() {
    rise = tide == Tide::Low ? 0. : 1.;
    nightBlend = night ? 1. : 0.;
    swash.setup();
}

void Coast::advance(double dt) {
    if (previousInlet != inlet) {
        previousInlet = inlet;
        endWake();
        splashAge = 4.;
    }
    rise = approach(rise, tide == Tide::Low ? 0. : 1., dt * 2.5);
    level = inlet ? -.1 : lerp(-.24, storm() ? -.036 : -.115, rise);
    nightBlend = approach(nightBlend, night ? 1. : 0., dt * 1.75);
    V4 track = noTrack;
    if (lastWake.x != off.x || lastWake.y != off.y) {
        if ((wake.x != off.x || wake.y != off.y) && hypot(wake.x - lastWake.x, wake.y - lastWake.y) > .002)
            track = {lastWake.x, lastWake.y, wake.x, wake.y};
    }
    lastWake = wake;
    swash.advance(dt, inlet, storm(), float(level), track);
    splashAge += dt;
}
} // namespace water
