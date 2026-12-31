#include "coast.h"
#include <cstdio>
#include <fstream>
#include <set>
#include <string>
#include <stdexcept>

namespace water {
namespace {
using namespace std;
struct Pixel {
    uint8_t r{}, g{}, b{}, a{};
    double height() const { return r * (.64 / 255) - .48; }
    double change() const { return (a - 128) * .00032; }
};
static_assert(sizeof(Pixel) == 4);

struct Field {
    vector<Pixel> data = vector<Pixel>(atlasWidth * res);
    Pixel& at(int x, int y) { return data[y * atlasWidth + x]; }
    void read(xx::Texture const& texture) {
        auto d = texture.texture.GetDesc();
        if (d.Width != atlasWidth || d.Height != res) throw runtime_error("Unexpected flow layout");
        texture.texture.Read(data.data(), atlasWidth * sizeof(Pixel), 0, 0, atlasWidth, res);
    }
    void fill(int x0, int x1, Pixel p) {
        for (int y = 0; y < res; y++) fill_n(&at(x0, y), x1 - x0, p);
    }
};

struct Checks {
    bool ok = true;
    void check(bool value, char const* name) {
        if (!value) {
            fprintf(stderr, "FAIL %s\n", name);
            ok = false;
        }
    }
    void outlets() {
        vector<float> h = {0,   0, 0, 0,   0,   0,   .4f, .4f, .4f, 0, 0, .4f, 0,
                           .4f, 0, 0, .4f, .2f, .4f, 0,   0,   0,   0, 0, 0};
        check(Shore::spillLevels(h, 5)[12] == .2f, "lowest outlet");
        h[17] = 0;
        check(Shore::spillLevels(h, 5)[12] == 0, "open channel");
    }
    void pools(Swash& s) {
        s.advance(.05, false, false, .25f);
        s.advance(.05, false, false, -1);
        Field field;
        field.read(s.field(false));
        auto& shore = s.shores[0];
        auto& bed = shore.bed;
        double deepest = 0;
        int px = 0, py = 0;
        for (int x = 4; x < res - 4; x++)
            for (int y = 4; y < res - 4; y++) {
                double u = ((x + .5) / res - .5) * 12. / shore.extent + .5;
                double v = ((y + .5) / res - .5) * 12. / shore.extent + .5;
                if (min(u, v) < .03 || max(u, v) >= .97) continue;
                double a = u * grid - .5, b = v * grid - .5;
                int k = int(b) * grid + int(a);
                auto sample = [&](float V2::* axis) {
                    auto row = [&](int i) { return lerp(bed[i].*axis, bed[i + 1].*axis, a - int(a)); };
                    return lerp(row(k), row(k + grid), b - int(b));
                };
                double h = sample(&V2::x);
                if (sample(&V2::y) - h < .015 || h < -.28) continue;
                auto p = field.at(x, y);
                double depth = p.height() - h - p.change();
                if (depth > deepest) {
                    deepest = depth;
                    px = x;
                    py = y;
                }
            }
        check(deepest > .018 && deepest < .092, "pool capacity");
        auto initial = field.at(px, py).height();
        for (int frame = 0; frame < 24; frame++) s.advance(.05, false, false, -1);
        field.read(s.field(false));
        double drop = initial - field.at(px, py).height();
        printf("Retained %.8f drained %.8f\n", deepest, drop);
        check(drop > .012, "pool drainage");
    }
    void wake(Swash& s) {
        Field field;
        for (int f = 0; f < 33; f++) {
            s.advance(.05, false, false, -.115f, f ? noTrack : V4{0, -.13f, 0, 0});
            if (f && f != 32) continue;
            field.read(s.field(false));
            for (int i : {-9, 9}) {
                double foam = field.at(res / 2 + i, res / 2).b / 255.;
                check(f ? foam < .03 : foam > .13, f ? "wake fades" : "wake on both flanks");
            }
        }
    }
    void impacts(Swash& s) {
        int x = int(round(res * .145)), y = res / 2;
        Field src, dst;
        xx::Texture fixture;
        fixture.texture.Init(atlasWidth, res, DXGI_FORMAT_R8G8B8A8_UNORM);
        fixture.SetParm(xx::TextureFilter::Linear);
        auto step = [&](float tide = .1f) {
            fixture.texture.Upload(src.data.data(), atlasWidth * sizeof(Pixel));
            s.seconds = 1.95;
            s.advance(.05, false, false, tide, noTrack, &fixture);
            dst.read(s.field(false));
            return dst.at(2 * res + x, y);
        };
        src.fill(0, res, {229, 255, 0, 128});
        src.fill(2 * res, 3 * res, {128, 128, 0, 128});
        src.fill(res, 2 * res, {208, 128, 0, 0});
        auto quiet = step();
        check(quiet.b < .01 * 255 && quiet.r == 128, "parallel streams");
        bool empty = true;
        for (int i = 3 * res; i < atlasWidth; i++)
            for (int j = 0; j < res; j++)
                if (dst.at(i, j).a) empty = false;
        check(empty, "parallel streams create no spray");
        src.fill(res + x, 2 * res, {48, 128, 0, 0});
        auto hit = step();
        auto collision = dst;
        check(hit.b > .75 * 255 && hit.r > quiet.r + .01 * 255 && hit.g > quiet.g, "opposing flow");
        src.fill(res + x, 2 * res, {128, 208, 0, 0});
        auto cross = step();
        check(cross.b > .1 * 255 && cross.b < hit.b && cross.a > .58 * 255, "oblique shear");
        src.fill(res + x, 2 * res, {128, 48, 0, 0});
        check(step().a < .42 * 255, "reverse shear");
        src.fill(res, 2 * res, {128, 128, 0, 0});
        step();
        auto still = dst;
        for (int j = 0; j < res; j++) copy_n(&collision.at(2 * res, j), res, &src.at(2 * res, j));
        step();
        check(dst.at(x + res - 3, y).r < still.at(x + res - 3, y).r &&
                  dst.at(x + res + 3, y).r > still.at(x + res + 3, y).r,
              "impact pressure");
        double before = still.at(x, y).b / 255., after = dst.at(x, y).b / 255.;
        check(after > before + .15, "impact foam");
        step(-1);
        check(dst.at(x, y).b < .01 * 255, "dry sandbar");
        printf("Foam %.6f / %.6f / %.6f  Impact %.6f / %.6f / %.6f\n", before, after, dst.at(x, y).b / 255.,
               quiet.b / 255., cross.b / 255., hit.b / 255.);
    }
    bool spray(Field& field, Swash const& s) {
        bool rock = false, crest = false, land = false;
        for (int y = 0; y < res; y++)
            for (int x = 0; x < launchWidth; x++) {
                auto a = field.at(3 * res + x, y).a;
                if (a < .01 * 255) continue;
                if (a > .99 * 255)
                    land = true;
                else if (s.sites[y * launchWidth + x].z > .5)
                    rock = true;
                else
                    crest = true;
            }
        return rock && crest && land;
    }
    template <typename T> static void dump(filesystem::path path, vector<T> const& data) {
        ofstream stream(path, ios::binary);
        stream.write(reinterpret_cast<char const*>(data.data()), data.size() * sizeof(T));
        if (!stream) throw runtime_error("Trace write failed");
    }
    bool run(filesystem::path const& trace) {
        Coast c;
        c.tide = Tide::Low;
        c.setup();
        auto& s = c.swash;
        auto& beach = s.shores[0];
        outlets();
        check(beach.rocks.size() == 163 && s.shores[1].rocks.size() == 78, "rock counts");
        check(beach.rngState == 3634893650040348506ull, "Godot PCG state after beach grains");
        check(s.sites.size() == launchWidth * res && abs(s.sites[0].w - .10823093f) < 1e-6, "launch sites");
        ofstream steps;
        if (!trace.empty()) {
            filesystem::create_directories(trace);
            dump(trace / "chart0.bin", beach.bed);
            dump(trace / "chart1.bin", s.shores[1].bed);
            dump(trace / "sites.bin", s.sites);
            steps.open(trace / "steps.csv");
            steps.precision(14);
        }
        Field field;
        int samples = 0;
        double margin = 1, erosion = 0, drift = 0;
        for (int phase = 0; phase < 3; phase++) {
            c.tide = Tide(phase);
            double low = 1., high = -1.;
            bool damp = false, spraySeen = false;
            set<int> crests, returns;
            for (int f = 0; f < 104; f++) {
                c.advance(.065);
                bool sampling = f >= 8 && f % 3 == 0;
                bool snapshot = !trace.empty() && (f == 0 || f == 15 || f == 60 || f == 103);
                if (!trace.empty())
                    steps << phase << ',' << f << ',' << c.level << ',' << s.seconds << ',' << s.latest[0] << '\n';
                if (!snapshot && !sampling) continue;
                field.read(s.field(false));
                if (snapshot) dump(trace / ("f" + to_string(phase) + "_" + to_string(f) + ".bin"), field.data);
                if (!sampling) continue;
                for (int x = int(round(res * .13)); x < round(res * .194); x += 2)
                    for (int y = int(round(res * .34)); y < round(res * .66); y += 4) {
                        int k = y * res + x;
                        auto p = field.at(x + res, y);
                        double vx = (p.r - 128) * .012;
                        if (p.b > .23 * 255 && vx > .44)
                            crests.insert(k);
                        else if (crests.contains(k) && vx < -.23 && p.a > .15 * 255 && p.b < .05 * 255 &&
                                 field.at(x, y).b > .105 * 255)
                            returns.insert(k);
                    }
                spraySeen = spraySeen || spray(field, s);
                for (int x = 6; x < res - 6; x += 7)
                    for (int y = 6; y < res - 6; y += 11) {
                        double change = field.at(x, y).change();
                        erosion = min(erosion, change);
                        drift = max(drift, change);
                    }
                auto shore = field.at(int(round(res * .822)), int(round(res * .55)));
                low = min(low, shore.r / 255.);
                high = max(high, shore.r / 255.);
                damp = damp || (shore.g > .12 * 255 && shore.g < .95 * 255);
                for (int cell = 0; cell < 35; cell++) {
                    int x = cell % 7 - 3, row = cell / 7 - 2;
                    if (abs(x) == 3 && abs(row) == 2) continue;
                    double z = row * pitch;
                    auto p = field.at(int((x / 12. + .5) * res), int((z / 12. + .5) * res));
                    check(p.a == 128, "fixed sand");
                    double delta = p.height() - Shore::height(x, z, false);
                    bool wet = x == 0 && (row % 2 == 0 || phase != 0);
                    if (x == -1 && (phase == 2 || (phase == 1 && row == 1))) wet = true;
                    if ((delta > 0) != wet) {
                        fprintf(stderr, "FAIL waterline cell %d phase %d delta %f\n", cell, phase, delta);
                        return false;
                    }
                    margin = min(margin, abs(delta));
                    samples++;
                }
            }
            printf("Run-up %.8f damp %d rollers %zu backwash %zu spray %d\n", (high - low) * .64, damp,
                   crests.size(), returns.size(), spraySeen);
            check(crests.size() > 12, "breakers");
            check(returns.size() > 6, "backwash");
            check(spraySeen, "rock and open-crest spray with landings");
            check(high - low > .12, "swell");
            if (!phase) check(damp, "wet sand after ebb");
        }
        printf("Sand displacement %.8f to %.8f\n", erosion, drift);
        check(erosion < -.002 && drift > .002 && erosion > -.034 && drift < .03, "erosion and deposition");
        int last = s.latest[0];
        c.inlet = true;
        c.advance(.05);
        check(s.latest[0] == last && s.latest[1] >= 2, "independent inlet");
        check(!c.showSpray(), "sheltered inlet");
        field.read(s.field(true));
        double h = field.at(res / 2, res / 2).height();
        check(h > -.15 && h < -.02, "inlet surface");
        c.inlet = false;
        c.advance(.05);
        check(c.showSpray() && s.latest[0] == (last ^ 1), "restored beach");
        pools(s);
        wake(s);
        impacts(s);
        check(samples == 2976, "sample count");
        if (ok) printf("SWASH_OK %d points, minimum margin %.9f\n", samples, margin);
        return ok;
    }
};
} // namespace
bool testSwash(std::filesystem::path const& trace) {
    return Checks{}.run(trace);
}
} // namespace water
