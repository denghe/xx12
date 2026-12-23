#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace hit {
inline constexpr int updateHz = 120;
inline constexpr int movieHz = 30;
inline constexpr int movieSteps = updateHz / movieHz;

struct UpdateClock {
    double remainder{};
    int advance(double elapsed) {
        remainder += std::min(std::max(elapsed, 0.0), 1.0) * updateHz;
        int steps = int(remainder + 1e-9);
        remainder -= steps;
        return steps;
    }
};

struct Clip;
struct V;
using Args = std::initializer_list<V>;
using Function = V(*)(V, Args);

// SWF6 has dynamic properties, case-insensitive names and numeric undefined = 0.
struct V {
    enum Kind { Undefined, Number, String, Object, Method } kind = Undefined;
    double n{};
    Clip* obj{};
    Function fn{};
    std::string text;
    V() = default;
    V(double x) : kind(Number), n(x) {}
    V(int x) : V(double(x)) {}
    V(bool x) : V(double(x)) {}
    V(std::string s) : kind(String), text(std::move(s)) {}
    V(char const* s) : V(std::string(s)) {}
    V(Clip* p) : kind(p ? Object : Undefined), obj(p) {}
    V(Function f) : kind(Method), fn(f) {}
    std::string str() const;
    double num() const { return kind==String ? std::strtod(text.c_str(),nullptr) : n; }
    explicit operator bool() const;
    V operator-() const { return -num(); }
    V operator+(V const& r) const {
        if (kind==String || r.kind==String) return str()+r.str();
        return num()+r.num();
    }
    V operator-(V const& r) const { return num()-r.num(); }
    V operator*(V const& r) const { return num()*r.num(); }
    V operator/(V const& r) const { return num()/r.num(); }
    V operator%(V const& r) const { return std::fmod(num(),r.num()); }
    bool operator==(V const& r) const;
    auto operator<=>(V const& r) const { return num()<=>r.num(); }
};
inline V arg(Args args, size_t i) { return i<args.size() ? args.begin()[i] : V{}; }
extern V root, game;
V get(V const& receiver, std::string key);
void set(V const& receiver, std::string key, V value);
V call(V receiver, std::string_view method, Args args);
void action(int id, V self);

struct Matrix {
    double a=1,b=0,c=0,d=1,x=0,y=0;
    Matrix operator*(Matrix const& v) const {
        return {a*v.a+c*v.b,b*v.a+d*v.b,a*v.c+c*v.d,b*v.c+d*v.d,
                a*v.x+c*v.y+x,b*v.x+d*v.y+y};
    }
};
struct Color {
    float mult[4]{1,1,1,1}, add[4]{};
    Color operator*(Color const& other) const;
};
struct Box { double x=0,y=0,r=0,b=0; };
struct Placement {
    int id{}, serial{}, mask{}, ratio{}, enter{}, load{}, depth{};
    std::string name;
    Matrix m;
    Color color;
    bool states[4]{};
};
struct SoundEvent { int id{}, loops=1, end{}, volume=32768, right=-1; };
struct Frame {
    std::map<int,Placement> layers;
    std::vector<int> actions;
    std::vector<SoundEvent> sounds;
    int stream{};
};
struct Symbol {
    std::vector<Frame> frames;
    std::unordered_map<std::string,int> labels;
    std::vector<Placement> button;
    int press{},over{},out{};
    std::string field;
    Box bounds;
    int count() const { return int(frames.size())-1; }
};
struct Clip : Placement {
    Clip* parent{};
    std::map<int, Clip*> children;
    std::unordered_map<std::string,V> props;
    int frame{}, generation{}, soundId{};
    bool playing=true, removed{}, marked{}, changed{};
    double sx=1,sy=1,rotation{};
    int volume=100,pan=0;
    void matrix(Matrix const& mat);
    bool atLabel(std::string const& label) const;
    void seek(int number, bool play);
    void remove();
    void buttonState(int state);
};
struct Audio {
    virtual void start(Clip*,SoundEvent)=0;
    virtual void stop(Clip*)=0;
    virtual void adjust(Clip*)=0;
    virtual void stopAll()=0;
    virtual ~Audio()=default;
};
extern Audio* audio;
extern std::array<Symbol,2200> symbols;
extern bool keys[256];
extern bool lowQuality;
extern bool gamepadAttackBoost;
extern Clip* hover;
void init(std::filesystem::path const& assets, bool buildCpuMips = true);
void tick();
// One fixed 120 Hz simulation update. The SWF callbacks/timeline advance at
// their original 30 Hz cadence inside this function.
bool tick120();
void pointer(double x,double y,bool down);
struct ButtonTarget {
    Clip* clip{};
    Box bounds;
    double centerX{}, centerY{};
    int pressAction{};
};
void buttons(std::vector<ButtonTarget>& out);
void seed(unsigned value);
void loadArt(std::filesystem::path const& path, bool buildCpuMips = true);
void parallelFor(int count, std::function<void(int)> const& fn);
void render();
void render(float alpha);
void snapshot();
// The SWF stage is 640x480. Wide output keeps 480 logical rows and extends the
// viewport horizontally to 16:9, centered on the original stage.
inline constexpr int logicalWidth = 640;
inline constexpr int logicalHeight = 480;
inline constexpr int renderWidth = 3840;
inline constexpr int renderHeight = 2160;
inline constexpr double renderPixelsPerUnit = double(renderHeight) / logicalHeight;
inline constexpr double viewportMarginX = (double(renderWidth) / renderPixelsPerUnit - logicalWidth) * 0.5;
extern uint32_t pixels[renderHeight][renderWidth];
struct RenderState {
    Matrix matrix;
    Color color;
    int frame{}, generation{}, ratio{};
};
extern std::unordered_map<Clip*,RenderState> previousStates;
}
