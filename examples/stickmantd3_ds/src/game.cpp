#include "game.h"

#include "xx_frame.h"
#include "xx_shader_quad.h"
#include "xx_capture.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>

namespace st {

using namespace xx;

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr int kTickRate = 32;
constexpr float kTickDt = 1.f / kTickRate;

std::mt19937& Rng() {
    static std::mt19937 rng{ 0x571C3A11u };
    return rng;
}
float Rnd() { return std::uniform_real_distribution<float>(0.f, 1.f)(Rng()); }
int RandInt(int a, int b) { if (b <= a) return a; return std::uniform_int_distribution<int>(a, b - 1)(Rng()); }
float RandF(float a, float b) { return a + (b - a) * Rnd(); }

inline float Clamp(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
// Original SWF enemy order is sword,gunner,jeep,term,jet,apache,tank,mech,plane,truck;
// loops using `j < enemynum - 3` cover the first seven types.
inline bool InF7(int t) {
    return t == ET_SWORD || t == ET_GUNNER || t == ET_JEEP || t == ET_TERM
        || t == ET_TANK || t == ET_JET || t == ET_APACHE;
}
inline float Dist(float x1, float y1, float x2, float y2) { return std::sqrt((x1 - x2) * (x1 - x2) + (y1 - y2) * (y1 - y2)); }

const XY kSlotPos[7] = {
    { 494.95f, 252.60f }, { 519.95f, 293.10f }, { 545.45f, 338.10f }, { 483.45f, 234.10f },
    { 506.70f, 272.35f }, { 532.45f, 315.10f }, { 559.95f, 362.60f }
};
const float kSlotScale[7] = { 0.80f, 0.90f, 1.00f, 0.75f, 0.85f, 0.95f, 1.05f };

struct TowerStatic {
    int frame; const char* key; const char* title; int cost;
    const char* upName[3]; int upKey[3]; float upInc[3]; float upCost[3];
    float init[4]; float maxv[4]; const char* info;
};
// tower indices in slot frame numbering: 0 blank, 1 missile, 2 fan, 3 tesla, 4 quake, 5 laser, 6 flamefag, 7 shield, 8 zombie
const TowerStatic kTower[8] = {
    { 0, "blank", "Empty", 0, {"","",""}, {0,0,0}, {0.f,0.f,0.f}, {0,0,0}, {0.f,0.f,0.f,0.f}, {0.f,0.f,0.f,0.f}, "" },
    { 1, "missile", "Missile Turret", 6000, {"Missiles","Damage","Fire Rate"}, {GK_SHOTS,GK_DMG,GK_WAIT}, {1.f,0.2f,10.f}, {3000,2000,1600},
      { 3.f, 0.8f, 50.f, 40.f }, { 7.f, 2.f, 50.f, 140.f }, "Fires heat seeking missiles that damage\nall units within it's blast radius." },
    { 2, "fan", "Fan Tower", 2000, {"Slow","Range",""}, {GK_SPREAD,GK_RAD,0}, {0.01f,5.f,0.f}, {700,1000,0},
      { 0.04f, 100.f, 2.f, 0.f }, { 0.08f, 130.f, 8.f, 0.f }, "This giant fan has a slowing effect that\nwill stop those puny swordsmen right in\ntheir tracks.  LOL!" },
    { 3, "tesla", "Tesla Tower", 4000, {"Damage","Range","Fire Rate"}, {GK_DMG,GK_RAD,GK_WAIT}, {2.f,10.f,5.f}, {2000,2000,2000},
      { 2.f, 90.f, 60.f, 0.f }, { 10.f, 170.f, 90.f, 0.f }, "Zaps the closest enemy with lightning." },
    { 4, "quake", "Quake Box", 2000, {"Fire Rate","",""}, {GK_WAIT,0,0}, {20.f,0.f,0.f}, {500,0,0},
      { 0.f, 0.f, 0.f, 0.f }, { 140.f, 0.f, 0.f, 0.f }, "This beastbox initiates minor tremors\ncausing foot soldiers to fall over and\narmored units to take damage." },
    { 5, "laser", "Laser Tower", 8000, {"Damage","Fire Rate",""}, {GK_DMG,GK_WAIT,0}, {5.f,10.f,0.f}, {5000,2000,0},
      { 9.f, 85.f, 100.f, 0.f }, { 34.f, 175.f, 160.f, 0.f }, "The M6 Laser Tower fires a very\npowerful blast of energy at the toughest\nenemy on the screen." },
    { 6, "flamefag", "Flamer Joe", 5000, {"Damage","Range","Fire Rate"}, {GK_DMG,GK_RAD,GK_WAIT}, {0.02f,5.f,1.f}, {1500,1200,2000},
      { 0.04f, 50.f, 0.f, 0.f }, { 0.14f, 70.f, 5.f, 0.f }, "Flamer Joe likes to set people on fire." },
    { 7, "shield", "Shield Generator", 3000, {"Shield","",""}, {GK_DMG,0,0}, {5.f,0.f,0.f}, {1000,0,0},
      { 20.f, 0.f, 0.f, 0.f }, { 60.f, 0.f, 0.f, 0.f }, "Generates a protective shield that cuts all\ndamage taken by a percentage.\nAh, ah, ah, ah, stayin aliiiiiiiiive." },
};

struct ClipRange { int start, end; };
// clips: 0 walk, 1 attack, 2 dead, 3 deadrun, 4 fall, 5 fallback, 6 teabag
const ClipRange kClips[ET_COUNT][7] = {
    // ranges end BEFORE the remove/gotoAndPlay keyframe (which is blank in FFDec frames)
    { {0,20}, {21,45}, {46,182}, {58,182}, {183,238}, {238,306}, {0,1} },       // sword
    { {0,15}, {196,208}, {209,379}, {210,379}, {15,74}, {74,138}, {139,196} },  // gunner
    { {0,3}, {3,54}, {54,71}, {55,71}, {0,3}, {0,3}, {0,3} },                  // jeep
    { {0,20}, {20,104}, {104,290}, {105,290}, {0,20}, {0,20}, {0,20} },        // tank
    { {0,42}, {92,161}, {162,353}, {163,353}, {43,91}, {44,91}, {0,42} },      // term
    { {0,3}, {3,8}, {8,126}, {9,126}, {0,3}, {0,3}, {0,3} },                   // truck
    { {0,45}, {0,45}, {46,47}, {45,47}, {0,45}, {0,45}, {0,45} },              // jet
    { {0,32}, {0,32}, {3,32}, {4,32}, {0,32}, {0,32}, {0,32} },                // apache
    { {0,1}, {0,1}, {0,1}, {0,1}, {0,1}, {0,1}, {0,1} },                       // plane
    { {1,85}, {1,85}, {85,99}, {86,99}, {1,85}, {1,85}, {0,1} },               // mech
};

const char* kGunTitles[12] = { "Desert Eagle", "Uzi", "Scar", "Shotgun", "DAO-12", "Flamer", "Para", "Chainsaw", "Grenade Launcher", "Satellite", "Quaker", "Minigun" };
const char* kGunOrder[12] = { "pistol", "uzi", "scar", "shotgun", "dao12", "flamer", "para", "chainsaw", "gren", "sat", "quaker", "minigun" };
// Shelf order and 1733 gunicon frame ids follow the original frame_6 weapon list:
// pistol, uzi, shotgun, scar, dao12, flamer, para, chainsaw, gren, sat, quaker, minigun.
const int kGunShelfOrder[12] = { 0, 1, 3, 2, 4, 5, 6, 7, 8, 9, 10, 11 };
const int kGunFrame[12] = { 1, 2, 4, 3, 5, 6, 7, 10, 9, 11, 12, 8 };
// Tower frame id in 1733 indexed by internal tower frame 1..7 (shelf button order 1..7).
const int kTowerFrame[8] = { 0, 15, 17, 16, 18, 19, 20, 21 };
int GunIndex(const char* n) {
    for (int i = 0; i < 12; ++i) if (std::strcmp(kGunOrder[i], n) == 0) return i;
    return -1;
}

std::string FloatStr(float v) {
    char b[64];
    if (std::fabs(v - std::round(v)) < 0.001f) std::snprintf(b, sizeof(b), "%.0f", v);
    else {
        std::snprintf(b, sizeof(b), "%.2f", v);
        // trim trailing zeros like the SWF's implicit number->string coercion (1.40 -> 1.4)
        int n = int(std::strlen(b));
        while (n > 0 && b[n - 1] == '0') b[--n] = 0;
        if (n > 0 && b[n - 1] == '.') b[--n] = 0;
    }
    return b;
}

} // namespace

// ===========================================================================
// init / assets
// ===========================================================================

void Game::Init() {
    title = "Storm the House 3 - stickmantd3 C++ rewrite";
    designSize = { 650, 400 };
    windowSize = nativeSize_ ? XY{ 650, 400 } : XY{ 975, 600 };
    if (!nativeSize_ && devWinW_ > 0 && devWinH_ > 0) windowSize = { float(devWinW_), float(devWinH_) };
    clearColor = { 0, 0, 0, 255 };
    outputConfig.vsync = true;
    LoadSave();
    ResetGuns();
}

void Game::OnResize(bool) {
    // Fill the whole client area (including 16:9 fullscreen) instead of letterboxing.
    // The 650x400 Flash stage is stretched independently along X/Y; same-aspect
    // windows (650x400, 975x600, 2600x1600) keep the original uniform scaling.
    uiScaleX_ = windowSize.x / designSize.x;
    uiScaleY_ = windowSize.y / designSize.y;
    uiScale_ = std::min(uiScaleX_, uiScaleY_);
    uiOffset_ = { 0.f, 0.f };
}

Shared<Texture> Game::LoadSpriteFile(int sid, int frame) {
    long long key = (long long)sid * 10000 + frame;
    auto it = loadedSpriteFrames_.find(key);
    if (it != loadedSpriteFrames_.end()) return it->second;
    char buf[128];
    for (char const* base : { "assets/", "../assets/", "../../assets/", "../../examples/stickmantd3_ds/assets/" }) {
        std::snprintf(buf, sizeof(buf), "%ssprites/s%d_%d.png", base, sid, frame);
        std::error_code ec;
        if (std::filesystem::exists(buf, ec)) {
            auto t = LoadTexture(buf);
            if (t) {
                t->SetParm(TextureFilter::Linear);
                loadedSpriteFrames_[key] = t;
                return t;
            }
        }
    }
    loadedSpriteFrames_[key] = nullptr;
    return nullptr;
}

void Game::GfxInit() {
    for (char const* c : { "assets/", "../assets/", "../../assets/", "../../examples/stickmantd3_ds/assets/" }) {
        std::error_code ec;
        if (std::filesystem::exists(std::string(c) + "menu/menu1.png", ec)) { root_ = c; break; }
    }
    if (root_.empty()) root_ = "assets/";

    for (int i = 1; i <= 6; ++i) {
        std::string p = root_ + "menu/menu" + std::to_string(i) + ".png";
        menuTex_[i] = LoadTexture(p);
        if (menuTex_[i]) menuTex_[i]->SetParm(TextureFilter::Linear);
    }
    loadTex_ = LoadTexture(root_ + "menu/load.png");
    load2Tex_ = LoadTexture(root_ + "menu/load2.png");
    if (loadTex_) loadTex_->SetParm(TextureFilter::Linear);
    if (load2Tex_) load2Tex_->SetParm(TextureFilter::Linear);
    btnSmall_ = LoadTexture(root_ + "sprites/btn_small.png");
    btnGun_ = LoadTexture(root_ + "sprites/btn_gun.png");
    infoPanel_ = LoadTexture(root_ + "sprites/info_panel.png");
    for (int i = 0; i < 21; ++i) {
        iconTex_[i] = LoadTexture(root_ + "sprites/icons/icon_" + std::to_string(i) + ".png");
        if (iconTex_[i]) iconTex_[i]->SetParm(TextureFilter::Linear);
    }
    for (int i = 0; i < kImpactFontCount; ++i) {
        impactTex_[i] = LoadTexture(root_ + "sprites/FontImpact" + std::to_string(kImpactFonts[i].px) + ".png");
        if (impactTex_[i]) impactTex_[i]->SetParm(TextureFilter::Linear);
    }
    for (int i = 0; i < kArialBoldFontCount; ++i) {
        arialBoldTex_[i] = LoadTexture(root_ + "sprites/FontArialBold" + std::to_string(kArialBoldFonts[i].px) + ".png");
        if (arialBoldTex_[i]) arialBoldTex_[i]->SetParm(TextureFilter::Linear);
    }

    for (int i = 0; i < kEnemyAtlasCount; ++i) {
        auto const& d = kEnemyAtlas[i];
        std::string p = root_ + "sprites/enemy_" + d.name + ".png";
        auto t = LoadTexture(p);
        if (!t) continue;
        t->SetParm(TextureFilter::Linear);
        AnimAtlas a;
        a.t = t; a.w = d.w; a.h = d.h; a.cols = d.cols; a.rows = d.rows; a.count = d.count; a.ax = d.ax; a.ay = d.ay; a.downscale = d.downscale;
        enemyAtlas_[d.name] = std::move(a);
    }

    static char const* kSnds[] = { "beep","birds","buyshit","clang","dao12","fist","tankshot","grenboom","gren","gunsound","jeepblow",
        "jeepfire","jeepgo","grenblow","minigun","minireload","ministart","minireloadFINISH","minireloadSTART","explosion","missilefire",
        "mushroom","gunbuy","para","piano0","piano1","piano2","piano3","piano4","piano5","piano6","piano7","piano8","piano9","piano10",
        "piano11","piano12","piano13","piano14","piano15","piano16","pianofuckup0","pianofuckup1","pianofuckup2","pianofuckup3",
        "quaker","reloadFINISH","reloadSTART","satfire","select","shotgun","shotgunreload","snare","uzi","zap","claps","lasersound",
        "chainsawFinish","chainsawGo","chainsawStart","menuUp","menuDown","pistol","flamesound" };
    for (char const* n : kSnds) {
        auto s = TryLoadSoundSource(root_ + "snd/" + n + ".opus");
        if (s) sounds_[n] = s;
    }

    if (forceMenu_) EnterMenu();
    else if (forceBuy_) { EnterBuy(); }
    else if (forceFight_) { gameType_ = 1; if (day_ < 3) day_ = 3; if (money_ < 1400) money_ = 1400; SetGuys(); EnterFade(); }
    else screen_ = Screen::Loading;

    if (devGameType_ > 0) {
        gameType_ = devGameType_;
        StartMode(devGameType_, true);
    }
    if (devAllGuns_ || devGun_ >= 0) {
        for (int i = 0; i < 12; ++i) guns_[i].have = true;
        if (devGun_ >= 0) {
            gun1_ = std::clamp(devGun_, 0, 11);
            gun2_ = (gun1_ == 0) ? 1 : 0;
            curGun_ = gun1_; gunOut_ = 1;
            ammo_[0] = guns_[gun1_].maxAmmo; ammo_[1] = guns_[gun2_].maxAmmo;
        }
    }
    if (devCash_ >= 0) money_ = devCash_;
    if (devDay_ > 0) day_ = devDay_;
    if (devDiff_ > 0) ApplyDifficulty(devDiff_ - 1);
    OnResize(true);
}

void Game::PlaySound(char const* name, float vol) {
    if (masterVolume_ <= 0.f) return;
    auto it = sounds_.find(name);
    if (it != sounds_.end() && it->second) sound.Play(it->second, vol * float(masterVolume_));
}

// ===========================================================================
// drawing helpers
// ===========================================================================

void Game::DrawTex(Shared<Texture> const& t, XY topLeft, float alpha, float scale, RGBA8 color) {
    if (!t) return;
    XY sz = t->size;
    float scx = scale * uiScaleX_, scy = scale * uiScaleY_;
    XY c = ToScreen(topLeft) + XY{ sz.x * 0.5f * scx, sz.y * 0.5f * scy };
    color.a = uint8_t(Clamp(color.a * alpha, 0.f, 255.f));
    Frame f(t, 0, 0, int(sz.x), int(sz.y), { 0.5f, 0.5f });
    Quad().DrawFrame(f, c, { scx, scy }, 0.f, 1.f, color);
}

void Game::DrawCentered(Shared<Texture> const& t, XY pos, float alpha, float scale, float rot) {
    if (!t) return;
    XY sz = t->size;
    RGBA8 col{ 255, 255, 255, uint8_t(Clamp(alpha * 255.f, 0.f, 255.f)) };
    Frame f(t, 0, 0, int(sz.x), int(sz.y), { 0.5f, 0.5f });
    float scx = scale * uiScaleX_, scy = scale * uiScaleY_;
    Quad().DrawFrame(f, ToScreen(pos), { scx, scy }, rot, 1.f, col);
}

void Game::DrawSpriteFrame(int sid, int frame, XY pos, float alpha, float scale, float rot, RGBA8 col) {
    DrawSpriteFrameStretch(sid, frame, pos, scale, scale, alpha, rot, col);
}

void Game::DrawSpriteFrameStretch(int sid, int frame, XY pos, float scx, float scy, float alpha, float rot, RGBA8 col) {
    int idx = -1;
    for (int i = 0; i < int(sizeof(kSpriteIds) / sizeof(kSpriteIds[0])); ++i) if (kSpriteIds[i] == sid) { idx = i; break; }
    if (idx < 0) return;
    auto const& d = kSprites[idx];
    frame = std::clamp(frame, 0, std::max(0, d.count - 1));
    auto t = LoadSpriteFile(sid, frame);
    if (!t) return;
    col.a = uint8_t(Clamp(col.a * alpha, 0.f, 255.f));
    Frame f(t, 0, 0, d.w, d.h, { d.ax / float(d.w), d.ay / float(d.h) });
    float fx = scx * uiScaleX_ * d.downscale, fy = scy * uiScaleY_ * d.downscale;
    Quad().DrawFrame(f, ToScreen(pos), { fx, fy }, rot, 1.f, col);
}

// Bounded texture cache for the frame-2 intro.  Its sprites are sampled at 4x and have
// many frames (1093: 138 frames of 722x1214, 1094: 18 frames of 3543x1866, 1127: 27
// frames of 2134x467), so they must not stay resident in loadedSpriteFrames_.
Shared<Texture> Game::LoadSplashFrame(int sid, int frame) {
    for (auto& s : splashCache_) {
        if (s.sid == sid && s.frame == frame && s.tex) return s.tex;
    }
    char buf[128];
    std::snprintf(buf, sizeof(buf), "%ssprites/s%d_%d.png", root_.c_str(), sid, frame);
    auto t = LoadTexture(buf);
    if (!t) return nullptr;
    t->SetParm(TextureFilter::Linear);
    auto& slot = splashCache_[splashCacheNext_++ % int(sizeof(splashCache_) / sizeof(splashCache_[0]))];
    slot.sid = sid; slot.frame = frame; slot.tex = t;
    return t;
}

void Game::DrawSplashFrame(int sid, int frame, XY pos, float alpha, float scale) {
    int idx = -1;
    for (int i = 0; i < int(sizeof(kSpriteIds) / sizeof(kSpriteIds[0])); ++i) if (kSpriteIds[i] == sid) { idx = i; break; }
    if (idx < 0) return;
    auto const& d = kSprites[idx];
    frame = std::clamp(frame, 0, std::max(0, d.count - 1));
    auto t = LoadSplashFrame(sid, frame);
    if (!t) return;
    // warm the next frame while this one is on screen to avoid decode stalls mid-animation
    if (frame + 1 < d.count) LoadSplashFrame(sid, frame + 1);
    RGBA8 col{ 255, 255, 255, uint8_t(Clamp(alpha * 255.f, 0.f, 255.f)) };
    Frame f(t, 0, 0, d.w, d.h, { d.ax / float(d.w), d.ay / float(d.h) });
    float scx = scale * uiScaleX_ * d.downscale, scy = scale * uiScaleY_ * d.downscale;
    Quad().DrawFrame(f, ToScreen(pos), { scx, scy }, 0.f, 1.f, col);
}

void Game::DrawEnemyFrame(Enemy const& e, XY pos, float alpha, RGBA8 col, float flipX) {
    char const* key = kEnemyTypes[e.type].key;
    if (e.type == ET_SWORD && gameType_ == 3 && screen_ != Screen::Menu) key = "sword_sparta";
    auto it = enemyAtlas_.find(key);
    if (it == enemyAtlas_.end()) return;
    auto const& a = it->second;
    int f = std::clamp(e.frame, 0, a.count - 1);
    int cx = f % a.cols, cy = f / a.cols;
    col.a = uint8_t(Clamp(col.a * alpha, 0.f, 255.f));
    Frame fr(a.t, cx * a.w, cy * a.h, a.w, a.h, { a.ax / float(a.w), a.ay / float(a.h) });
    float scx = flipX * uiScaleX_ * a.downscale, scy = uiScaleY_ * a.downscale;
    Quad().DrawFrame(fr, ToScreen(pos), { scx, scy }, 0.f, 1.f, col);
}

void Game::DrawTextEx(char const* s, XY pos, float size, RGBA8 color, XY anchor, bool arialBold, float xscale) {
    if (!s || !*s) return;
    // pick the baked atlas nearest to the required on-screen pixel size, so
    // small displays downsample from a larger atlas and 4K-class windows use 160/224px glyphs
    FontDef const* fonts = arialBold ? kArialBoldFonts : kImpactFonts;
    int count = arialBold ? kArialBoldFontCount : kImpactFontCount;
    Shared<Texture>* texs = arialBold ? arialBoldTex_ : impactTex_;
    float targetPx = size * std::max(uiScaleX_, uiScaleY_);
    int fi = 0; float best = 1e9f;
    for (int i = 0; i < count; ++i) {
        float d = std::fabs(float(fonts[i].px) - targetPx);
        if (d < best) { best = d; fi = i; }
    }
    if (!texs[fi]) return;
    FontDef const& f = fonts[fi];
    float sc = size / float(f.px);
    float sx = sc * xscale;
    float sy = sc;
    int len = int(std::strlen(s));
    float w = 0.f;
    for (int i = 0; i < len; ++i) {
        int c = (unsigned char)s[i];
        if (c >= 32 && c < 127) w += f.glyphs[c - 32].adv;
    }
    w *= sx;
    float penX = pos.x - w * anchor.x;
    float capTop = f.capTop * sy, capBot = f.capBot * sy;
    float penY = pos.y - (capTop + (capBot - capTop) * anchor.y);
    Shared<Texture> tex = texs[fi];
    for (int i = 0; i < len; ++i) {
        int c = (unsigned char)s[i];
        if (c >= 32 && c < 127) {
            GlyphDef const& g = f.glyphs[c - 32];
            if (c != ' ') {
                int cx = (g.cell % f.cols) * f.cellW;
                int cy = (g.cell / f.cols) * f.cellH;
                XY tl{ penX + (g.bx - 1.f) * sx, penY + (g.by - 1.f) * sy };
                Frame fr(tex, cx, cy, f.cellW, f.cellH, { 0.f, 0.f });
                XY sp = ToScreen(tl);
                Quad().DrawFrame(fr, sp, { sx * uiScaleX_, sy * uiScaleY_ }, 0.f, 1.f, color);
            }
            penX += g.adv * sx;
        }
    }
}

void Game::DrawText(char const* s, XY pos, float size, RGBA8 color, XY anchor, bool bold) {
    (void)bold;
    DrawTextEx(s, pos, size, color, anchor, false, 1.f);
}

void Game::DrawTextBox(char const* s, float left, float top, float width, float height, RGBA8 color) {
    if (!s || !*s) return;
    int fi = 0; float best = 1e9f;
    for (int i = 0; i < kImpactFontCount; ++i) {
        float capH = kImpactFonts[i].capBot - kImpactFonts[i].capTop;
        float d = std::fabs(capH - height);
        if (d < best) { best = d; fi = i; }
    }
    if (!impactTex_[fi]) return;
    FontDef const& f = kImpactFonts[fi];
    float pen = 0.f, minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
    int len = int(std::strlen(s));
    for (int i = 0; i < len; ++i) {
        int c = (unsigned char)s[i];
        if (c >= 32 && c < 127) {
            GlyphDef const& g = f.glyphs[c - 32];
            if (c != ' ') {
                minX = std::min(minX, pen + g.bx); maxX = std::max(maxX, pen + g.bx + g.w);
                minY = std::min(minY, g.by); maxY = std::max(maxY, g.by + g.h);
            }
            pen += g.adv;
        }
    }
    if (maxX <= minX || maxY <= minY) return;
    float sx = width / (maxX - minX);
    float sy = height / (maxY - minY);
    Shared<Texture> tex = impactTex_[fi];
    pen = 0.f;
    for (int i = 0; i < len; ++i) {
        int c = (unsigned char)s[i];
        if (c >= 32 && c < 127) {
            GlyphDef const& g = f.glyphs[c - 32];
            if (c != ' ') {
                int cx = (g.cell % f.cols) * f.cellW;
                int cy = (g.cell / f.cols) * f.cellH;
                Frame fr(tex, cx, cy, f.cellW, f.cellH, { 0.f, 0.f });
                XY tl{ left + (pen + g.bx - minX) * sx - sx, top + (g.by - minY) * sy - sy };
                Quad().DrawFrame(fr, ToScreen(tl), { sx * uiScaleX_, sy * uiScaleY_ }, 0.f, 1.f, color);
            }
            pen += g.adv;
        }
    }
}

void Game::DrawPanel(float x, float y, float w, float h, RGBA8 fill, RGBA8 border) {
    XY c = ToScreen({ x + w * 0.5f, y + h * 0.5f });
    XY sz{ w * uiScaleX_, h * uiScaleY_ };
    if (border.a > 0) Quad().DrawRoundRect(c, sz, 2.f * uiScale_, border);
    Quad().DrawRoundRect(c, { sz.x - (border.a > 0 ? 2.f * uiScale_ : 0.f), sz.y - (border.a > 0 ? 2.f * uiScale_ : 0.f) }, 2.f * uiScale_, fill);
}

bool Game::KeyPressed(int key) const {
    if (key < 0 || key >= 512) return false;
    return std::find(keyPresses_.begin(), keyPresses_.end(), key) != keyPresses_.end();
}
bool Game::MouseIn(float x0, float y0, float x1, float y1) const {
    return mouse_.x >= x0 && mouse_.x <= x1 && mouse_.y >= y0 && mouse_.y <= y1;
}
bool Game::MouseInCircle(float cx, float cy, float r) const {
    float dx = mouse_.x - cx, dy = mouse_.y - cy;
    return dx * dx + dy * dy <= r * r;
}

// ===========================================================================
// guns / towers / saves
// ===========================================================================

void Game::ResetGuns(bool all) {
    auto resetOne = [&](int i, const char* name, const char* title, int cost, float dmg, float maxAmmo, float maxAmmoMax,
        float acc, float accMax, float reload, float reloadMax, bool autoFire, int fireRate, bool bullets,
        float spread, float wait, float waitMax, float shots, float shotsMax, float rad,
        const char* n1, int k1, float inc1, float c1, const char* n2, int k2, float inc2, float c2,
        const char* n3, int k3, float inc3, float c3) {
        GunDef& g = guns_[i];
        g.name = name; g.title = title; g.cost = cost; g.dmg = dmg; g.maxAmmo = maxAmmo; g.acc = acc; g.reload = reload;
        g.autoFire = autoFire; g.fireRate = fireRate; g.bullets = bullets; g.spread = spread; g.wait = wait; g.shots = shots; g.rad = rad;
        g.reloadTo = (i == 7) ? 6.f : 0.f; // chainsawreloadtoORIG
        g.up[0] = { n1, k1, inc1, float(c1), 0.f, 0.f };
        g.up[1] = { n2, k2, inc2, float(c2), 0.f, 0.f };
        g.up[2] = { n3, k3, inc3, float(c3), 0.f, 0.f };
        auto origOf = [&](int key) -> float {
            switch (key) {
            case GK_MAXAMMO: return maxAmmo; case GK_ACC: return acc; case GK_RELOAD: return reload; case GK_SHOTS: return shots;
            case GK_DMG: return dmg; case GK_SPREAD: return spread; case GK_WAIT: return wait; case GK_RAD: return rad;
            case GK_RELOADTO: return g.reloadTo;
            default: return 0.f;
            }
        };
        auto maxOf = [&](int key) -> float {
            switch (key) {
            case GK_MAXAMMO: return maxAmmoMax; case GK_ACC: return accMax; case GK_RELOAD: return reloadMax; case GK_SHOTS: return shotsMax;
            case GK_SPREAD: return 15.f; case GK_WAIT: return waitMax; case GK_RAD: return 50.f;
            case GK_RELOADTO: return (i == 7) ? 9.f : 0.f;
            default: return 0.f;
            }
        };
        for (int u = 0; u < 3; ++u) {
            float o = origOf(g.up[u].key);
            g.up[u].orig = o;
            g.up[u].maxv = std::max(maxOf(g.up[u].key), o + g.up[u].inc * 0.001f);
        }
        g.waitNum = 30; g.reloadNum = 30; g.reloadProg = 0.f;
        if (all) g.have = true;
    };
    resetOne(0, "pistol", kGunTitles[0], 100, 1.f, 7.f, 14.f, 1.4f, 1.9f, 1.5f, 4.f, false, 0, true, 0, 0, 0, 1, 1, 0,
        "Ammo", GK_MAXAMMO, 1, 100, "Accuracy", GK_ACC, 0.1f, 200, "Reload", GK_RELOAD, 0.5f, 100);
    resetOne(1, "uzi", kGunTitles[1], 800, 1.f, 20.f, 30.f, 2.f, 2.4f, 1.5f, 2.5f, true, 2, true, 0, 0, 0, 1, 1, 0,
        "Ammo", GK_MAXAMMO, 1, 100, "Accuracy", GK_ACC, 0.05f, 400, "Reload", GK_RELOAD, 0.2f, 300);
    resetOne(2, "scar", kGunTitles[2], 5000, 2.f, 25.f, 70.f, 2.f, 2.4f, 1.f, 3.f, true, 3, true, 0, 0, 0, 1, 1, 0,
        "Ammo", GK_MAXAMMO, 5, 450, "Accuracy", GK_ACC, 0.05f, 500, "Reload", GK_RELOAD, 0.2f, 700);
    resetOne(3, "shotgun", kGunTitles[3], 2000, 1.5f, 7.f, 15.f, 1.f, 2.f, 16.f, 22.f, false, 0, false, 25.f, 10.f, 10.f, 6.f, 10.f, 0,
        "Ammo", GK_MAXAMMO, 1, 500, "Damage", GK_SHOTS, 1, 1000, "Reload", GK_RELOAD, 1, 700);
    resetOne(4, "dao12", kGunTitles[4], 4000, 1.f, 8.f, 20.f, 1.7f, 2.4f, 1.3f, 3.f, true, 0, false, 40.f, 20.f, 27.f, 3.f, 7.f, 0,
        "Ammo", GK_MAXAMMO, 2, 800, "Damage", GK_SHOTS, 1, 1800, "Fire Rate", GK_WAIT, 1, 1000);
    resetOne(5, "flamer", kGunTitles[5], 7500, 0.03f, 30.f, 60.f, 0.3f, 0.3f, 5.f, 5.f, true, 2, false, 5.f, 0, 0, 1, 1, 0,
        "Ammo", GK_MAXAMMO, 5, 800, "Damage", GK_DMG, 0.01f, 800, "Spread", GK_SPREAD, 1, 400);
    resetOne(6, "para", kGunTitles[6], 11000, 6.f, 40.f, 200.f, 1.7f, 2.2f, 0.7f, 1.5f, true, 3, true, 0, 0, 0, 1, 1, 0,
        "Ammo", GK_MAXAMMO, 10, 1000, "Accuracy", GK_ACC, 0.05f, 1300, "Reload", GK_RELOAD, 0.1f, 1000);
    resetOne(7, "chainsaw", kGunTitles[7], 5000, 1.f, 20.f, 100.f, 2.5f, 2.5f, 0.f, 0.f, true, 2, true, 0, 0, 0, 1, 1, 0,
        "Ammo", GK_MAXAMMO, 5, 1200, "Damage", GK_DMG, 0.5f, 1800, "Reload", GK_RELOADTO, 1, 2500);
    resetOne(8, "gren", kGunTitles[8], 10000, 4.f, 3.f, 9.f, 1.f, 1.f, 0.9f, 1.5f, true, 3, true, 0, 0, 0, 1, 1, 40.f,
        "Ammo", GK_MAXAMMO, 1, 1400, "Damage", GK_DMG, 1, 2500, "Reload", GK_RELOAD, 0.1f, 1800);
    resetOne(9, "sat", kGunTitles[9], 20000, 50.f, 1.f, 5.f, 1.f, 1.f, 0.6f, 1.f, false, 0, true, 0, 0, 0, 1, 1, 30.f,
        "Ammo", GK_MAXAMMO, 1, 9000, "Radius", GK_RAD, 5, 9000, "Reload", GK_RELOAD, 0.05f, 9000);
    resetOne(10, "quaker", kGunTitles[10], 7000, 5.f, 3.f, 7.f, 1.f, 1.f, -10.f, 20.f, false, 0, false, 0, -20.f, 27.f, 1, 1, 0,
        "Ammo", GK_MAXAMMO, 1, 1800, "Damage", GK_DMG, 2.5f, 2200, "Reload", GK_RELOAD, 5, 1500);
    resetOne(11, "minigun", kGunTitles[11], 30000, 4.f, 200.f, 500.f, 2.4f, 2.6f, 0.8f, 1.1f, true, 1, true, 0, 0, 0, 1, 1, 0,
        "Ammo", GK_MAXAMMO, 25, 5000, "Accuracy", GK_ACC, 0.05f, 6000, "Reload", GK_RELOAD, 0.025f, 4000);
    // fix upgrade maxes that depend on increment/inc semantics
    guns_[0].have = true;
    for (int i = 0; i < 12; ++i) {
        if (guns_[i].up[0].key == GK_SHOTS) guns_[i].up[0].maxv = 10.f;
        if (guns_[i].up[1].key == GK_SHOTS) guns_[i].up[1].maxv = 10.f;
    }
    // upgrade caps from frame_1 resetguns (xxxORIG / xxxMAX globals)
    guns_[4].up[1].maxv = 7.f;  guns_[4].up[2].maxv = 27.f;              // dao12: shots 3->7, wait 20->27
    guns_[5].up[1].maxv = 0.15f;                                          // flamer: dmg 0.03->0.15
    guns_[7].up[0].maxv = 100.f; guns_[7].up[1].maxv = 4.f; guns_[7].up[2].maxv = 9.f; // chainsaw
    guns_[8].up[1].maxv = 8.f;                                            // grenade: dmg 4->8
    guns_[10].up[1].maxv = 15.f; guns_[10].up[2].maxv = 20.f;             // quaker: dmg 5->15, reload -10->20
    guns_[7].reloadNum = 10;                                              // chainsawreloadnum ORIG
    gun1_ = 0; gun2_ = 12; curGun_ = 0; gunOut_ = 1;
    ammo_[0] = guns_[0].maxAmmo; ammo_[1] = 0.f;
    reloading_ = false; reloadProg_ = 0.f; autofiring_ = false; autonum_ = 0; miniNum_ = 0;
    if (all) { gun2_ = guns_[1].have ? 1 : 12; }
}

void Game::LoadSave() {
    std::ifstream f(savePath_);
    if (!f) return;
    int day = 2, money = 1400, wall = 1, gun1 = 0, gun2 = 12;
    f >> day >> money >> wall >> gun1 >> gun2;
    if (!f) return;
    day_ = std::clamp(day, 2, 41);
    money_ = std::max(0, money);
    wallLvl_ = std::clamp(wall, 1, 6);
    for (int i = 0; i < 12; ++i) {
        int have = 0; float up0 = 0, up1 = 0, up2 = 0; float cost0 = 0, cost1 = 0, cost2 = 0;
        f >> have >> up0 >> up1 >> up2 >> cost0 >> cost1 >> cost2;
        if (!f) break;
        guns_[i].have = have != 0;
        float* vals[3] = { &up0, &up1, &up2 };
        float costs[3] = { cost0, cost1, cost2 };
        for (int u = 0; u < 3; ++u) {
            GunDef& g = guns_[i];
            float delta = *vals[u] - g.up[u].orig;
            if (std::fabs(delta) > 0.0001f) {
                switch (g.up[u].key) {
                case GK_MAXAMMO: g.maxAmmo += delta; break;
                case GK_ACC: g.acc += delta; break;
                case GK_RELOAD: g.reload += delta; break;
                case GK_SHOTS: g.shots += delta; break;
                case GK_DMG: g.dmg += delta; break;
                case GK_SPREAD: g.spread += delta; break;
                case GK_WAIT: g.wait += delta; break;
                case GK_RAD: g.rad += delta; break;
                case GK_RELOADTO: g.reloadTo += delta; break;
                }
            }
            if (costs[u] > 0) g.up[u].cost = costs[u];
        }
    }
    if (gun1 >= 0 && gun1 < 12) gun1_ = gun1;
    if (gun2 >= 0 && gun2 <= 12) gun2_ = gun2;
    curGun_ = gun1_;
    gunOut_ = 1;
    ammo_[0] = guns_[curGun_].maxAmmo;
    guns_[0].have = true;
    saveLoaded_ = true;
}

void Game::SaveGame() {
    std::ofstream f(savePath_);
    if (!f) return;
    f << day_ << ' ' << money_ << ' ' << wallLvl_ << ' ' << gun1_ << ' ' << gun2_ << '\n';
    for (int i = 0; i < 12; ++i) {
        GunDef& g = guns_[i];
        auto valOf = [&](int key)->float {
            switch (key) {
            case GK_MAXAMMO: return g.maxAmmo; case GK_ACC: return g.acc; case GK_RELOAD: return g.reload; case GK_SHOTS: return g.shots;
            case GK_DMG: return g.dmg; case GK_SPREAD: return g.spread; case GK_WAIT: return g.wait; case GK_RAD: return g.rad;
            case GK_RELOADTO: return g.reloadTo;
            default: return 0.f;
            }
        };
        f << (g.have ? 1 : 0) << ' ' << valOf(g.up[0].key) << ' ' << valOf(g.up[1].key) << ' ' << valOf(g.up[2].key)
          << ' ' << g.up[0].cost << ' ' << g.up[1].cost << ' ' << g.up[2].cost << '\n';
    }
}

void Game::SetGuys() {
    swordMax_ = 60; gunnerMax_ = 35; jeepMax_ = 6; termMax_ = 20; jetMax_ = 15; truckMax_ = 1;
    tankMax_ = 10; apacheMax_ = 8; planeMax_ = 1; mechMax_ = 20;
    swordNum_ = int(std::round(day_ * 3.f)) + 4;
    gunnerNum_ = int(std::round(day_ * 1.f)) - 5;
    jeepNum_ = int(std::round(day_ * 0.5f)) - 4;
    termNum_ = int(std::round(day_ * 0.5f)) - 9;
    jetNum_ = int(std::round(day_ * 1.f)) - 15;
    tankNum_ = int(std::round(day_ * 0.5f)) - 13;
    apacheNum_ = int(std::round(day_ * 0.5f)) - 14;
    mechNum_ = int(std::round(day_ * 0.5f)) - 17;
    planeNum_ = 0; truckNum_ = 0;
    if (day_ > 16) { truckNum_ = 1; truckFreq_ = int(2800.f / (day_ - 15)); if (truckFreq_ < 500) truckFreq_ = 500; }
    swordNum_ = std::clamp(swordNum_, 0, swordMax_);
    gunnerNum_ = std::clamp(gunnerNum_, 0, gunnerMax_);
    jeepNum_ = std::clamp(jeepNum_, 0, jeepMax_);
    termNum_ = std::clamp(termNum_, 0, termMax_);
    jetNum_ = std::clamp(jetNum_, 0, jetMax_);
    tankNum_ = std::clamp(tankNum_, 0, tankMax_);
    apacheNum_ = std::clamp(apacheNum_, 0, apacheMax_);
    mechNum_ = std::clamp(mechNum_, 0, mechMax_);
}

void Game::MakeOctopussy() {
    if (!octopussy_ && !godoctopussy_) {
        for (int i = 3; i < 7; ++i) { slots_[i].frame = 8; slots_[i].type = 0; slots_[i].spent = 0; }
        twrSlots_ = 3;
    } else {
        for (int i = 3; i < 7; ++i) { if (slots_[i].type == 0) { slots_[i].frame = 0; slots_[i].spent = 0; } }
        twrSlots_ = 7;
    }
}

void Game::FindShield() {
    shieldMod_ = 1.f;
    for (int i = 0; i < twrSlots_; ++i) {
        if (slots_[i].frame == 7) shieldMod_ -= shieldMod_ * (slots_[i].v[0] / 100.f);
    }
    if (shieldMod_ > 0.99f) shieldMod_ = 0.99f;
}

void Game::ApplyDifficulty(int d) {
    diff_ = std::clamp(d, 0, 3);
    static char const* labels[4] = { "easy", "normal", "hard", "whygod" };
    static float dmg[4] = { 2.f, 1.5f, 1.f, 0.75f };
    static float mon[4] = { 1.5f, 1.f, 1.f, 1.f };
    diffLabel_ = labels[diff_]; diffDmg_ = dmg[diff_]; diffMoney_ = mon[diff_];
}

// ===========================================================================
// flow
// ===========================================================================

// Frame-2 intro played after the loading screen's PLAY button (SWF frame 2 DoAction):
//   t   0.. 25  logo 1127 frame 2..27 fades out while the house wrapper 1094 sits on frame 1
//   t  26..163  logo frame 27 sent house to frame 2 -> child 1093 plays frames 1..138
//               (ants build the red K box up into the KONGREGATE logo)
//   t 164..196  1093 frame 138 onEnterFrame: _alpha -= 3 per tick until < 3 (33 ticks)
//   t 197..212  1093 tells its parent to play -> 1094 frames 3..18 slide the house in;
//               frame 18 runs _root.gotoAndStop(3) and the main menu takes over
static constexpr int kIntroLogo = 26, kIntroKong = 138, kIntroFade = 33, kIntroSlide = 16;

void Game::EnterSplash() {
    screen_ = Screen::Splash;
    splashTicks_ = 0;
    LoadSplashFrame(1127, 1);
    LoadSplashFrame(1127, 2);
}

void Game::TickSplash() {
    int t = splashTicks_++;
    if (t >= kIntroLogo + kIntroKong + kIntroFade + kIntroSlide) EnterMenu();
}

void Game::EnterMenu() {
    sound.StopBGM();
    screen_ = Screen::Menu;
    menuPage_ = 1;
    started_ = false;
    dayGo_ = false;
    victory_ = defeat_ = false;
    gameFrozen_ = false;
    paused_ = false;
    blitz_ = false;
    for (int i = 0; i < 7; ++i) { slots_[i].index = i; slots_[i].x = kSlotPos[i].x; slots_[i].y = kSlotPos[i].y; slots_[i].scale = kSlotScale[i]; }
    // SWF frame 3: _root.startguys() attaches 10 "sword" clips, the ant sprite replays, and birds loops in the background.
    // Give every sword its own shuffled 60px spawn lane so men keep coming out of the left edge
    // right from the first second (a plain uniform draw can leave the whole demo empty for a long time).
    menuSwords_.assign(10, Enemy{});
    std::array<int, 10> bands{ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
    for (int i = 9; i > 0; --i) std::swap(bands[i], bands[RandInt(0, i + 1)]);
    for (int i = 0; i < int(menuSwords_.size()); ++i) {
        menuSwords_[i].type = ET_SWORD;
        MenuResetSword(menuSwords_[i], bands[i]);
    }
    menuGa_ = 0;
    menuAntTicks_ = 0;
    menuPrevPage_ = 1;
    houseFlashT_ = { 0, 0, 0 };
    if (auto itB = sounds_.find("birds"); itB != sounds_.end() && itB->second) sound.PlayBGM(itB->second, 0.16f);
    SaveGame();
}

void Game::MenuResetSword(Enemy& e, int band) {
    // _global.sword2reset: spawn off-screen left, random walk frame, speed and stop line (Tx uses -15).
    // The 600px spawn range is split into 10 lanes so one sword starts near the screen on every cycle.
    e = Enemy{};
    e.type = ET_SWORD;
    e.menuBand = std::clamp(band, 0, 9);
    e.x = float(e.menuBand * 60 + RandInt(0, 60)) - 650.f;
    e.y = 240.f + RandF(0.f, 1.f) * 116.f;
    e.frame = 1 + RandInt(0, 17);
    e.maxSpeed = 1.3f + RandF(0.f, 1.f) * 0.5f;
    e.minSpeed = 0.4f;
    e.tx = 450.f + (e.y - 240.f) * 0.5f - 15.f;
    e.health = 2.f;
    e.speed = e.maxSpeed;
    e.action = 0;
    e.clip = 0;
}

void Game::TickMenuSword(Enemy& e) {
    // advance the man clip; dead / deadrun end -> respawn (frame 183 handler calls sword2reset)
    auto r = kClips[ET_SWORD][std::clamp(e.clip, 0, 3)];
    if (e.frame < r.start || e.frame >= r.end) e.frame = r.start;
    e.frame++;
    if (e.frame >= r.end) {
        if (e.clip == 0 || e.clip == 1) e.frame = r.start;
        else MenuResetSword(e, e.menuBand);
    }
}

void Game::TriggerHouseFlash() {
    houseFlashT_[RandInt(0, 3)] = 1;
}

void Game::AdvanceHouseFlashes() {
    for (int& t : houseFlashT_) {
        if (t <= 0) continue;
        t++;
        if (t > 6) t = 0;
    }
}

void Game::TickMenuBattle() {
    // SWF frame 3 onEnterFrame: walk -> attack at Tx, keep moving, support gun picks the front-most live sword every 51 ticks
    for (auto& e : menuSwords_) {
        TickMenuSword(e);
        if (e.action == 0) {
            if (e.x > e.tx) { e.action = 1; e.clip = 1; e.frame = kClips[ET_SWORD][1].start; }
            e.x += e.speed;
        }
    }
    health_ = maxHealth_;
    menuGa_++;
    if (menuGa_ > 50) {
        int highI = 0;
        float highX = -30.f;
        for (int i = 0; i < int(menuSwords_.size()); ++i) {
            auto const& s = menuSwords_[i];
            float X = s.x + (240.f - s.y) * 0.5f;
            if (X > highX && s.action != 4) { highI = i; highX = X; }
        }
        auto& tgt = menuSwords_[highI];
        if (tgt.x > 5.f && tgt.health > 0.f) {
            PlaySound("gunsound", 0.5f);
            TriggerHouseFlash();
            tgt.health -= 2.f;
            if (tgt.health <= 0.f) {
                bool wasWalk = tgt.action == 0;
                tgt.action = 4;
                tgt.clip = wasWalk ? 3 : 2;
                tgt.frame = kClips[ET_SWORD][tgt.clip].start;
            }
        }
        menuGa_ = 0;
    }
}

void Game::StartNewCampaign() {
    sandboxing_ = false; started_ = true; gameType_ = 1; gameTypeLabel_ = "campaign";
    money_ = 0; day_ = 1; day_ = 1; wallLvl_ = 1; maxHealth_ = 100.f; health_ = 100.f;
    blitz_ = false; startAt_ = false; infiniteDay_ = false; dead_ = false; victory_ = defeat_ = false;
    for (int i = 0; i < 7; ++i) { slots_[i] = TowerSlot{}; slots_[i].index = i; }
    // NOTE: the original does not call resetguns() on "new campaign"; owned weapons/upgrades persist.
    gun1_ = 0; gun2_ = 12; curGun_ = 0; gunOut_ = 1;
    ammo_[0] = guns_[0].maxAmmo; ammo_[1] = 0.f;
    gunmen_ = 0; repairmen_ = 0; gunmanCost_ = 200; repairmanCost_ = 500;
    swordNum_ = 0; gunnerNum_ = jeepNum_ = termNum_ = tankNum_ = jetNum_ = apacheNum_ = mechNum_ = 0;
    SetGuys();
    EnterFade();
}

void Game::StartMode(int gameType, bool fromBuy) {
    started_ = true; gameType_ = gameType; sandboxing_ = false;
    dead_ = false; victory_ = defeat_ = false; dayGo_ = true; day_ = std::max(1, day_);
    wallLvl_ = std::clamp(wallLvl_, 1, 6); maxHealth_ = 100.f * wallLvl_; health_ = maxHealth_;
    for (int i = 0; i < 7; ++i) { slots_[i] = TowerSlot{}; slots_[i].index = i; slots_[i].x = kSlotPos[i].x; slots_[i].y = kSlotPos[i].y; slots_[i].scale = kSlotScale[i]; }
    if (gameType_ == 2) { gameTypeLabel_ = "flag"; money_ = 70000; blitz_ = true; blitzType_ = ET_GUNNER; SetGuys(); swordNum_ = 20; termNum_ = 1; blitzWait_ = 60; }
    else if (gameType_ == 3) { gameTypeLabel_ = "sparta"; blitz_ = true; blitzType_ = ET_SWORD; SetGuys(); swordNum_ = 20; spartanNum_ = 0; spartansKilled_ = 0; blitzWait_ = 60; money_ = 120000; }
    else if (gameType_ == 4) {
        gameTypeLabel_ = "zombie"; money_ = 0; blitz_ = true; blitzType_ = ET_SWORD; SetGuys(); swordNum_ = 40;
        gun2_ = 3; gun1_ = 0; curGun_ = gun1_;
        wallLvl_ = 2; maxHealth_ = 200.f; health_ = 200.f; ztarget_ = 180;
        guns_[0].maxAmmo = 14; guns_[0].acc = 1.9f; guns_[0].reload = 4.f;
        guns_[3].maxAmmo = 10; guns_[3].reload = 22.f; guns_[3].shots = 10.f; guns_[3].have = true;
        ammo_[0] = guns_[gun1_].maxAmmo; ammo_[1] = guns_[gun2_].maxAmmo; blitzWait_ = 40;
    }
    else if (gameType_ == 5) {
        gameTypeLabel_ = "entertainer"; money_ = 0; blitz_ = false; SetGuys(); swordNum_ = 0; gun1_ = 0; curGun_ = 0;
        wallLvl_ = 1; maxHealth_ = 100.f; health_ = 100.f; ztarget_ = 120;
        guns_[0].reload = 4.f; ammo_[0] = guns_[0].maxAmmo; ammo_[1] = 0; blitzWait_ = 40;
    }
    else if (gameType_ == 7) {
        gameTypeLabel_ = "jeeppunch"; money_ = 0; day_ = 1; SetGuys(); swordNum_ = 0;
        gunnerNum_ = termNum_ = tankNum_ = jetNum_ = apacheNum_ = mechNum_ = 0;
        jeepNum_ = 10; jeepMax_ = 10; startAt_ = false;
    }
    else if (gameType_ == 6) {
        gameTypeLabel_ = "sandbox"; sandboxing_ = true; SetGuys();
        if (infiniteDay_) { } else { swordNum_ = 0; gunnerNum_ = 0; }
    }
    else { gameType_ = 1; gameTypeLabel_ = "campaign"; }
    if (devCash_ >= 0) money_ = devCash_;
    if (fromBuy && (gameType_ == 2 || gameType_ == 3)) { EnterBuy(); }
    else if (fromBuy && gameType_ == 6) { EnterBuy(); }
    else if (fromBuy) EnterFade();
}

void Game::EnterFade() {
    sound.StopBGM();
    PlaySound("snare", 0.55f);
    screen_ = Screen::Fade;
    fadeTicks_ = 0; fadeWait_ = 70;
    dayGo_ = false; victory_ = defeat_ = false; gameFrozen_ = false; dead_ = false;
    ammo_[gunOut_ - 1] = guns_[curGun_].maxAmmo;
    sunPos_ = sunStart_;
    skyNum_ = 0;
    if (godwall_) wallLvl_ = 6;
    FindShield();
    earnedMoney_ = 0;
    dmgtaken_ = 0; totalMoney_ = 0; repairAmt_ = 0; gunmanDmgAmt_ = 0;
    ztimer_ = 0; zseconds_ = (gameType_ == 7) ? 60 : 0; zminutes_ = 0;
    musicShots_ = musicHits_ = 0; musicTimer_ = 0; lastManIdx_ = -1;
    if (gameType_ == 4) ztarget_ = 180;
    for (int i = 0; i < 7; ++i) { slots_[i].x = kSlotPos[i].x; slots_[i].y = kSlotPos[i].y; slots_[i].scale = kSlotScale[i]; }
    if (gameType_ == 4) { for (int i = 0; i < twrSlots_; ++i) { slots_[i].frame = 8; slots_[i].type = 8; slots_[i].spent = 0; } }
    if (gameType_ == 7) screen_ = Screen::Fade; // fade then fisty
    float gm = 140.f;
    gunmanInt_ = gm;
    for (int i = 1; i < gunmen_; ++i) gunmanInt_ *= 0.915f;
    float rm = 90.f;
    for (int i = 1; i < repairmen_; ++i) rm = rm * 0.7f + 0.1f;
    repairmanInt_ = rm;
    paused_ = false; autofiring_ = false; reloading_ = false; miniNum_ = 0;
}

void Game::EnterFight() {
    if (auto itB = sounds_.find("birds"); itB != sounds_.end() && itB->second) sound.PlayBGM(itB->second, 0.16f);
    screen_ = (gameType_ == 7) ? Screen::Fisty : Screen::Fight;
    dayGo_ = true; victory_ = defeat_ = false; gameFrozen_ = false;
    ammo_[gunOut_ - 1] = guns_[curGun_].maxAmmo;
    sunSpeed_ = 0.00085f - day_ / 150000.f;
    if (sunSpeed_ < 0.0005f) sunSpeed_ = 0.0005f;
    if (livingDaylights_) sunSpeed_ *= 2.f;
    if (infiniteDay_) sunSpeed_ = 0.f;
    if (devSunPos_ > 0.f) sunPos_ = devSunPos_;
    blitzCount_ = blitzWait_;
    pnum_ = 0; skyNum_ = 0; autofiring_ = false; reloading_ = false; miniNum_ = 0; autonum_ = 0;
    redicleSize_ = 0.f; redicleTrot_ = 0.f;
    if (gameType_ == 1 || gameType_ == 6 || gameType_ == 4 || gameType_ == 5) SetGuysOverrideForMode();
    else if (gameType_ == 2) { swordNum_ = 20; termNum_ = 1; }
    enemies_.clear(); projectiles_.clear(); effects_.clear(); shockRings_.clear();
    for (int t = 0; t < ET_COUNT; ++t) enemyCount_[t] = 0;
    if (gameType_ == 5) {
        // music mode: sequence of note-carrying stickmen is spawned in TickFight
        swordNum_ = 0; gunnerNum_ = jeepNum_ = termNum_ = tankNum_ = jetNum_ = apacheNum_ = mechNum_ = 0;
    }
    for (int t = 0; t < ET_COUNT; ++t) {
        if (t == ET_PLANE || t == ET_TRUCK) continue;
        int n = 0;
        switch (t) {
        case ET_SWORD: n = swordNum_; break; case ET_GUNNER: n = gunnerNum_; break; case ET_JEEP: n = jeepNum_; break;
        case ET_TERM: n = termNum_; break; case ET_TANK: n = tankNum_; break; case ET_JET: n = jetNum_; break;
        case ET_APACHE: n = apacheNum_; break; case ET_MECH: n = mechNum_; break;
        }
        enemyCount_[t] = n;
        for (int i = 0; i < n; ++i) { Enemy e; e.type = t; e.idx = i; enemies_.push_back(e); ResetEnemy(enemies_.back()); }
    }
    if (gameType_ == 1 && day_ > 16) {
        enemyCount_[ET_TRUCK] = 1; Enemy e; e.type = ET_TRUCK; e.idx = 0; enemies_.push_back(e); ResetEnemy(enemies_.back());
    }
    // clean animation state for every enemy
    for (auto& e : enemies_) { e.clip = 0; e.frame = kClips[e.type][0].start; e.action = 0; e.animDone = false; }
}

void Game::SetGuysOverrideForMode() {
    // SetGuys resets counters according to day; keep explicit minigame overrides.
    if (gameType_ == 1) { SetGuys(); }
    else if (gameType_ == 2) { SetGuys(); swordNum_ = 20; termNum_ = 1; }
    else if (gameType_ == 3) { SetGuys(); swordNum_ = 20; }
    else if (gameType_ == 4) { swordNum_ = 40; gunnerNum_ = jeepNum_ = termNum_ = jetNum_ = tankNum_ = apacheNum_ = mechNum_ = 0; }
    else if (gameType_ == 5) { swordNum_ = 0; }
    else if (gameType_ == 7) { swordNum_ = 0; }
    else if (gameType_ == 6) { if (!infiniteDay_) { swordNum_ = 0; gunnerNum_ = 0; } }
}

void Game::ReturnToMenu() {
    dayGo_ = false; gameFrozen_ = false;
    EnterMenu();
}

void Game::EnterBuy() {
    sound.StopBGM();
    screen_ = Screen::Buy;
    dayGo_ = false; victory_ = defeat_ = false; gameFrozen_ = false; paused_ = false;
    autofiring_ = false; reloading_ = false; miniNum_ = 0; dead_ = false;
    blitzCount_ = blitzWait_;
    RemoveAllEnemies(); projectiles_.clear(); effects_.clear(); shockRings_.clear();
    ammo_[0] = guns_[gun1_].maxAmmo; ammo_[1] = gun2_ < 12 ? guns_[gun2_].maxAmmo : 0.f;
    curGun_ = gun1_; gunOut_ = 1;
    FindShield();
    buyTowerTab_ = false; buySelIsTower_ = false; buySelSlot_ = -1; buySelGun_ = curGun_; buyDragging_ = false;
    buyHoverUp_ = -1; buyHoverSlot_ = -1;
    for (int i = 0; i < 12; ++i) { buyBtnScale_[i] = 100.f; buyBtnVel_[i] = 0.f; buyBtnDown_[i] = false; }
    for (int i = 0; i < 7; ++i) { slots_[i].x = kSlotPos[i].x; slots_[i].y = kSlotPos[i].y; slots_[i].scale = kSlotScale[i]; }
    if (gameType_ == 1) { if (day_ >= 5 && day_ <= 30) { /* minigames unlock by day in menu */ } }
}

void Game::NextCampaignDay() {
    if (gameType_ == 1 && !sandboxing_) {
        day_++;
        SaveGame();
    }
    EnterFade();
}

void Game::DayOver() {
    autofiring_ = false; reloading_ = false; miniNum_ = 0;
    ammo_[0] = guns_[gun1_].maxAmmo; if (gun2_ < 12) ammo_[1] = guns_[gun2_].maxAmmo;
    gunOut_ = 1; curGun_ = gun1_;
    dayGo_ = false;
    RemoveAllEnemies(); projectiles_.clear(); effects_.clear(); shockRings_.clear();
    stats_[day_] = { float(earnedMoney_), float(money_), float(dmgtaken_), float(repairAmt_) };
    EnterBuy();
}

void Game::YouWin() {
    if (victory_ || defeat_) return;
    victory_ = true; gameFrozen_ = true; dayGo_ = false;
    autofiring_ = false; reloading_ = false;
    PlaySound("claps", 1.f);
    stats_[day_] = { float(earnedMoney_), float(money_), float(dmgtaken_), float(repairAmt_) };
}

void Game::YouDead() {
    if (defeat_) return;
    defeat_ = true; gameFrozen_ = true; dayGo_ = false; dead_ = true;
    autofiring_ = false; reloading_ = false;
    PlaySound("grenblow", 1.f);
}

void Game::RemoveAllEnemies() {
    enemies_.clear();
    for (int i = 0; i < ET_COUNT; ++i) enemyCount_[i] = 0;
}

// ===========================================================================
// main update / input
// ===========================================================================

void Game::Update() {
    mouse_ = hoverOverride_ ? hoverPos_ : ToLogic(mousePos);
    bool down = pressOverride_ || bool(mouse[GLFW_MOUSE_BUTTON_LEFT]);
    bool pressEdge = down && !mouseDown_;
    mouseReleased_ = !down && mouseDown_;
    mouseDown_ = down;
    if (pressEdge) mousePressLatch_ = true;
    mousePressed_ = pressEdge || mousePressLatch_;
    if (pendingClick_) {
        hoverOverride_ = true; mouse_ = hoverPos_;
        mousePressed_ = true; mouseDown_ = true; mouseReleased_ = false; pressOverride_ = true;
    }

    keyPresses_.clear();
    for (int k = 0; k < GLFW_KEY_LAST + 1 && k < 512; ++k) {
        bool d = bool(keyboard[k]);
        if (d && !prevKeys_[k]) keyPresses_.push_back(k);
        prevKeys_[k] = d;
    }
    if (mousePressed_) freshTyping_ = false;

    if (autoQuitSeconds_ > 0.f && time >= autoQuitSeconds_) { running = false; return; }
    if (!shotPath_.empty() && !shotDone_ && time >= shotAt_) {
        shotDone_ = true;
        RequestAsyncCapture(shotPath_);
        quitAt_ = time + 1.2f;
    }
    if (quitAt_ > 0.f && time >= quitAt_) { running = false; return; }

    // global keys
    if (KeyPressed(GLFW_KEY_ESCAPE)) {
        if (screen_ == Screen::Menu) running = false;
        else if (screen_ == Screen::Buy) EnterMenu();
        else if (screen_ == Screen::Fight || screen_ == Screen::Fisty) { paused_ = !paused_; }
        else if (screen_ == Screen::Graph) { screen_ = Screen::Buy; }
    }
    if (KeyPressed(GLFW_KEY_M)) {
        masterVolume_ = masterVolume_ > 0.5 ? 0.0 : 1.0;
        SetMasterVolume(float(masterVolume_));
    }
    if (KeyPressed(GLFW_KEY_P) && (screen_ == Screen::Fight || screen_ == Screen::Fisty) && !victory_ && !defeat_) {
        paused_ = !paused_;
    }

    for (auto& sc : clicks_) {
        if (!sc.done && time >= sc.t) {
            sc.done = true; pendingClick_ = true;
            hoverOverride_ = true; hoverPos_ = sc.p;
            mouse_ = sc.p; mousePressed_ = true; mouseDown_ = true; mouseReleased_ = false; pressOverride_ = true;
        }
    }
    if (holdAt_ > 0.f && time >= holdAt_ && !pendingClick_) {
        hoverOverride_ = true; hoverPos_ = holdPos_;
        if (!pressOverride_) { pressOverride_ = true; mouseDown_ = false; }
    }
    if (mousePressLatch_) mousePressed_ = true;

    // fixed-rate simulation at the SWF's 32 fps
    acc_ += delta;
    int guard = 0;
    bool didTick = false;
    while (acc_ >= kTickDt && guard++ < 8) {
        Tick();
        didTick = true;
        acc_ -= kTickDt;
    }
    if (didTick) {
        mousePressLatch_ = false;
        if (pendingClick_) {
            pendingClick_ = false;
            pressOverride_ = false;
            mouseDown_ = false;
            mouseReleased_ = true;
            mousePressed_ = false;
        } else {
            mousePressed_ = false;
        }
    }
}

void Game::Tick() {
    tickCount_++;
    AdvanceHouseFlashes();
    if (screen_ == Screen::Loading) {
        loadingTicks_++;
        if (KeyPressed(GLFW_KEY_SPACE) || KeyPressed(GLFW_KEY_ENTER) || mousePressed_ || loadingTicks_ > 110) {
            if (loadingTicks_ > 12) EnterSplash();
        }
        return;
    }
    if (screen_ == Screen::Splash) { TickSplash(); return; }
    if (screen_ == Screen::Menu) { TickMenu(); return; }
    if (screen_ == Screen::Buy) { TickBuy(); return; }
    if (screen_ == Screen::Fade) { TickFade(); return; }
    if (screen_ == Screen::Graph) { TickStats(); return; }

    // overlays for victory / defeat
    if (victory_ || defeat_) {
        gameOverTicks_++;
        if (gameOverTicks_ > 20 && (mousePressed_ || KeyPressed(GLFW_KEY_ENTER) || KeyPressed(GLFW_KEY_SPACE))) {
            if (victory_) {
                if (gameType_ == 1 || gameType_ == 6) EnterBuy();
                else EnterMenu();
            } else {
                if (gameType_ == 1) EnterBuy(); else EnterMenu();
            }
            mousePressed_ = false;
        }
        return;
    }
    if (screen_ == Screen::Fight) TickFight();
    else if (screen_ == Screen::Fisty) TickFisty();
}

void Game::TickMenu() {
    // live demo keeps running on every page; the mini ant (sprite 1410) replays whenever page 1 is shown again
    if (menuPage_ == 1 && menuPrevPage_ != 1) menuAntTicks_ = 0;
    menuPrevPage_ = menuPage_;
    if (menuPage_ == 1 && menuAntTicks_ < 68) menuAntTicks_++;
    TickMenuBattle();
    // keyboard shortcuts
    if (menuPage_ == 1) {
        if (KeyPressed(GLFW_KEY_ENTER)) menuPage_ = 2;
    } else if (menuPage_ == 2) {
        if (KeyPressed(GLFW_KEY_ENTER)) StartNewCampaign();
        if (KeyPressed(GLFW_KEY_BACKSPACE)) menuPage_ = 1;
    } else {
        if (KeyPressed(GLFW_KEY_BACKSPACE) || KeyPressed(GLFW_KEY_ENTER)) menuPage_ = 1;
    }
    // mouse hover sound
    bool overClickable = false;
    if (menuPage_ == 2) overClickable = MouseIn(180, 45, 460, 120) || MouseIn(200, 160, 450, 315) || MouseIn(240, 330, 410, 365);
    else if (menuPage_ == 3 || menuPage_ == 4 || menuPage_ == 6) overClickable = MouseIn(240, 330, 410, 365);
    else if (menuPage_ == 5) overClickable = MouseIn(200, 320, 460, 365);
    else overClickable = MouseIn(200, 30, 485, 360);
    if (mousePressed_) {
        mousePressed_ = false;
        HandleMenuClick();
    }
}

void Game::HandleMenuClick() {
    XY m = mouse_;
    // difficulty panel is visible on every menu page (x 0..140)
    if (m.x >= 0 && m.x <= 145) {
        if (m.y >= 185 && m.y < 212) { ApplyDifficulty(0); PlaySound("select"); return; }
        if (m.y >= 212 && m.y < 250) { ApplyDifficulty(1); PlaySound("select"); return; }
        if (m.y >= 250 && m.y < 290) { ApplyDifficulty(2); PlaySound("select"); return; }
        if (m.y >= 290 && m.y < 330) { ApplyDifficulty(3); PlaySound("select"); return; }
        return;
    }
    if (menuPage_ == 1) {
        if (m.x >= 155 && m.x <= 500) {
            if (m.y < 140) { menuPage_ = 2; PlaySound("select"); }
            else if (m.y < 185) { menuPage_ = 4; PlaySound("select"); }
            else if (m.y < 250) { menuPage_ = 3; PlaySound("select"); }
            else if (m.y < 296) { menuPage_ = 6; PlaySound("select"); }
            else if (m.y < 316) { /* play more games: external link, no-op */ }
        }
        return;
    }
    if (menuPage_ == 2) {
        if (m.x >= 180 && m.x <= 470 && m.y >= 50 && m.y <= 116) {
            PlaySound("select"); StartNewCampaign(); return;
        }
        if (m.x >= 240 && m.x <= 410 && m.y >= 330 && m.y <= 365) { menuPage_ = 1; PlaySound("select"); return; }
        // Original minigame buttons are available from the start (minigames[i]=2 in frame_1).
        int order[6] = { 2, 3, 4, 5, 7, 6 };
        int cy[6] = { 177, 203, 228, 253, 280, 307 };
        for (int k = 0; k < 6; ++k) {
            if (m.x >= 235 && m.x <= 420 && std::abs(m.y - cy[k]) <= 11.5f) {
                int mg = order[k];
                PlaySound("select");
                if (mg == 2) { gameType_ = 2; day_ = 2; StartMode(2, true); }
                else if (mg == 3) { gameType_ = 3; StartMode(3, true); }
                else if (mg == 4) { StartMode(4, true); }
                else if (mg == 5) { StartMode(5, true); }
                else if (mg == 7) { StartMode(7, true); }
                else if (mg == 6) { menuPage_ = 5; startAt_ = true; infiniteDay_ = false; blitz_ = false; }
                return;
            }
        }
        return;
    }
    if (menuPage_ == 3 || menuPage_ == 4) {
        if (m.y >= 325) { menuPage_ = 1; PlaySound("select"); }
        return;
    }
    if (menuPage_ == 6) {
        if (m.x >= 235 && m.x <= 415 && m.y >= 328) { menuPage_ = 1; PlaySound("select"); return; }
        // clickable cheat rows overlay (drawn in DrawMenu): 8 rows from y 100, step 24
        int row = int((m.y - 100) / 24);
        if (m.x >= 170 && m.x <= 480 && row >= 0 && row < 9) {
            switch (row) {
            case 0: godmode_ = !godmode_; break;
            case 1: godammo_ = !godammo_; break;
            case 2: godmoney_ = !godmoney_; break;
            case 3: { for (int i = 0; i < 12; ++i) guns_[i].have = true; } break;
            case 4: godwall_ = !godwall_; wallLvl_ = godwall_ ? 6 : 1; maxHealth_ = wallLvl_ * 100.f; health_ = maxHealth_; break;
            case 5: livingDaylights_ = !livingDaylights_; break;
            case 6: godoctopussy_ = !godoctopussy_; MakeOctopussy(); break;
            case 7: moonraker_ = !moonraker_; break;
            case 8: godfisty_ = !godfisty_; break;
            }
            cheated_ = true;
            PlaySound("reloadFINISH");
        }
        return;
    }
    if (menuPage_ == 5) {
        // bottom-left MAIN MENU / bottom-right PLAY
        if (m.y >= 335 && m.y <= 380 && m.x >= 175 && m.x <= 465) {
            if (m.x < 320) { menuPage_ = 1; PlaySound("select"); }
            else {
                gameType_ = 6; sandboxing_ = true;
                if (startAt_) {
                    gameType_ = 1; day_ = std::max(1, startDay_); // fade will show DAY startDay
                    SetGuys();
                } else if (infiniteDay_) {
                    day_ = std::max(day_, 1); SetGuys();
                    swordNum_ = sbSword_; gunnerNum_ = sbGunner_; jeepNum_ = sbJeep_; termNum_ = sbTerm_;
                    jetNum_ = sbJet_; apacheNum_ = sbApache_; tankNum_ = sbTank_; mechNum_ = sbMech_;
                    planeNum_ = 0; truckNum_ = 0;
                } else if (blitz_) {
                    blitz_ = true; blitzType_ = sbBlitzType_; blitzWait_ = std::max(2, (100 - sbBlitzSpeed_) * 2);
                    SetGuys();
                    swordNum_ = gunnerNum_ = jeepNum_ = termNum_ = jetNum_ = tankNum_ = apacheNum_ = mechNum_ = 0;
                } else {
                    SetGuys(); swordNum_ = gunnerNum_ = 0;
                }
                money_ = sandboxMoney_ ? 999999 : sandboxMoneyStart_;
                wallLvl_ = sandboxWallLvl_; maxHealth_ = 100.f * wallLvl_; health_ = maxHealth_;
                if (sandboxGod_) godmode_ = true;
                PlaySound("select");
                if (startAt_ || blitz_) EnterFade(); else EnterBuy();
            }
            return;
        }
        // wall level input
        if (m.x >= 210 && m.x <= 258 && m.y >= 38 && m.y <= 62) {
            sandboxWallLvl_ = sandboxWallLvl_ % 6 + 1; PlaySound("select"); return;
        }
        // starting money input
        if (m.x >= 376 && m.x <= 470 && m.y >= 39 && m.y <= 63) {
            static int moneyOpts[6] = { 1000, 5000, 10000, 25000, 50000, 100000 };
            int cur = 0; for (int i = 0; i < 6; ++i) if (moneyOpts[i] == sandboxMoneyStart_) cur = i;
            sandboxMoneyStart_ = moneyOpts[(cur + 1) % 6]; PlaySound("select"); return;
        }
        // mode radio buttons
        if (m.y >= 75 && m.y <= 100) {
            if (m.x >= 202 && m.x <= 295) { startAt_ = true; infiniteDay_ = false; blitz_ = false; PlaySound("select"); return; }
            if (m.x >= 296 && m.x <= 381) { startAt_ = false; infiniteDay_ = true; blitz_ = false; PlaySound("select"); return; }
            if (m.x >= 382 && m.x <= 465) { startAt_ = false; infiniteDay_ = false; blitz_ = true; PlaySound("select"); return; }
        }
        if (startAt_) {
            // starting day input (1..40)
            if (m.x >= 266 && m.x <= 322 && m.y >= 149 && m.y <= 173) {
                startDay_ = startDay_ % 40 + 1; PlaySound("select"); return;
            }
        } else if (blitz_) {
            // blitz enemy type + speed
            if (m.x >= 200 && m.x <= 360 && m.y >= 145 && m.y <= 178) {
                sbBlitzType_ = (sbBlitzType_ + 1) % ET_COUNT; PlaySound("select"); return;
            }
            if (m.x >= 360 && m.x <= 470 && m.y >= 145 && m.y <= 178) {
                sbBlitzSpeed_ = (sbBlitzSpeed_ + 10) % 110; PlaySound("select"); return;
            }
        } else if (infiniteDay_) {
            // 8 enemy count steppers: left column swords/jeeps/jets/tanks, right gunners/terms/apaches/mechs
            int* vals[8] = { &sbSword_, &sbJeep_, &sbJet_, &sbTank_, &sbGunner_, &sbTerm_, &sbApache_, &sbMech_ };
            int maxs[8] = { 60, 6, 15, 10, 35, 20, 8, 20 };
            for (int k = 0; k < 8; ++k) {
                int col = k / 4, row = k % 4;
                float bx0 = col == 0 ? 218.f : 324.f;
                float by0 = 119.f + row * 25.f;
                if (m.x >= bx0 - 14 && m.x <= bx0 + 78 && m.y >= by0 - 11 && m.y <= by0 + 11) {
                    int step = (m.x < bx0 + 30) ? -1 : 1;
                    *vals[k] = std::clamp(*vals[k] + step, 0, maxs[k]);
                    PlaySound("select"); return;
                }
            }
        }
        // four checkboxes shared by all modes
        if (m.x >= 188 && m.x <= 316) {
            if (m.y >= 238 && m.y <= 260) { godoctopussy_ = !godoctopussy_; MakeOctopussy(); PlaySound("select"); return; }
            if (m.y >= 261 && m.y <= 280) { sandboxMoney_ = !sandboxMoney_; PlaySound("select"); return; }
            if (m.y >= 281 && m.y <= 300) { sandboxGod_ = !sandboxGod_; godmode_ = sandboxGod_; PlaySound("select"); return; }
            if (m.y >= 301 && m.y <= 321) { godfisty_ = !godfisty_; PlaySound("select"); return; }
        }
        return;
    }
}

void Game::TickFade() {
    fadeTicks_++;
    if (fadeTicks_ > fadeWait_) EnterFight();
}

void Game::TickStats() {
    if (mousePressed_) {
        mousePressed_ = false;
        if (mouse_.y > 340 && mouse_.x > 500) { screen_ = Screen::Menu; }
    }
    if (KeyPressed(GLFW_KEY_ESCAPE)) EnterBuy();
}

// ---------------- buy screen ----------------

static float TowerField(TowerSlot const& t, int stat) {
    return t.v[std::clamp(stat, 0, 3)];
}
static void ApplyTowerUpgrade(TowerSlot& s) {
    // values are stored directly; upgrades modify v[] at purchase time
}

void Game::TickBuy() {
    bool pressedNow = mousePressed_;
    // pause-like overlays are not used here
    if (KeyPressed(GLFW_KEY_ESCAPE)) { EnterMenu(); return; }
    if (mousePressed_ && MouseIn(610, 360, 645, 393)) {
        mousePressed_ = false;
        masterVolume_ = masterVolume_ > 0.5 ? 0.0 : 1.0;
        SetMasterVolume(float(masterVolume_));
        return;
    }
    if (helpOpen_ && mousePressed_) { helpOpen_ = false; mousePressed_ = false; return; }
    if (KeyPressed(GLFW_KEY_ENTER) || KeyPressed(GLFW_KEY_SPACE)) {
        if (menuPage_ == 6) { EnterMenu(); return; }
    }
    // determine hover slot
    int hover = -1;
    for (int i = 0; i < twrSlots_; ++i) {
        if (std::fabs(mouse_.x - slots_[i].x) < 35.f && std::fabs(mouse_.y + 30.f - slots_[i].y) < 18.f) { hover = i; break; }
    }
    buyHoverSlot_ = hover;
    // weapon/tower grid hit tests
    int btnHit = -1; bool btn13 = false, btn14 = false, doneHit = false, upgradeBuyHit = false, upgradeHit = false;
    int hitUp = -1;
    buyHoverUp_ = -1;
    if (!buyDragging_) {
        static const float bx[4] = { 212.9f, 272.9f, 332.9f, 392.9f };
        static const float by[3] = { 99.85f, 149.85f, 199.85f };
        for (int r = 0; r < 3; ++r) for (int c = 0; c < 4; ++c) {
            if (std::fabs(mouse_.x - bx[c]) < 25.f && std::fabs(mouse_.y - by[r]) < 18.5f) btnHit = r * 4 + c + 1;
        }
        btn13 = mouse_.x >= 23.f && mouse_.x <= 97.f && mouse_.y >= 287.f && mouse_.y <= 344.f;
        btn14 = mouse_.x >= 102.f && mouse_.x <= 157.f && mouse_.y >= 301.f && mouse_.y <= 344.f;
        doneHit = mouse_.x >= 18.f && mouse_.x <= 170.f && mouse_.y >= 356.f && mouse_.y <= 390.f;
        // upgrade rows / buy button within info panel (live BUY button sits at x363..414, y352..373)
        static const float uy[3] = { 275.f, 296.5f, 317.f };
        for (int u = 0; u < 3; ++u) if (mouse_.x >= 200 && mouse_.x <= 402 && std::fabs(mouse_.y - uy[u]) < 10.f) hitUp = u;
        upgradeBuyHit = mouse_.x >= 360 && mouse_.x <= 417 && mouse_.y >= 349 && mouse_.y <= 376;
    }
    // left house-service buttons (gunman / repairman / wall / house repair)
    if (!buyDragging_ && mousePressed_ && mouse_.x >= 96.f && mouse_.x <= 156.f && mouse_.y >= 70.f && mouse_.y <= 285.f) {
        mousePressed_ = false;
        if (mouse_.y < 124.f) {
            if (money_ >= gunmanCost_) { GiveMoney(-gunmanCost_); gunmen_++; gunmanCost_ += gunmanCostInc_; PlaySound("buyshit", 0.8f); }
            else PlaySound("beep", 0.6f);
        } else if (mouse_.y < 173.f) {
            if (money_ >= repairmanCost_) { GiveMoney(-repairmanCost_); repairmen_++; repairmanCost_ += repairmanCostInc_; PlaySound("buyshit", 0.8f); }
            else PlaySound("beep", 0.6f);
        } else if (mouse_.y < 224.f) {
            if (wallLvl_ < wallMax_ && money_ >= wallCost_) {
                PlaySound("buyshit", 0.8f);
                wallLvl_++;
                float dmg = maxHealth_ - health_;
                maxHealth_ = wallLvl_ * 100.f;
                health_ = maxHealth_ - dmg;
                GiveMoney(-wallCost_);
                if (wallLvl_ < wallMax_) wallCost_ = int(std::round(wallCost_ * 2.5f));
                SaveGame();
            } else PlaySound("beep", 0.6f);
        } else {
            if (money_ >= 100 && health_ < maxHealth_) {
                health_ = std::min(maxHealth_, health_ + 50.f);
                GiveMoney(-100);
                PlaySound("buyshit", 0.8f);
            } else PlaySound("beep", 0.6f);
        }
        return;
    }
    // selecting a tower slot
    if (!buyDragging_ && mousePressed_ && hover >= 0 && slots_[hover].frame != 0) {
        buySelIsTower_ = true; buySelSlot_ = hover; buySelGun_ = slots_[hover].frame; buyTowerTab_ = true;
        PlaySound("select");
        mousePressed_ = false;
    }
    // tab switching
    if (!buyDragging_ && mousePressed_ && mouse_.y >= 42 && mouse_.y <= 72 && mouse_.x >= 200 && mouse_.x <= 430) {
        bool towers = mouse_.x < 328.f;
        if (buyTowerTab_ != towers) {
            buyTowerTab_ = towers; buySelIsTower_ = false; buySelSlot_ = -1;
            if (towers) { buySelGun_ = 0; } else { buySelGun_ = curGun_; }
            PlaySound("select");
        }
        mousePressed_ = false;
    }
    // grid button click
    if (!buyDragging_ && mousePressed_ && btnHit >= 1) {
        mousePressed_ = false;
        if (!buyTowerTab_) {
            int wi = -1;
            // weapon grid follows the original frame_6 weapon list (shotgun before scar).
            static int orderScreen[12] = { 0, 1, 3, 2, 4, 5, 6, 7, 8, 9, 10, 11 };
            wi = orderScreen[btnHit - 1];
            buySelIsTower_ = false; buySelSlot_ = -1; buySelGun_ = wi; gunBuySelWeapon_ = wi;
            if (guns_[wi].have) {
                if (gun2_ == 12) { /* source sets gun2 = gun1 only when buying; dragging can still swap */ }
                buyDragging_ = true; buyDragHasTower_ = true; buyDragGun_ = wi;
                buyDragX_ = mouse_.x; buyDragY_ = mouse_.y;
            }
            PlaySound("select");
        } else {
            static int tmap[12] = { 2, 4, 3, 1, 5, 6, 7, 0, 0, 0, 0, 0 }; // button1..7 -> tower frame ids
            int tf = tmap[btnHit - 1];
            if (tf > 0) {
                buySelIsTower_ = false; buySelSlot_ = -1; buySelGun_ = tf;
                PlaySound("select");
            }
        }
    }
    // loadout buttons
    if (!buyDragging_ && mousePressed_ && (btn13 || btn14)) {
        mousePressed_ = false;
        bool is14 = btn14;
        int w = is14 ? gun2_ : gun1_;
        if (w < 12 && guns_[w].have) {
            buyDragging_ = true; buyDragHasTower_ = true; buyDragGun_ = w;
            buyDragX_ = mouse_.x; buyDragY_ = mouse_.y;
            buySelIsTower_ = false; buySelGun_ = w;
            buyLastWeaponIdx_ = is14 ? 1 : 0;
            PlaySound("select");
        } else if (is14 && gun2_ >= 12) {
            // empty second slot: source does nothing when clicked without dragging
            PlaySound("beep");
        }
    }
    // upgrade click
    if (!buyDragging_ && mousePressed_ && hitUp >= 0) {
        mousePressed_ = false;
        int u = hitUp;
        bool can = false;
        if (!buySelIsTower_) {
            GunDef& g = guns_[buySelGun_ < 12 ? buySelGun_ : 0];
            float val = 0.f;
            switch (g.up[u].key) { case GK_MAXAMMO: val = g.maxAmmo; break; case GK_ACC: val = g.acc; break; case GK_RELOAD: val = g.reload; break;
            case GK_SHOTS: val = g.shots; break; case GK_DMG: val = g.dmg; break; case GK_SPREAD: val = g.spread; break; case GK_WAIT: val = g.wait; break; case GK_RAD: val = g.rad; break;
            case GK_RELOADTO: val = g.reloadTo; break; default: break; }
            can = g.have && val < g.up[u].maxv - 0.0001f && money_ >= int(g.up[u].cost);
            if (can) {
                GiveMoney(-int(g.up[u].cost));
                switch (g.up[u].key) {
                case GK_MAXAMMO: g.maxAmmo += g.up[u].inc; break; case GK_ACC: g.acc += g.up[u].inc; break; case GK_RELOAD: g.reload += g.up[u].inc; break;
                case GK_SHOTS: g.shots += g.up[u].inc; break; case GK_DMG: g.dmg += g.up[u].inc; break; case GK_SPREAD: g.spread += g.up[u].inc; break;
                case GK_WAIT: g.wait += g.up[u].inc; break; case GK_RAD: g.rad += g.up[u].inc; break;
                case GK_RELOADTO: g.reloadTo += g.up[u].inc; break; default: break;
                }
                g.up[u].cost = std::round(g.up[u].cost * 0.1f * 1.2f) * 10.f;
                if (!reloading_) ammo_[gunOut_ - 1] = g.maxAmmo;
                PlaySound("buyshit");
            }
        } else if (buySelSlot_ >= 0 && buySelSlot_ < twrSlots_) {
            TowerSlot& s = slots_[buySelSlot_];
            auto const& td = kTower[std::clamp(s.frame, 0, 7)];
            can = td.upKey[u] != 0 && s.v[u] < td.maxv[u] - 0.0001f && money_ >= s.upCost[u];
            if (can) {
                GiveMoney(-s.upCost[u]);
                s.spent += s.upCost[u];
                s.v[u] += td.upInc[u];
                s.upCost[u] = int(std::round(s.upCost[u] * 0.1f * 1.2f) * 10);
                FindShield();
                PlaySound("buyshit");
            }
        }
        if (!can) PlaySound("beep");
    }
    // info BUY / SELL button
    if (!buyDragging_ && mousePressed_ && upgradeBuyHit) {
        mousePressed_ = false;
        if (buyTowerTab_ && buySelIsTower_ && buySelSlot_ >= 0) {
            // sell selected tower (90% refund)
            TowerSlot& s = slots_[buySelSlot_];
            GiveMoney(int(std::round(s.spent * 0.9f)));
            s = TowerSlot{}; s.index = buySelSlot_; s.x = kSlotPos[s.index].x; s.y = kSlotPos[s.index].y; s.scale = kSlotScale[s.index];
            buySelSlot_ = -1; buySelIsTower_ = false; PlaySound("buyshit"); FindShield();
        } else if (!buyTowerTab_) {
            GunDef& g = guns_[buySelGun_ < 12 ? buySelGun_ : 0];
            if (!g.have && money_ >= g.cost) {
                GiveMoney(-g.cost);
                g.have = true;
                // new gun becomes primary, old primary moves to secondary
                int old1 = gun1_;
                gun2_ = old1; ammo_[1] = guns_[old1].maxAmmo;
                gun1_ = buySelGun_; curGun_ = gun1_; gunOut_ = 1; ammo_[0] = g.maxAmmo;
                reloading_ = false; reloadProg_ = 0.f; g.reloadProg = 0.f;
                if (gunNoob_) { gunNoob_ = false; helpOpen_ = true; helpT_ = 1.f; helpPage_ = 2; }
                PlaySound("gunbuy");
                SaveGame();
            } else if (g.have && money_ >= 0) {
                buyDragging_ = true; buyDragHasTower_ = true; buyDragGun_ = buySelGun_; buyDragX_ = mouse_.x; buyDragY_ = mouse_.y; buyLastWeaponIdx_ = 0;
            }
        } else if (buyTowerTab_) {
            int tf = buySelGun_;
            if (tf >= 1 && tf <= 7 && money_ >= kTower[tf].cost) {
                buyDragging_ = true; buyDragHasTower_ = true; buyDragGun_ = tf; buyDragX_ = mouse_.x; buyDragY_ = mouse_.y;
                if (towerNoob_) { towerNoob_ = false; slotHelpPending_ = true; }
            } else if (tf >= 1 && tf <= 7) PlaySound("beep");
        }
    }
    // done button
    if (!buyDragging_ && mousePressed_ && doneHit) {
        mousePressed_ = false;
        if (buySelIsTower_ && buySelSlot_ >= 0) {
            // source has no separate sell button in our overlay: info button acts as sell; Done proceeds
        }
        PlaySound("buyshit");
        NextCampaignDay();
        return;
    }
    // cursor-carried item: click once to pick it up, click a target to place it
    if (buyDragging_) {
        buyDragX_ = mouse_.x; buyDragY_ = mouse_.y;
        if (mousePressed_) {
            mousePressed_ = false;
            bool placed = false;
            if (buyTowerTab_) {
                if (buyHoverSlot_ >= 0) {
                    int i = buyHoverSlot_;
                    int cost = kTower[buyDragGun_].cost;
                    if (slots_[i].frame == 0 && money_ >= cost) {
                        GiveMoney(-cost);
                        TowerSlot& s = slots_[i];
                        s = TowerSlot{}; s.index = i; s.x = kSlotPos[i].x; s.y = kSlotPos[i].y; s.scale = kSlotScale[i];
                        s.frame = s.type = buyDragGun_; s.spent = cost;
                        for (int u = 0; u < 3; ++u) {
                            s.v[u] = kTower[s.frame].init[u];
                            s.upCost[u] = int(kTower[s.frame].upCost[u]);
                        }
                        buySelIsTower_ = true; buySelSlot_ = i; buySelGun_ = s.frame;
                        placed = true; PlaySound("gunbuy"); FindShield(); SaveGame();
                        if (slotHelpPending_) { helpOpen_ = true; helpT_ = 1.f; helpPage_ = 0; slotHelpPending_ = false; }
                    } else PlaySound("beep");
                }
            } else {
                // weapon payload dropped on gun slots or a tower slot
                if (mouse_.x >= 23.f && mouse_.x <= 97.f && mouse_.y >= 287.f && mouse_.y <= 344.f) {
                    int w = buyDragGun_;
                    if (w == gun2_) { gun2_ = gun1_; ammo_[1] = guns_[gun2_].maxAmmo; }
                    gun1_ = w; curGun_ = gun1_; gunOut_ = 1; ammo_[0] = guns_[gun1_].maxAmmo;
                    placed = true; PlaySound("select"); SaveGame();
                } else if (mouse_.x >= 102.f && mouse_.x <= 157.f && mouse_.y >= 301.f && mouse_.y <= 344.f) {
                    int w = buyDragGun_;
                    if (!(w == gun1_ && gun2_ == 12)) {
                        if (w == gun1_) { gun1_ = gun2_; curGun_ = gun2_; gunOut_ = 1; ammo_[0] = guns_[gun1_].maxAmmo; }
                        gun2_ = w; ammo_[1] = guns_[gun2_].maxAmmo;
                        placed = true; PlaySound("select"); SaveGame();
                    }
                } else if (buyHoverSlot_ >= 0 && slots_[buyHoverSlot_].frame != 0) {
                    PlaySound("beep");
                }
            }
            if (!(buyTowerTab_ && !placed && buyHoverSlot_ < 0 && false)) { buyDragging_ = false; }
        }
    }
    // original shelf hover/press spring (frame_6 onEnterFrame runs at the same 32 Hz tick rate):
    // hover target 200, held down 160, otherwise 100; velocity carries the overshoot.
    if (!mouseDown_) { for (int i = 0; i < 12; ++i) buyBtnDown_[i] = false; }
    else if (pressedNow && btnHit >= 1) buyBtnDown_[btnHit - 1] = true;
    for (int i = 0; i < 12; ++i) {
        float ts = 100.f;
        if (!buyDragging_ && btnHit == i + 1) ts = buyBtnDown_[i] ? 160.f : 200.f;
        buyBtnVel_[i] += (ts - buyBtnScale_[i]) * 0.7f;
        buyBtnScale_[i] += buyBtnVel_[i];
        buyBtnVel_[i] *= 0.3f;
    }
    if (mousePressed_ && !pressOverride_) mousePressed_ = false;
}

// ===========================================================================
// fight simulation
// ===========================================================================

Enemy* Game::GetEnemy(int type, int idx) {
    if (idx < 0) return nullptr;
    for (auto& e : enemies_) if (e.type == type && e.idx == idx) return &e;
    return nullptr;
}

void Game::GiveMoney(int amt) {
    if (godmoney_ || sandboxMoney_) money_ = 999999;
    else money_ += amt;
    if (dayGo_) earnedMoney_ += amt;
}

void Game::GiveAmmo(float amt) {
    int slot = std::clamp(gunOut_ - 1, 0, 1);
    if (dead_) ammo_[slot] = guns_[std::clamp(curGun_, 0, 11)].maxAmmo;
    else ammo_[slot] = amt;
    if (godammo_) ammo_[slot] = guns_[std::clamp(curGun_, 0, 11)].maxAmmo;
    if (ammo_[slot] < 0.f) ammo_[slot] = 0.f;
}

void Game::DmgHouse(float amt) {
    amt *= shieldMod_;
    if (!dead_) {
        if (!godmode_ && !sandboxGod_) {
            health_ -= amt;
            dmgtaken_ += amt;
        }
        if (health_ < 1.f) {
            health_ = 0.f;
            if (gameType_ == 4 && zminutes_ * 60 + zseconds_ >= ztarget_) {
                YouWin();
            } else {
                YouDead();
            }
            for (auto& e : enemies_) if (e.type == ET_GUNNER) { e.action = 4; e.clip = 2; e.frame = 140 + RandInt(0, 35); }
        }
        if (health_ > maxHealth_) health_ = maxHealth_;
    }
}

void Game::RepairHouse(float amt) {
    if (godmode_ || sandboxGod_) return;
    health_ -= amt;
    dmgtaken_ += amt;
    if (health_ < 1.f) { health_ = 0.f; YouDead(); }
    if (health_ > maxHealth_) health_ = maxHealth_;
}

void Game::GunSwitch() {
    if (reloading_) { guns_[curGun_].reloadProg = reloadProg_; }
    if (gunOut_ == 1) {
        if (gun2_ >= 12 || !guns_[gun2_].have) return;
        gunOut_ = 2; curGun_ = gun2_;
    } else {
        gunOut_ = 1; curGun_ = gun1_;
    }
    reloading_ = false;
    GiveAmmo(ammo_[gunOut_ - 1]);
    GunDef& g = guns_[curGun_];
    if (ammo_[gunOut_ - 1] < 1.f) StartReload();
    if (g.reloadProg > 0.f) {
        reloadProg_ = g.reloadProg;
        // source calls reload() after restoring; keeps progress
        int saveOut = gunOut_;
        StartReload();
        (void)saveOut;
    }
}

void Game::StartReload() {
    autofiring_ = false; redicleTrot_ = 0.f;
    GunDef& g = guns_[curGun_];
    if (std::strcmp(g.name, "chainsaw") == 0) return;
    reloadProg_ = guns_[curGun_].reloadProg;
    if (std::strcmp(g.name, "shotgun") != 0 && std::strcmp(g.name, "quaker") != 0) {
        if (std::strcmp(g.name, "minigun") == 0) PlaySound("minireloadSTART", 0.7f);
        else PlaySound("reloadSTART", 0.75f);
    } else {
        g.reloadNum = (curGun_ == 10) ? 50 : 60; // reloadbuff: quaker 50, shotgun 60
    }
    reloading_ = true;
}

void Game::SpawnProjectile(Projectile p) { projectiles_.push_back(p); }

void Game::SpawnEnemy(int type, bool reset) {
    Enemy e; e.type = type; e.idx = enemyCount_[type]; enemyCount_[type]++;
    enemies_.push_back(e);
    if (reset) ResetEnemy(enemies_.back());
    else { enemies_.back().clip = 0; enemies_.back().frame = kClips[type][0].start; }
}

void Game::ResetEnemy(Enemy& e) {
    int t = e.type;
    e.wallbuff = 0.f; e.action = 0; e.clip = 0; e.frame = 0; e.animDone = false; e.sat = false; e.onFire = false;
    e.xspeed = e.yspeed = e.rot = 0.f; e.hnum = e.hspeed = e.hamt = 0.f; e.anum = 0.f; e.alpha = 1.f; e.alphaTicks = 0;
    e.fadeWait = 0; e.fadenum = 0; e.wait = 0; e.going = false; e.sounded = false; e.deathT = 0.f; e.dir = 0; e.flameShotTicks = 0;
    float wallY = 240.f, wallX = 452.45f, wh = 116.f;
    switch (t) {
    case ET_SWORD: {
        e.x = float(RandInt(0, 600)) - 650.f; e.y = RandF(240.f, 356.f);
        e.frame = 1 + RandInt(0, 18);
        e.maxSpeed = RandF(1.3f, 1.8f); e.minSpeed = 0.4f;
        e.tx = 450.f + (e.y - 240.f) * 0.5f - 20.f;
        e.health = (gameType_ == 3) ? 35.f : ((gameType_ == 4 || gameType_ == 5) ? 1.f : 2.f);
        if (gameType_ == 3) { if (spartanNum_ > 299) e.x = 99999.f; else spartanNum_++; e.minSpeed = 0.8f; }
        if (gameType_ == 5) { e.x = -50.f; e.maxSpeed = 2.f; e.y = 375.f - 7.5f; e.tx = 450.f + (e.y - 240.f) * 0.5f - 20.f; }
        e.speed = e.maxSpeed;
        break;
    }
    case ET_GUNNER:
        e.x = float(RandInt(0, 600)) - 650.f; e.y = RandF(240.f, 240.f + wh);
        e.wallbuff = (gameType_ == 2) ? 10.f : float(RandInt(40, 90));
        e.tx = wallX + (e.y - wallY) * 0.5f - e.wallbuff;
        e.frame = RandInt(0, 12);
        e.maxSpeed = RandF(1.6f, 2.1f); e.minSpeed = 0.4f; e.speed = e.maxSpeed; e.health = 4.f;
        break;
    case ET_JEEP:
        e.x = float(RandInt(0, 1200)) - 1700.f; e.y = RandF(240.f, 240.f + wh);
        e.wallbuff = float(RandInt(270, 370));
        e.tx = wallX + (e.y - wallY) * 0.5f - e.wallbuff;
        e.frame = 0; e.maxSpeed = RandF(4.6f, 6.6f); e.minSpeed = 1.f; e.speed = e.maxSpeed * 1.5f; e.health = 12.f;
        if (gameType_ == 7) {
            e.health = 5.f;
            e.tx = 800.f; e.y = RandF(240.f, 360.f); e.x = float(RandInt(0, 700)) - 750.f;
            e.dir = RandInt(0, 2);
            if (e.dir == 1) { e.speed = -e.speed; e.tx = -100.f; e.x = float(RandInt(0, 700)) + 1400.f; }
            if (e.badGuy) { /* tinted red */ }
        }
        break;
    case ET_TERM:
        e.x = float(RandInt(0, 300)) - 350.f; e.y = RandF(240.f, 240.f + wh);
        e.wallbuff = (gameType_ == 2) ? 10.f : 50.f;
        e.tx = wallX + (e.y - wallY) * 0.5f - e.wallbuff;
        e.frame = RandInt(0, 40); e.maxSpeed = RandF(0.9f, 1.0f); e.minSpeed = 0.5f; e.speed = e.maxSpeed; e.health = 55.f;
        break;
    case ET_TANK:
        e.x = float(RandInt(0, 400)) - 600.f; e.y = RandF(240.f, 240.f + wh);
        e.wallbuff = float(RandInt(350, 450));
        e.tx = wallX + (e.y - wallY) * 0.5f - e.wallbuff;
        e.frame = 0; e.maxSpeed = 2.f; e.minSpeed = 0.5f; e.speed = e.maxSpeed; e.health = 220.f;
        break;
    case ET_TRUCK:
        e.x = -500.f; e.y = RandF(240.f, 240.f + wh); e.wallbuff = 70.f; e.wait = 0; e.going = false;
        e.tx = wallX + (e.y - wallY) * 0.5f - e.wallbuff;
        e.frame = 0; e.maxSpeed = 12.f; e.minSpeed = 0.5f; e.speed = e.maxSpeed; e.health = 6.f;
        break;
    case ET_JET:
        e.x = float(RandInt(0, 2000)) - 2300.f; e.y = RandF(150.f, 250.f);
        e.tx = RandF(140.f, 260.f);
        e.frame = RandInt(0, 45); e.maxSpeed = 3.f; e.minSpeed = 0.5f; e.speed = 3.f; e.amax = 40.f;
        e.hspeed = RandF(0.05f, 0.1f); e.hnum = RandF(0.f, 2.f * kPi); e.hamt = RandF(0.05f, 0.35f);
        e.yspeed = 0; e.xspeed = 0; e.health = 10.f; e.alpha = 1.f;
        break;
    case ET_APACHE:
        e.x = float(RandInt(0, 900)) - 1200.f; e.y = RandF(90.f, 150.f);
        e.tx = RandF(40.f, 180.f);
        e.frame = 0; e.maxSpeed = 5.f; e.minSpeed = 0.5f; e.speed = 5.f; e.amax = 80.f;
        e.hspeed = RandF(0.01f, 0.02f); e.hnum = RandF(0.f, 2.f * kPi); e.hamt = RandF(0.01f, 0.21f);
        e.health = 30.f; e.alpha = 1.f;
        break;
    case ET_MECH:
        e.x = -100.f - float(RandInt(0, 300)); e.y = RandF(240.f, 240.f + wh) - 30.f;
        e.frame = RandInt(1, 82); e.speed = 0.f; e.maxSpeed = 1.3f; e.minSpeed = 0.5f;
        e.health = 400.f; e.alpha = 1.f; e.fadeWait = 100; e.fadenum = 0; e.anum = 0.f;
        break;
    default:
        e.x = -100.f; e.y = 300.f; e.tx = 500.f; e.speed = 2.f; e.maxSpeed = 2.f; e.health = 10.f;
        break;
    }
    if (t != ET_SWORD && t != ET_GUNNER && t != ET_MECH && t != ET_JET && t != ET_APACHE) e.clip = 0;
    else e.clip = 0;
}

void Game::RespawnEnemy(Enemy& e) {
    ResetEnemy(e);
}

void Game::MeleeSwing(Enemy& e) {
    if (e.action == 0) {
        if (e.x > e.tx) { e.action = 1; e.clip = 1; e.frame = kClips[e.type][1].start; e.animDone = false; }
    }
}

void Game::TickEnemyAnim(Enemy& e) {
    int t = e.type;
    auto r = kClips[t][std::clamp(e.clip, 0, 6)];
    if (e.frame < r.start || e.frame >= r.end) e.frame = r.start;
    e.frame++;
    // clip completion
    int oldClip = e.clip;
    if (e.frame >= r.end) {
        if (oldClip == 0 || oldClip == 1 || oldClip == 6) {
            e.frame = r.start;
        } else if (oldClip == 4 || oldClip == 5) {
            // recovery from fall / fallback
            if (e.action != 4) {
                e.action = 0; e.clip = 0; e.frame = 0;
                if (t == ET_SWORD) { if (oldClip == 5) e.x += 20.f; }
                else if (t == ET_GUNNER) { if (oldClip == 5) e.x -= 3.f; else e.x += 45.f; }
            }
        } else if (oldClip == 2 || oldClip == 3) {
            if (t == ET_SWORD || t == ET_GUNNER || t == ET_JEEP || t == ET_TANK || t == ET_TERM || t == ET_APACHE) {
                RespawnEnemy(e);
                return;
            } else if (t == ET_MECH) {
                if (e.alpha <= 0.02f) { RespawnEnemy(e); return; }
            } else if (t == ET_TRUCK) {
                RespawnEnemy(e);
                return;
            } else if (t == ET_JET) {
                // stays dead and falls until y < -50
            }
        }
    }
    // events
    if (e.action == 4) {
        if (t == ET_JET && !e.animDone && e.frame >= 46) {
            e.animDone = true;
            Effect fx; fx.kind = 2; fx.x = e.x; fx.y = e.y; effects_.push_back(fx);
            PlaySound("explosion", 0.7f);
        }
        if (t == ET_MECH && !e.animDone && e.frame >= 86) { e.animDone = true; PlaySound("mushroom", 0.8f); }
        if (t == ET_TRUCK && !e.animDone && e.frame >= 9) {
            e.animDone = true;
            Effect fx; fx.kind = 2; fx.x = e.x; fx.y = e.y; effects_.push_back(fx);
            PlaySound("explosion", 0.8f);
        }
        return;
    }
    if (e.clip == 1) {
        if (t == ET_SWORD && e.frame == 36) {
            DmgHouse(gameType_ == 3 ? 5.f : 1.f);
            PlaySound("clang", 0.7f);
        } else if (t == ET_GUNNER && e.frame == 206) {
            DmgHouse(2.f); PlaySound("gunsound", 0.7f);
            Effect mf; mf.kind = 11; mf.x = e.x + 11.f; mf.y = e.y - 5.f; mf.alpha = 0.95f; mf.param = 0.5f; mf.rot = 90.f;
            effects_.push_back(mf);
        } else if (t == ET_JEEP) {
            if (e.frame == 3) PlaySound("jeepfire", 0.6f);
            if (e.frame == 6 || e.frame == 10 || e.frame == 14) DmgHouse(2.f);
        } else if (t == ET_TERM && e.frame == 160) {
            DmgHouse(1.f);
        } else if (t == ET_TANK && e.frame == 43) {
            DmgHouse(30.f); PlaySound("tankshot", 0.8f);
        } else if (t == ET_TRUCK && e.frame >= 8) {
            DmgHouse(100.f);
            e.action = 4; e.clip = 3; e.frame = 9;
            shaking_ = true; shake_ = 15.f;
            e.xspeed = -4.f;
            PlaySound("grenblow", 1.f);
        }
    }
}

void Game::EnemyHit(int type, int idx, float amt, bool allowScale) {
    Enemy* e = GetEnemy(type, idx);
    if (!e || e->action == 4) return;
    e->health -= amt * (allowScale ? diffDmg_ : 1.f);
    if (e->health <= 0.f) {
        bool wasWalk = e->action == 0;
        if (gameType_ == 3) {
            spartansKilled_++;
            if (spartansKilled_ > 299 && !dead_) { spartansKilled_ = 300; YouWin(); }
        }
        e->action = 4;
        e->clip = wasWalk ? 3 : 2;
        e->frame = kClips[type][e->clip].start;
        e->animDone = false;
        if (gameType_ == 5) {
            bool highest = true;
            for (auto const& o : enemies_) {
                if (&o == e || o.type != ET_SWORD || o.action == 4 || o.remove) continue;
                if (o.x > e->x) { highest = false; break; }
            }
            if (highest) {
                static int codes[17] = { 65, 0, 68, 0, 70, 71, 0, 74, 0, 76, 0, 79, 80, 0, 84, 0, 87 };
                int idx = std::clamp((e->flameShotTicks - 65), 0, 16);
                int code = codes[idx]; if (code == 0) code = 68;
                char sb[16]; std::snprintf(sb, sizeof(sb), "piano%d", (code == 65 ? 0 : code == 68 ? 4 : code == 70 ? 5 : code == 71 ? 7 : code == 74 ? 11 : code == 76 ? 14 : 80));
                PlaySound(sb, 0.8f);
                musicHits_++;
            } else {
                PlaySound("pianofuckup0", 0.7f);
                DmgHouse(10.f);
            }
            if (e->going && !dead_) {
                int pct = musicShots_ > 0 ? int(std::floor(float(musicHits_) / float(musicShots_) * 100.f)) : 0;
                victoryScore_ = std::to_string(pct) + "%";
                YouWin();
            }
        } else if (!dead_) {
            GiveMoney(int(std::round(kEnemyTypes[type].money * diffMoney_)));
        }
        if (e->onFire) e->onFire = false;
    }
}

void Game::KillEnemy(Enemy& e, bool boom) {
    if (e.action == 4) return;
    bool wasWalk = e.action == 0;
    e.action = 4;
    e.clip = wasWalk ? 3 : 2;
    e.frame = kClips[e.type][e.clip].start;
    e.animDone = false;
    e.onFire = false;
}

void Game::EnemyBoomHit(int type, int idx, float amt, int srcType, float sx, float sy, float rad) {
    Enemy* e = GetEnemy(type, idx);
    if (!e || e->action == 4) return;
    e->health -= amt;
    if (type == ET_TERM && e->action == 0) { e->action = 2; e->clip = 4; e->frame = kClips[type][4].start; }
    if (type == ET_SWORD || type == ET_GUNNER) {
        if (e->health <= 0.f) {
            // gore particles (frame_3 enemyboomhit): bitbody0/1, bitleg0/1, bitspartan + bitblood pool
            auto addGore = [&](int sid, float vx, float vy, float rotSp) {
                Effect g; g.kind = 8; g.texId = sid; g.x = e->x; g.y = e->y; g.groundY = e->y + 10.f;
                g.vx = (e->x - sx) * 0.1f + RandF(-1.f, 1.f); g.vy = vy; g.rotSpeed = rotSp; g.grav = 0.2f;
                effects_.push_back(g);
            };
            addGore(RandInt(0, 2) == 0 ? 473 : 475, 0.f, RandF(-5.f, -2.f), RandF(-10.f, 10.f));
            addGore(RandInt(0, 2) == 0 ? 469 : 467, 0.f, RandF(-5.f, -2.f), RandF(-10.f, 10.f));
            if (gameType_ == 3) addGore(675, 0.f, RandF(-5.f, -2.f), RandF(-10.f, 10.f));
            Effect bl; bl.kind = 9; bl.x = e->x + 2.f; bl.y = e->y + 11.f; bl.groundY = bl.y; bl.alpha = RandF(0.5f, 1.f);
            effects_.push_back(bl);
            if (!dead_) GiveMoney(kEnemyTypes[type].money); // enemyboomhit uses raw money (no diffmoney)
            if (gameType_ == 3) { spartansKilled_++; if (spartansKilled_ > 299 && !dead_) YouWin(); }
        }
        if (e->action == 0 || e->action == 1) {
            if (e->x > sx && e->action != 1) { e->action = 2; e->clip = 4; }
            else { e->action = 3; e->clip = 5; }
            e->frame = kClips[type][e->clip].start;
        }
        if (e->health <= 0.f) {
            e->action = 4; e->clip = (e->clip == 5) ? 3 : 2; e->frame = kClips[type][e->clip].start;
            e->onFire = false;
        }
    } else if (e->health <= 0.f) {
        bool wasWalk = e->action == 0;
        e->action = 4; e->clip = wasWalk ? 3 : 2; e->frame = kClips[type][e->clip].start; e->animDone = false; e->onFire = false;
        if (!dead_) {
            if (gameType_ == 7) {
                Effect fx; fx.kind = 6; fx.x = e->x; fx.y = e->y - 20.f; fx.param = e->badGuy ? -100.f : 100.f; fx.alpha = 1.f;
                effects_.push_back(fx);
                if (e->badGuy) { GiveMoney(-kEnemyTypes[type].money); PlaySound("fist", 0.5f); }
                else { GiveMoney(kEnemyTypes[type].money); pendingBadJeeps_++; }
            } else {
                GiveMoney(kEnemyTypes[type].money); // enemyboomhit raw money
            }
        }
    }
}

void Game::FireGun() {
    GunDef& g = guns_[curGun_];
    int gi = curGun_;
    float mx = mouse_.x, my = mouse_.y;
    auto addHit = [&](XY p, bool blood) {
        Effect fx; fx.kind = blood ? 1 : 0; fx.x = p.x; fx.y = p.y; fx.param = blood ? 0.15f : 0.2f; effects_.push_back(fx);
    };
    if (g.bullets) {
        if (std::strcmp(g.name, "chainsaw") == 0) {
            // chainsaw sweeps every enemy around the cursor; hitTest handles all
            HitTest(mx, my, false);
        } else {
            float ran = Rnd() * 100.f;
            float kickmod = redicleSize_ * 0.3f;
            float acc = 3.f - g.acc;
            float hx = mx + std::sin(ran) * acc * kickmod * Rnd();
            float hy = my + std::cos(ran) * acc * kickmod * Rnd();
            redicleSize_ += acc * 60.f;
            HitTest(hx, hy, false);
        }
    } else {
        if (gi == 3 || gi == 4) { // shotgun / dao12
            HitTest(mx, my, false);
            float acc = 3.f - g.acc;
            int n = int(g.shots);
            for (int p = 0; p < n; ++p) {
                float ran = Rnd() * 100.f;
                float hx = mx + std::sin(ran) * g.spread * Rnd();
                float hy = my + std::cos(ran) * g.spread * Rnd();
                HitTest(hx, hy, false);
            }
            redicleSize_ += acc * 60.f;
        } else if (gi == 5) { // flamer
            float ran = Rnd() * 100.f;
            float kickmod = redicleSize_ * 0.3f;
            float acc = 3.f - g.acc;
            float hx = mx + std::sin(ran) * acc * kickmod * Rnd();
            float hy = my + std::cos(ran) * acc * kickmod * Rnd();
            redicleSize_ += g.acc * 60.f;
            HitTest(hx, hy, true);
            Effect fx; fx.kind = 3; fx.x = hx; fx.y = hy; effects_.push_back(fx);
            PlaySound("flamesound", 0.6f);
        } else if (gi == 8) { // grenade projectile
            Projectile p; p.kind = 1;
            p.x = 680.f; p.y = 230.f;
            p.speed = (680.f - mx) / 28.f; // xspeed stored in speed
            p.dmg = (230.f - my) / 40.f + 12.f; // yspeed
            p.rad = std::max(my, 230.f);       // ground
            p.tx = g.dmg; p.ty = g.rad;
            p.lastX = 680.f; p.lastY = 230.f;
            SpawnProjectile(p);
            PlaySound("gren", 0.8f);
            GiveAmmo(ammo_[gunOut_ - 1] - 1.f);
            if (ammo_[gunOut_ - 1] < 1.f) StartReload();
            shotsFired_++;
            return;
        } else if (gi == 9) { // satellite
            float x = std::min(mx, 500.f), y = std::max(my, 220.f);
            Projectile p; p.kind = 4; p.x = x; p.y = y; p.ticks = 0; p.dmg = g.dmg; p.rad = g.rad; p.life = 50.f;
            SpawnProjectile(p);
            GiveAmmo(ammo_[gunOut_ - 1] - 1.f);
            if (ammo_[gunOut_ - 1] < 1.f) StartReload();
            shotsFired_++;
            return;
        } else if (gi == 10) { // quaker
            // quake + area damage
            for (auto& e : enemies_) {
                if (e.action == 4) continue;
                if (e.type == ET_SWORD || e.type == ET_GUNNER || e.type == ET_TERM) {
                    if (e.action == 0 || e.action == 1) {
                        if (e.type == ET_TERM) { if (e.action == 0) { e.action = 2; e.clip = 4; e.frame = kClips[e.type][4].start; } }
                        else {
                            if (RandInt(0, 2) == 0 || e.action == 1 || e.x > 452.45f - 80.f) { e.action = 3; e.clip = 5; }
                            else { e.action = 2; e.clip = 4; }
                            e.frame = kClips[e.type][e.clip].start;
                        }
                    }
                }
            }
            shake_ = 10.f; shaking_ = true;
            if (gi == 10) {
                for (auto& e : enemies_) {
                    if (e.action == 4 || e.x <= 0.f) continue;
                    if (e.type == ET_SWORD || e.type == ET_GUNNER) {
                        if (e.action != 4) EnemyHit(e.type, e.idx, Rnd() * g.dmg * 0.2f);
                    } else if (e.type != ET_JET && e.type != ET_APACHE && e.type != ET_PLANE) {
                        EnemyHit(e.type, e.idx, g.dmg);
                    }
                }
            }
            GiveAmmo(ammo_[gunOut_ - 1] - 1.f);
            if (ammo_[gunOut_ - 1] < 1.f) StartReload();
            PlaySound("quaker", 0.9f);
            shotsFired_++;
            return;
        }
    }
    // per-gun sound
    if (gi == 0) PlaySound("pistol", 0.65f);
    else if (gi == 1) PlaySound("uzi", 0.55f);
    else if (gi == 2) PlaySound("pistol", 0.65f);
    else if (gi == 3) PlaySound("shotgun", 0.8f);
    else if (gi == 4) PlaySound("dao12", 0.8f);
    else if (gi == 5) { /* flamer sound was started in branch */ }
    else if (gi == 6) PlaySound("para", 0.6f);
    else if (gi == 7) { /* chainsaw loop sounds handled on press/release */ }
    else if (gi == 11) PlaySound("minigun", 0.55f);
    if (gameType_ != 5) {
        GiveAmmo(ammo_[gunOut_ - 1] - 1.f);
        if (ammo_[gunOut_ - 1] < 1.f) {
            StartReload();
            if (gi == 7) PlaySound("chainsawFinish", 0.7f);
        }
    } else {
        musicShots_++;
    }
    shotsFired_++;
}

void Game::HitTest(float hx, float hy, bool flame) {
    bool anyHit = false;
    bool chainsaw = std::strcmp(guns_[curGun_].name, "chainsaw") == 0;
    if (flame) {
        float spread = guns_[curGun_].spread;
        for (auto& e : enemies_) {
            if (e.action == 4 || !InF7(e.type)) continue;
            if (std::fabs(hx - e.x) < kEnemyTypes[e.type].hitx + spread && std::fabs(hy - e.y) < kEnemyTypes[e.type].hitx + spread) {
                anyHit = true;
                if (RandInt(0, 2) == 0) { e.onFire = true; e.flameDmg = guns_[curGun_].dmg; }
                shotsHit_++;
            }
        }
        if (!anyHit) { Effect fx; fx.kind = 3; fx.x = hx; fx.y = hy; effects_.push_back(fx); }
        return;
    }
    for (auto& e : enemies_) {
        bool h = false;
        if (e.type <= ET_GUNNER && (e.action == 2 || e.action == 3)) {
            h = std::fabs(hx - e.x) < kEnemyTypes[e.type].hitx && std::fabs(hy - e.y) < kEnemyTypes[e.type].hity;
        } else {
            h = std::fabs(hx - e.x) < kEnemyTypes[e.type].hitx && std::fabs(hy - e.y) < kEnemyTypes[e.type].hity;
        }
        if (h && e.action != 4) {
            float dmg = guns_[curGun_].dmg;
            EnemyHit(e.type, e.idx, dmg, true);
            anyHit = true; shotsHit_++;
            if (e.type == ET_SWORD || e.type == ET_GUNNER || e.type == ET_TERM || e.type == ET_TANK) {
                Effect fx; fx.kind = 1; fx.x = hx; fx.y = hy; effects_.push_back(fx); // puffblood (248)
            }
            if (!chainsaw) break;
        }
    }
    if (!anyHit && hy > 140.f) {
        Effect fx; fx.kind = 0; fx.x = hx; fx.y = hy; effects_.push_back(fx); // puffdust (245)
    }
}

void Game::TickFight() {
    if (!dayGo_ || paused_) return;

    // reticle recoil bloom: starts at 0 (first shot is perfectly accurate) and decays
    // by sized = sized * 0.92 - 3 each tick, exactly like DefineSprite_241 redicle.
    if (redicleSize_ > 0.f) {
        redicleSize_ = redicleSize_ * 0.92f - 3.f;
        if (redicleSize_ < 0.f) redicleSize_ = 0.f;
    }

    // --- timers (flag / zombies) ---
    if ((gameType_ == 4 || gameType_ == 2) && !dead_) {
        ztimer_++;
        if (ztimer_ > 31) {
            ztimer_ = 0; zseconds_++;
            if (zseconds_ > 59) { zseconds_ = 0; zminutes_++; }
        }
    }
    // --- music minigame: spawn notes ---
    if (gameType_ == 5) {
        static const unsigned char kSong[] = { // extracted sparse opening of frame_3 M table (mtimer -> midi note)
            32,83, 42,69, 49,68, 63,75, 82,68, 90,75, 109,68, 120,75, 174,75, 182,76, 193,80, 200,186, 212,75, 220,76, 234,186,
            251,75, 258,76, 278,75, 337,83, 348,69, 355,68, 369,75, 386,68, 392,75, 410,68, 419,75, 485,72, 495,71, 504,84, 514,72,
            523,75, 534,186, 551,76, 558,75, 570,72, 579,76, 638,83, 649,69, 655,68, 667,75, 685,68, 693,75, 710,68, 722,75,
            775,75, 783,76, 794,80, 800,186, 812,75, 818,76, 825,186, 844,75, 849,76, 866,75, 916,75, 924,76, 935,80, 941,186,
            953,75, 959,76, 972,186, 991,75, 998,76, 1005,75, 1014,186, 1025,75, 1030,76, 1042,186, 1061,75, 1066,76, 1078,75,
            1085,186, 1097,75, 1102,76, 1114,186, 1132,75, 1138,76, 1155,75, 1175,71, 1195,65
        };
        if (musicTimer_ > 0 && musicTimer_ <= 1195) {
            int note = -1;
            for (int i = 0; i < int(sizeof(kSong)) && kSong[i] <= musicTimer_; i += 2) if (kSong[i] == musicTimer_) { note = kSong[i + 1]; break; }
            if (note > 0) {
                Enemy e; e.type = ET_SWORD; e.idx = enemyCount_[ET_SWORD]++; e.sat = false;
                e.x = -50.f; e.maxSpeed = 2.f; e.y = 375.f - note * 7.5f; e.tx = 450.f + (e.y - 240.f) * 0.5f - 20.f;
                e.health = 1.f; e.flameShotTicks = note; // store MIDI note
                if (musicTimer_ == 1195) { e.going = true; lastManIdx_ = musicTimer_; }
                enemies_.push_back(e);
            }
        }
        musicTimer_++;
    }

    // --- weapon handling ---
    GunDef& g = guns_[curGun_];
    if (curGun_ == 3 || curGun_ == 4 || curGun_ == 10) {
        if (g.waitNum < 30) {
            g.waitNum--;
            if (g.waitNum < int(g.wait)) g.waitNum = 30; // quaker wait is -20 -> 50-tick cooldown, same as AS
        }
    }
    if (reloading_) {
        if (curGun_ == 3 || curGun_ == 10) {
            g.reloadNum--;
            if (g.reloadNum < int(g.reload)) {
                g.reloadNum = 30; // frame_5: after each shell reset reloadnum to 30
                GiveAmmo(ammo_[gunOut_ - 1] + 1.f);
                if (ammo_[gunOut_ - 1] >= g.maxAmmo - 0.001f) reloading_ = false;
                PlaySound("shotgunreload", 0.6f);
            }
        } else {
            reloadProg_ += g.reload;
            if (reloadProg_ > 100.f) {
                reloading_ = false; GiveAmmo(g.maxAmmo); g.reloadProg = 0.f; reloadProg_ = 0.f;
                PlaySound(curGun_ == 11 ? "minireloadFINISH" : "reloadFINISH", 0.65f);
            }
        }
    } else {
        if (curGun_ == 11 && miniNum_ > 0) {
            miniNum_++;
            if (miniNum_ > 25) autofiring_ = true;
        }
        if (curGun_ == 7 && ammo_[gunOut_ - 1] < g.maxAmmo && !autofiring_) {
            g.reloadNum--;
            if (g.reloadNum < int(g.reloadTo)) { GiveAmmo(ammo_[gunOut_ - 1] + 1.f); g.reloadNum = 10; }
        }
        if (autofiring_) {
            autonum_++;
            // dao12: source uses dao12firerate = dao12waitnum(30) - dao12wait (10 at start, up to 27)
            int rate = (curGun_ == 4) ? std::max(0, int(30.f - g.wait)) : g.fireRate;
            if (autonum_ > rate) {
                FireGun();
                if (curGun_ == 11) FireGun();
                autonum_ = 0;
            }
        }
    }

    // --- input edges ---
    if (mousePressed_ && MouseIn(610, 360, 645, 393)) {
        mousePressed_ = false;
        masterVolume_ = masterVolume_ > 0.5 ? 0.0 : 1.0;
        SetMasterVolume(float(masterVolume_));
    }
    if (KeyPressed(GLFW_KEY_Z)) GunSwitch();
    if (KeyPressed(GLFW_KEY_SPACE) && !reloading_ && ammo_[gunOut_ - 1] < g.maxAmmo) StartReload();
    if (KeyPressed(GLFW_KEY_X) && (godfisty_ || day_ >= 40 || gameType_ == 7)) {
        // quick fist punch at cursor (same damage logic as fisty mode)
        float rad = 40.f, dmg = 4.f;
        for (auto& e : enemies_) {
            if (e.action == 4 || !InF7(e.type)) continue;
            float dx = (mouse_.x - e.x) * 0.5f, dy = mouse_.y - e.y;
            float d = std::sqrt(dx * dx + dy * dy);
            if (d < rad) { EnemyBoomHit(e.type, e.idx, rad / std::max(d, 1.f) * dmg, -1, mouse_.x, mouse_.y, rad); }
        }
        shaking_ = true; shake_ = 15.f; PlaySound("fist", 0.8f);
    }
    if (mousePressed_ && dayGo_ && !paused_) {
        if (ammo_[gunOut_ - 1] > 0.f || curGun_ == 7) {
            if (curGun_ == 3 || curGun_ == 10) reloading_ = false;
            if (!reloading_) {
                if (curGun_ == 3) {
                    if (g.waitNum == 30) { g.waitNum = 29; g.reloadNum = 60; FireGun(); } // shotgunreloadbuff 60
                } else if (curGun_ == 4) {
                    if (g.waitNum == 30) { FireGun(); g.waitNum = 29; if (g.autoFire) autofiring_ = true; }
                } else if (curGun_ == 10) {
                    if (g.waitNum == 30) { g.waitNum = 29; g.reloadNum = 50; FireGun(); } // quakerreloadbuff 50
                } else if (curGun_ == 11) {
                    if (miniNum_ == 0) { miniNum_ = 1; PlaySound("ministart", 0.7f); }
                } else {
                    FireGun();
                    redicleTrot_ = -26.f;
                    if (g.autoFire) autofiring_ = true;
                    if (curGun_ == 7) PlaySound("chainsawStart", 0.7f);
                }
            }
        }
        mousePressed_ = false;
    }
    if (mouseReleased_) {
        if (autofiring_ && curGun_ == 7) PlaySound("chainsawFinish", 0.7f);
        autofiring_ = false; miniNum_ = 0; redicleTrot_ = 0.f;
        mouseReleased_ = false;
    } else if (!mouseDown_) {
        autofiring_ = false; miniNum_ = 0; redicleTrot_ = 0.f;
    }

    // --- day clock ---
    if (!blitz_ && gameType_ != 5) {
        if (!dead_) {
            sunPos_ += sunSpeed_;
            skyNum_++;
            if (sunPos_ > sunEnd_) { DayOver(); return; }
        }
    } else {
        blitzCount_++;
        if (blitzCount_ > blitzWait_) {
            blitzCount_ = 0;
            if (gameType_ != 5) {
                if (blitzType_ == ET_SWORD) swordNum_ = std::min(swordNum_ + 0, swordMax_); // counter capped in setguys; active count lives in enemyCount_
                SpawnEnemy(blitzType_, true);
            }
        }
    }

    // --- enemy update ---
    size_t nEn = enemies_.size();
    for (size_t ii = 0; ii < nEn && ii < enemies_.size(); ++ii) {
        Enemy& e = enemies_[ii];
        int t = e.type;
        if (e.sat) {
            e.rot += 15.f; e.alpha -= 0.03f;
            if (e.alpha < 0.03f) {
                if (!dead_) GiveMoney(kEnemyTypes[t].money); // dosat gives raw money
                e.sat = false;
                RespawnEnemy(e);
            }
            continue;
        }
        if (t == ET_JEEP && e.x > 9000.f) { e.alpha = 0.f; continue; }
        bool doAnim = (t == ET_TRUCK && !e.going);
        if (!doAnim) TickEnemyAnim(e);
        if (e.action == 4) {
            if (t == ET_JET) {
                if (e.xspeed == 0.f) e.xspeed = Rnd() - 0.5f;
                e.xspeed *= 1.08f; e.rot = e.xspeed * 3.f; e.yspeed -= 0.3f; e.y += e.yspeed; e.x += e.xspeed;
                if (e.y < -50.f) RespawnEnemy(e);
            } else if (t == ET_MECH) {
                e.fadenum++;
                if (e.fadenum > e.fadeWait) { e.alpha -= 0.02f; if (e.alpha < 0.02f) RespawnEnemy(e); }
            }
            continue;
        }
        if (t == ET_SWORD) {
            if (e.action == 0) {
                if (e.x > e.tx) {
                    if (gameType_ == 5) {
                        musicShots_++;
                        if (e.going) {
                            int pct = musicShots_ > 0 ? int(std::floor(float(musicHits_) / float(musicShots_) * 100.f)) : 0;
                            victoryScore_ = std::to_string(pct) + "%";
                            YouWin();
                        } else {
                            PlaySound(RandInt(0, 2) ? "pianofuckup1" : "pianofuckup0", 0.7f);
                            DmgHouse(10.f);
                        }
                        e.remove = true;
                        continue;
                    }
                    e.action = 1; e.clip = 1; e.frame = kClips[t][1].start;
                }
                e.x += e.speed;
            }
            if (e.onFire && e.health > 0.f) EnemyHit(t, e.idx, e.flameDmg);
        } else if (t == ET_GUNNER) {
            if (e.action == 0) {
                if (e.x > e.tx) { e.action = 1; e.clip = 1; e.frame = kClips[t][1].start; }
                e.x += e.speed;
            }
            if (e.onFire) EnemyHit(t, e.idx, e.flameDmg);
        } else if (t == ET_TERM) {
            if (e.action == 0) {
                bool canMove = !(gameType_ == 2 && zminutes_ == 0);
                if (canMove && e.x > e.tx) { e.action = 1; e.clip = 1; e.frame = kClips[t][1].start; }
                if (canMove) e.x += e.speed;
            }
            if (e.onFire) EnemyHit(t, e.idx, e.flameDmg);
            // flamethrower stream + extra damage once in range (Term flamethrower child clip)
            if (e.x > 150.f && gameType_ != 2 && e.action != 4) {
                if ((tickCount_ & 1) == 0) {
                    Effect fl; fl.kind = 12; fl.x = e.x + 28.f; fl.y = e.y - 3.f + RandF(-2.f, 2.f);
                    fl.vx = 1.8f; fl.vy = RandF(-0.25f, 0.25f); fl.alpha = 0.95f; fl.param = 0.9f;
                    effects_.push_back(fl);
                    if ((tickCount_ & 7) == 0) PlaySound("flamesound", 0.32f);
                }
                e.flameShotTicks++;
                if (e.flameShotTicks > 30) { e.flameShotTicks = 0; DmgHouse(4.f); }
            }
        } else if (t == ET_JEEP) {
            if (e.action == 0) {
                if (e.x > e.tx) {
                    e.speed *= 0.9f;
                    if (e.speed < 0.1f) { e.speed = 0.f; e.action = 1; e.clip = 1; e.frame = kClips[t][1].start; }
                }
                if (e.x > -250.f && !e.sounded) { e.sounded = true; PlaySound("jeepgo", 0.5f); }
                e.x += e.speed;
            }
            if (e.onFire) EnemyHit(t, e.idx, e.flameDmg * 2.f);
        } else if (t == ET_TANK) {
            if (e.action == 0) {
                if (e.x > e.tx) {
                    e.speed *= 0.9f;
                    if (e.speed < 0.2f) { e.speed = 0.f; e.action = 1; e.clip = 1; e.frame = kClips[t][1].start; }
                }
                e.x += e.speed;
            }
        } else if (t == ET_TRUCK) {
            if (gameType_ == 1) {
                e.wait++;
                if (e.wait > truckFreq_) { e.going = true; e.wait = 0; }
                if (e.going) {
                    if (e.action == 0) {
                        if (e.x > e.tx) { e.speed = 0.f; e.action = 1; e.clip = 1; e.frame = kClips[t][1].start; }
                        e.x += e.speed;
                    }
                    if (e.onFire) EnemyHit(t, e.idx, e.flameDmg);
                }
            }
        } else if (t == ET_JET) {
            if (e.action == 0) {
                if (e.x > e.tx) {
                    e.speed *= 0.96f;
                    if (e.speed < 0.1f && e.frame == 0) { e.speed = 0.f; e.action = 1; e.anum = 70.f; }
                }
                e.x += e.speed;
            }
            e.hnum += e.hspeed;
            e.x += std::sin(e.hnum) * e.hamt;
            e.y += std::cos(e.hnum) * e.hamt;
            e.y += e.yspeed; e.x += e.xspeed;
            if (e.action == 1) {
                e.anum++;
                if (e.anum > e.amax) {
                    e.anum = 0.f;
                    Projectile p; p.kind = 2; p.x = e.x; p.y = e.y + 6.f;
                    p.tx = 565.6f - 20.f + RandF(-30.f, 30.f); p.ty = 270.85f + RandF(-30.f, 30.f);
                    p.speed = 2.f; p.angle = kPi * 0.5f; p.sinNum = RandF(0.f, 2.f * kPi); p.sinSpeed = RandF(0.01f, 0.11f); p.sinMod = RandF(0.05f, 0.4f);
                    SpawnProjectile(p);
                }
            }
            if (e.onFire) EnemyHit(t, e.idx, e.flameDmg);
        } else if (t == ET_APACHE) {
            if (e.action == 0) {
                if (e.x > e.tx) {
                    e.speed *= 0.96f;
                    if (e.speed < 0.1f && e.frame == 0) { e.speed = 0.f; e.action = 1; e.anum = 70.f; }
                }
                e.rot += (e.speed * 3.f - e.rot) * 0.1f;
                e.x += e.speed;
            }
            e.hnum += e.hspeed;
            e.x += std::sin(e.hnum) * e.hamt;
            e.y += std::cos(e.hnum) * e.hamt;
            if (e.action == 1) {
                e.anum++;
                if (e.anum > e.amax) {
                    e.anum = 0.f;
                    Projectile p; p.kind = 3; p.x = e.x; p.y = e.y + 6.f;
                    p.tx = 565.6f - 20.f + RandF(-30.f, 30.f); p.ty = 270.85f + RandF(-30.f, 30.f);
                    p.speed = 2.f; p.angle = kPi * 0.5f; p.sinNum = RandF(0.f, 2.f * kPi); p.sinSpeed = RandF(0.01f, 0.11f); p.sinMod = RandF(0.05f, 0.4f);
                    SpawnProjectile(p);
                }
            }
            if (e.onFire) EnemyHit(t, e.idx, e.flameDmg);
        } else if (t == ET_MECH) {
            if (e.action == 0) {
                e.x += e.speed;
                e.speed += 0.08f;
                if (e.speed > e.maxSpeed) e.speed = e.maxSpeed;
                float prog = e.x - (e.y - 240.f) * 0.5f;
                if (prog < 250.f && prog > 10.f) {
                    e.anum += 1.f;
                    if (int(e.anum) == 60 || int(e.anum) == 70) {
                        Projectile p; p.kind = 6; p.x = e.x - 13.f; p.y = e.y - 65.f;
                        p.tx = 565.6f - 20.f + RandF(-30.f, 30.f); p.ty = 270.85f + RandF(-30.f, 30.f);
                        p.speed = 6.f; p.angle = 0.3f; p.sinNum = RandF(0.f, 2.f * kPi); p.sinSpeed = RandF(0.01f, 0.11f); p.sinMod = RandF(0.05f, 0.4f);
                        SpawnProjectile(p); PlaySound("missilefire", 0.6f);
                    }
                    if (int(e.anum) >= 80) {
                        e.anum = 0.f;
                        Projectile p; p.kind = 6; p.x = e.x - 13.f; p.y = e.y - 65.f;
                        p.tx = 565.6f - 20.f + RandF(-30.f, 30.f); p.ty = 270.85f + RandF(-30.f, 30.f);
                        p.speed = 6.f; p.angle = 0.3f; p.sinNum = RandF(0.f, 2.f * kPi); p.sinSpeed = RandF(0.01f, 0.11f); p.sinMod = RandF(0.05f, 0.4f);
                        SpawnProjectile(p); PlaySound("missilefire", 0.6f);
                    }
                }
                if (prog > 400.f) { e.action = 1; e.clip = 1; e.frame = kClips[t][1].start; }
            }
        }
    }
    // remove enemies flagged for removal (music notes that reached the house, etc.)
    enemies_.erase(std::remove_if(enemies_.begin(), enemies_.end(), [](Enemy const& e) { return e.remove; }), enemies_.end());

    // --- support crew ---
    if (gunmen_ > 0) {
        gunmanFireNum_ += 1.f;
        if (gunmanFireNum_ > gunmanInt_) {
            gunmanFireNum_ = 0.f;
            Enemy* best = nullptr; float bestX = -30.f;
            for (auto& e : enemies_) {
                if (!InF7(e.type) || e.action == 4) continue;
                float X = e.x + (240.f - e.y) * 0.5f;
                if (X > bestX) { bestX = X; best = &e; }
            }
            if (best && best->x > 5.f && best->health > 0.f) {
                PlaySound("gunsound", 0.5f);
                TriggerHouseFlash();
                EnemyHit(best->type, best->idx, 2.f);
                gunmanDmgAmt_ += 2.f;
                Effect fx; fx.kind = 1; fx.x = best->x; fx.y = best->y; effects_.push_back(fx); // puffblood
            }
        }
    }
    if (repairmen_ > 0) {
        repairmanFireNum_ += 1.f;
        if (repairmanFireNum_ > repairmanInt_) {
            repairmanFireNum_ = 0.f;
            if (health_ < maxHealth_) { repairAmt_ += 1.f; DmgHouse(-1.f); }
        }
    }

    // --- towers / projectiles / effects ---
    UpdateTowers();
    UpdateProjectiles();
    UpdateEffects();

    // --- shake ---
    if (shaking_ && fxOn_) {
        rootShakeX_ = float(RandInt(0, std::max(1, int(shake_)))) - shake_ * 0.5f;
        rootShakeY_ = float(RandInt(0, std::max(1, int(shake_)))) - shake_ * 0.5f;
        shake_ -= 0.5f;
        if (shake_ < 1.f) { shake_ = 0.f; rootShakeX_ = rootShakeY_ = 0.f; shaking_ = false; }
    } else { rootShakeX_ = rootShakeY_ = 0.f; }

    // --- mode win checks ---
    if (gameType_ == 2) {
        Enemy* best = nullptr; float bestX = 0.f;
        for (auto& e : enemies_) {
            if (!InF7(e.type) || e.action == 4) continue;
            float X = e.x + (240.f - e.y) * 0.5f;
            if (X > bestX) { bestX = X; best = &e; }
        }
        if (best && best->action == 1 && health_ > 0.f) {
            victoryScore_ = std::to_string(zminutes_ * 60 + zseconds_);
            YouWin();
        }
    }
    if (gameType_ == 4) {
        if (zminutes_ * 60 + zseconds_ >= ztarget_ && health_ >= 1.f) {
            // goal reached: source marks the timer blue, player keeps fighting until the house falls
        }
    }
    if (gameType_ == 5) {
        if (musicTimer_ > 1195) {
            bool any = false;
            for (auto& e : enemies_) if (e.action != 4) any = true;
            if (!any && !victory_) {
                int pct = musicShots_ > 0 ? int(std::floor(float(musicHits_) / float(musicShots_) * 100.f)) : 0;
                victoryScore_ = std::to_string(pct) + "%";
                YouWin();
            }
        }
    }
}

// ===========================================================================
// towers / projectiles / effects
// ===========================================================================

void Game::FireTower(int slotIdx, int type) {
    (void)slotIdx; (void)type;
}

void Game::UpdateTowers() {
    for (int si = 0; si < twrSlots_; ++si) {
        TowerSlot& s = slots_[si];
        int t = s.type;
        if (t <= 0 || t == 7 || t == 8) continue;
        auto towerTick = [&]() {
            if (t == 1) { // missile battery
                if (s.firenum == 0) s.firenum = 200;
                int fireint = int(s.v[3] + 0.5f);
                int burstnum = int(s.v[0] + 0.5f);
                float rad = s.v[2], dmg = s.v[1];
                s.firenum--;
                if (s.firenum < fireint) {
                    for (int j = 0; j < burstnum + 1; ++j) {
                        if (s.firenum == fireint - 3 * j) {
                            Projectile p; p.kind = 0; p.x = s.x - 10.f; p.y = s.y - 25.f;
                            p.tx = float(RandInt(0, 400)); p.ty = RandF(240.f, 356.f);
                            p.speed = RandF(3.f, 5.f); p.angle = RandF(0.f, 10.f); p.dmg = dmg; p.rad = rad;
                            p.sinNum = RandF(0.f, 2.f * kPi); p.sinSpeed = RandF(0.02f, 0.32f); p.sinMod = RandF(0.05f, 0.25f);
                            p.lastX = p.x; p.lastY = p.y;
                            SpawnProjectile(p);
                            PlaySound("missilefire", 0.5f);
                            if (j > burstnum - 1) s.firenum = 200;
                        }
                    }
                }
            } else if (t == 2) { // fan
                s.timer++;
                if (s.timer > 15) {
                    s.timer = 0;
                    float amt = s.v[0], rad = s.v[1];
                    for (auto& e : enemies_) {
                        if (e.action != 0 || (e.type != ET_SWORD && e.type != ET_GUNNER)) continue;
                        float dx = (s.x - e.x) * 0.3f, dy = s.y - e.y;
                        if (std::sqrt(dx * dx + dy * dy) < rad) {
                            e.speed *= (1.f - amt);
                            if (e.speed < e.minSpeed) e.speed = e.minSpeed;
                        }
                    }
                }
            } else if (t == 3) { // tesla
                if (s.num == 0) s.num = 100;
                int wait = int(s.v[2] + 0.5f);
                float rad = s.v[1], dmg = s.v[0];
                s.num--;
                if (s.num < wait) {
                    s.num = 100;
                    Enemy* best = nullptr; float highX = -500.f;
                    for (auto& e : enemies_) {
                        if (e.action == 4 || !InF7(e.type)) continue;
                        float Xp = e.x + (240.f - e.y) * 0.5f;
                        if (Xp > highX) {
                            float dx = (s.x - e.x) * 0.5f, dy = s.y - e.y;
                            if (std::sqrt(dx * dx + dy * dy) < rad) { highX = Xp; best = &e; }
                        }
                    }
                    if (best && highX > 0.f) {
                        EnemyHit(best->type, best->idx, dmg);
                        laserBeamX0_ = s.x; laserBeamY0_ = s.y - 40.f; laserBeamX1_ = best->x; laserBeamY1_ = best->y;
                        laserBeamT_ = 6.f;
                        s.pulse = 1.f;
                        PlaySound("zap", 0.6f);
                    }
                }
            } else if (t == 4) { // quake
                int wait = int(s.v[0] + 0.5f);
                s.num++;
                if (s.num > 140 - wait + 40) {
                    s.num = 0;
                    for (auto& e : enemies_) {
                        if (e.action == 4) continue;
                        if (e.type == ET_TERM) {
                            if (e.action == 0) { e.action = 2; e.clip = 4; e.frame = kClips[e.type][4].start; }
                        } else if (e.type == ET_SWORD || e.type == ET_GUNNER) {
                            if (e.action == 0 || e.action == 1) {
                                if (RandInt(0, 2) == 0 || e.action == 1 || e.x > 452.45f - 80.f) { e.action = 3; e.clip = 5; }
                                else { e.action = 2; e.clip = 4; }
                                e.frame = kClips[e.type][e.clip].start;
                            }
                        }
                    }
                    shake_ = 10.f; shaking_ = true;
                }
            } else if (t == 5) { // laser
                int firewait = int(s.v[1] + 0.5f);
                float dmg = s.v[0];
                s.firenum++;
                if (s.firenum > 200 - firewait) {
                    s.tnum++;
                    if (s.tnum > 0) {
                        s.tnum = 0; s.firenum = 0;
                        Enemy* best = nullptr; int bestType = -1;
                        for (int ty = 6; ty >= 0 && !best; --ty) {
                            for (auto& e : enemies_) {
                                if (e.type != ty || e.action == 4 || e.x <= 0.f) continue;
                                if (!best || e.x - (e.y - 240.f) * 0.5f > best->x - (best->y - 240.f) * 0.5f) best = &e;
                            }
                        }
                        if (best) {
                            laserBeamX0_ = s.x; laserBeamY0_ = s.y; laserBeamX1_ = best->x; laserBeamY1_ = best->y;
                            laserBeamT_ = 12.f;
                            PlaySound("lasersound", 0.6f);
                            shake_ = 3.f; shaking_ = true;
                            EnemyHit(best->type, best->idx, dmg);
                        }
                    }
                }
            } else if (t == 6) { // flamethrower tower
                float rad = s.v[1], dmg = s.v[0];
                int dmgto = int(s.v[2] + 0.5f);
                s.timer++;
                if (s.timer > 2) {
                    s.timer = 0;
                    Effect fx; fx.kind = 3; fx.x = s.x + RandF(-4.f, 4.f); fx.y = s.y - 24.f + RandF(-3.f, 3.f); fx.vx = RandF(-1.0f, 1.0f); fx.vy = RandF(-0.8f, 0.2f); fx.param = 0.55f; effects_.push_back(fx);
                    if (s.timer % 3 == 0) PlaySound("flamesound", 0.3f);
                }
                s.aux++;
                if (s.aux > std::max(1, 10 - dmgto)) {
                    s.aux = 0;
                    Enemy* pick = nullptr;
                    int count = 0;
                    for (auto& e : enemies_) {
                        if (e.action == 4 || e.onFire || !InF7(e.type)) continue;
                        float dx = (s.x - e.x) * 0.3f, dy = s.y - e.y;
                        if (std::sqrt(dx * dx + dy * dy) < rad) { count++; if (RandInt(0, count) == 0) pick = &e; }
                    }
                    if (pick) {
                        pick->onFire = true; pick->flameDmg = dmg;
                        PlaySound("flamesound", 0.5f);
                    }
                }
            }
        };
        towerTick();
        if (s.pulse > 0.f) s.pulse = std::max(0.f, s.pulse - 0.05f);
    }
    if (laserBeamT_ > 0.f) laserBeamT_ -= 1.f;
}

void Game::UpdateProjectiles() {
    for (size_t i = 0; i < projectiles_.size(); ++i) {
        Projectile& p = projectiles_[i];
        if (p.dead) continue;
        if (p.kind == 0) { // tower missile
            p.speed += 0.2f;
            float x = p.tx - p.x, y = p.ty - p.y;
            float arcSide = (y < 0.f) ? 0.f : kPi;
            float Tangle = -std::atan2(x, y) + arcSide;
            if (Tangle < 0.f) Tangle += 2.f * kPi;
            p.angle += (Tangle - p.angle) * 0.08f;
            p.sinNum += p.sinSpeed;
            float a2 = p.angle + std::sin(p.sinNum) * p.sinMod;
            p.x += std::sin(a2) * p.speed; p.y -= std::cos(a2) * p.speed;
            if (p.x < 452.45f - 50.f) {
                if (p.y > 350.f || p.x < 5.f || p.y > p.ty) {
                    // explosion
                    for (auto& e : enemies_) {
                        if (e.action == 4 || !InF7(e.type)) continue;
                        float dx = (p.x - e.x) * 0.5f, dy = p.y - e.y;
                        float dist = std::sqrt(dx * dx + dy * dy);
                        if (dist < p.rad) EnemyBoomHit(e.type, e.idx, p.rad / std::max(dist, 1.f) * p.dmg, -1, p.x, p.y, p.rad);
                    }
                    for (auto& e : enemies_) {
                        if (e.type == ET_MECH && e.action != 4 && std::fabs(p.x - e.x) < 30.f && std::fabs(p.y - e.y) < 65.f) {
                            EnemyHit(e.type, e.idx, 7.f * p.dmg);
                            break;
                        }
                    }
                    Effect fx; fx.kind = 5; fx.x = p.x; fx.y = p.y; effects_.push_back(fx);
                    PlaySound("explosion", 0.6f);
                    p.dead = true;
                }
            }
        } else if (p.kind == 1) { // grenade
            if (p.y > p.rad) {
                for (auto& e : enemies_) {
                    if (e.action == 4 || !InF7(e.type)) continue;
                    float dx = (p.x - e.x) * 0.5f, dy = p.y - e.y;
                    float dist = std::sqrt(dx * dx + dy * dy);
                    if (dist < p.ty) EnemyBoomHit(e.type, e.idx, p.ty / std::max(dist, 1.f) * p.tx, -1, p.x, p.y, p.ty);
                }
                Effect fx; fx.kind = 5; fx.x = p.x; fx.y = p.y; effects_.push_back(fx);
                PlaySound("grenboom", 0.8f);
                p.dead = true;
            } else {
                p.x -= p.speed; p.y -= p.dmg; p.dmg -= 1.f;
                p.rot = std::atan2(p.x - p.lastX, p.y - p.lastY) * 180.f / kPi + 180.f;
                p.lastX = p.x; p.lastY = p.y;
            }
        } else if (p.kind == 2 || p.kind == 3 || p.kind == 6) { // enemy missiles
            if (p.kind != 6) p.speed += 0.15f;
            float x = p.tx - p.x, y = p.ty - p.y;
            float arcSide = (y < 0.f) ? 0.f : kPi;
            float Tangle = -std::atan2(x, y) + arcSide;
            if (Tangle < 0.f) Tangle += 2.f * kPi;
            p.angle += (Tangle - p.angle) * (p.kind == 6 ? 0.035f : 0.05f);
            p.sinNum += p.sinSpeed;
            float a2 = p.angle + std::sin(p.sinNum) * p.sinMod;
            p.x += std::sin(a2) * p.speed; p.y -= std::cos(a2) * p.speed;
            if (p.y > p.ty) {
                Effect fx; fx.kind = 5; fx.x = p.x; fx.y = p.y; effects_.push_back(fx);
                PlaySound("explosion", 0.6f);
                if (p.kind == 2) DmgHouse(4.f);
                else if (p.kind == 3) DmgHouse(10.f);
                else DmgHouse(10.f);
                p.dead = true;
            }
        } else if (p.kind == 5) { // plane bomb
            p.x += 13.f; p.y += p.dmg; p.dmg += 0.3f; p.rot += 1.f;
            if (p.y > 260.f) {
                DmgHouse(100.f); shake_ = 10.f; shaking_ = true;
                Effect fx; fx.kind = 2; fx.x = p.x; fx.y = p.y; effects_.push_back(fx);
                PlaySound("mushroom", 0.9f);
                p.dead = true;
            }
        } else if (p.kind == 4) { // satellite target ring (symbol 662, 65 frames, boom on frame 29)
            p.ticks++;
            if (p.ticks == 1) PlaySound("satfire", 0.6f);
            if (p.ticks == 29) {
                for (auto& e : enemies_) {
                    if (e.action == 4 || e.type == ET_TRUCK) continue;
                    float dx = (p.x - e.x) * 0.3f, dy = p.y - e.y;
                    float dist = std::sqrt(dx * dx + dy * dy);
                    if (dist < p.rad && e.x > 0.f) {
                        if (e.health > p.dmg) EnemyHit(e.type, e.idx, p.dmg);
                        else e.sat = true;
                    }
                }
                shake_ = 10.f; shaking_ = true;
            }
            if (p.ticks >= 65) p.dead = true;
        }
    }
    projectiles_.erase(std::remove_if(projectiles_.begin(), projectiles_.end(), [](Projectile const& p) { return p.dead; }), projectiles_.end());
}

void Game::UpdateEffects() {
    for (auto& fx : effects_) {
        fx.ticks++;
        if (fx.kind == 0 || fx.kind == 1) {
            // puffdust(245) / puffblood(248): scale 10+5/frame, y -= 1, alpha -= 8 (100..1)
            fx.alpha = std::max(0.f, 1.f - 0.08f * fx.ticks);
            fx.y -= 1.f;
        } else if (fx.kind == 2) {
            // explosion2 (658): brief flash
            fx.alpha -= 0.06f;
        } else if (fx.kind == 3 || fx.kind == 12) {
            // flame (478) / flamethrower stream (549): alpha -= 5 per tick, drifts by xspeed/yspeed
            if (dayGo_) { fx.alpha -= 0.05f; fx.x += fx.vx; fx.y += fx.vy; }
            else fx.alpha = 0.f;
        } else if (fx.kind == 11) {
            // muzzle flash: quick fade
            fx.alpha -= 0.15f;
        } else if (fx.kind == 5) {
            fx.alpha = 1.f;
        } else if (fx.kind == 6) {
            fx.alpha -= 0.03f; fx.y -= 0.45f;
        } else if (fx.kind == 7) {
            fx.alpha = std::max(0.f, 1.f - fx.ticks / 14.f);
        } else if (fx.kind == 8) {
            // gore bit physics from bitleg/bitbody/bitarm/bitspartan clip events
            if (dayGo_) {
                fx.x += fx.vx; fx.y += fx.vy; fx.rot += fx.rotSpeed;
                fx.vx *= 0.95f; fx.vy += fx.grav;
                if (fx.y > fx.groundY) {
                    fx.y = fx.groundY;
                    fx.vy = -fx.vy * 0.3f;
                    fx.rotSpeed *= 0.5f;
                    fx.bounces++;
                    if (fx.bounces > 3) fx.fading = true;
                }
            }
            if (fx.fading) fx.alpha -= 0.06f;
        } else if (fx.kind == 9) {
            // bitblood pool: holds for bloodfade=180 ticks, then alpha -= 6 per tick
            if (fx.ticks > 180) fx.alpha -= 0.06f;
        } else if (fx.kind == 10) {
            // satring handled by Projectile kind 4; effect variant unused
        }
    }
    effects_.erase(std::remove_if(effects_.begin(), effects_.end(), [](Effect const& f) {
        if (f.kind == 0 || f.kind == 1) return f.ticks >= 13;
        if (f.kind == 2) return f.alpha <= 0.02f;
        if (f.kind == 3 || f.kind == 11 || f.kind == 12) return f.alpha <= 0.05f;
        if (f.kind == 5) return f.ticks > 38;
        if (f.kind == 6) return f.alpha <= 0.05f;
        if (f.kind == 7) return f.ticks > 14;
        if (f.kind == 8) return f.fading && f.alpha <= 0.05f;
        if (f.kind == 9) return f.ticks > 180 && f.alpha <= 0.07f;
        return f.ticks > 120;
    }), effects_.end());
    for (auto& s : shockRings_) s.ticks++;
    shockRings_.erase(std::remove_if(shockRings_.begin(), shockRings_.end(), [](ShockRing const& s) { return s.ticks > 24; }), shockRings_.end());
}

// ===========================================================================
// drawing
// ===========================================================================

void Game::Draw() {
    switch (screen_) {
    case Screen::Loading: DrawLoading(); break;
    case Screen::Splash: DrawSplash(); break;
    case Screen::Menu: DrawMenu(); break;
    case Screen::Buy: DrawBuy(); break;
    case Screen::Fade: DrawWorld(std::sin(sunPos_) * 300.f, 100.f + std::cos(sunPos_) * 300.f, gameType_ == 2 ? 1 : (gameType_ == 5 ? 2 : 0), wallLvl_ - 1, gameType_ != 7, 0.f, 0.f, twrSlots_, false); DrawOverlay(); break;
    case Screen::Fight: DrawFight(); break;
    case Screen::Fisty: DrawFisty(); break;
    case Screen::Graph: DrawStats(); break;
    }
}

void Game::DrawLoading() {
    float loadScale = (loadTex_ && loadTex_->size.x > 1000.f) ? 0.25f : 1.f; // 4x-sampled loader frame
    DrawTex(loadTex_, { 0, 0 }, 1.f, loadScale);
    int pct = std::min(100, loadingTicks_ * 2);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%d%%", pct);
    // reference live_menu/load20.png: big black Impact, ink x17.., y335..383
    DrawTextEx(buf, { 17.f, 359.5f }, 59, { 0, 0, 0, 255 }, { 0.f, 0.5f }, false, 1.0f);
    if (pct >= 100) {
        // PLAY prompt (reference bbox x501..638, y317..376)
        DrawTextBox("PLAY", 498.f, 317.f, 142.f, 60.f, { 0, 0, 0, 255 });
    }
}

void Game::DrawSplash() {
    int t = splashTicks_;
    // SWF frame 2 stage: bkg 1051, ground 1061, house wrapper 1094 @ (612.85, 285.7),
    // logo 1127 @ (623.6, 285.65); 1093 is a child of 1094 at scale 1.0364, local (-287.9, -82.85)
    DrawSpriteFrame(1051, 0, { 324.75f, 199.75f });
    DrawSpriteFrame(1061, 0, { 324.95f, 258.95f });
    if (t < kIntroLogo) {
        // PLAY did logo.gotoAndPlay(2): frame index 1 + t, last frame 27 is index 26
        DrawSplashFrame(1127, std::min(26, t + 1), { 623.6f, 285.65f });
    } else if (t < kIntroLogo + kIntroKong) {
        DrawSplashFrame(1093, t - kIntroLogo, { 324.95f, 202.85f }, 1.f, 1.0364f);
    } else if (t < kIntroLogo + kIntroKong + kIntroFade) {
        // 1093 frame 138 stays on screen while its onEnterFrame handler fades _alpha by 3
        float alpha = Clamp((100.f - 3.f * float(t - kIntroLogo - kIntroKong + 1)) / 100.f, 0.f, 1.f);
        DrawSplashFrame(1093, 137, { 324.95f, 202.85f }, alpha, 1.0364f);
    } else {
        // 1094 frames 3..18 (indices 2..17): house slides in from the right edge
        int f = std::min(kIntroSlide - 1, t - kIntroLogo - kIntroKong - kIntroFade);
        DrawSplashFrame(1094, 2 + f, { 612.85f, 285.7f });
    }
}

void Game::DrawMenu() {
    int p = std::clamp(menuPage_, 1, 6);
    // High-res (4x-sampled) menu: compose the same world sprites as in-game plus the
    // SWF mainmenu symbol 1477 (6 pages, every baked glyph from the 4x export).
    // SWF frame 3 stacks: world (ground 1061, house + flashes, 3 empty slots) -> swordshit clips -> 1477 page.
    DrawWorld(0.f, 0.f, 0, 0, true, 0.f, 0.f, 3, false);
    for (int i = 0; i < int(menuSwords_.size()); ++i) {
        auto const& e = menuSwords_[i];
        DrawEnemyFrame(e, { e.x, e.y }, 1.f, { 255, 255, 255, 255 }, moonraker_ ? -1.f : 1.f);
    }
    DrawSpriteFrame(1477, p - 1, { 322.9f, 200.05f }, 1.f, 1.f);
    // instance32 inside 1477 page 1: the mini ant animation plays once inside the red square, then holds its last frame
    if (p == 1) DrawSplashFrame(1410, menuAntTicks_, { 322.65f, 344.45f }, 1.f, 0.3098f);

    // difficulty selector (bounds/label boxes measured on live_menu/menu_diff.png)
    // panel is translucent white (alpha 50) like the SWF menudiff clip, so the live demo shows through it
    {
        Quad().DrawRoundRect(ToScreen({ 72.5f, 260.f }), { 145.f * uiScaleX_, 170.f * uiScaleY_ }, 14.f * uiScale_, { 255, 255, 255, 50 });
        static char const* names[4] = { "EASY", "NORMAL", "HARD", "WHY GOD!?" };
        static const float bx[4] = { 12.5f, 11.5f, 11.5f, 13.f };
        static const float by[4] = { 191.f, 228.f, 265.f, 302.f };
        static const float bw[4] = { 63.5f, 108.5f, 72.5f, 124.f };
        static const float bh[4] = { 29.f, 29.f, 28.f, 29.f };
        for (int i = 0; i < 4; ++i) {
            RGBA8 col = i == diff_ ? RGBA8{ 102, 0, 0, 255 } : RGBA8{ 0, 0, 0, 255 };
            DrawTextBox(names[i], bx[i], by[i], bw[i], bh[i], col);
        }
    }

    if (menuPage_ == 2) {
        // Original 1477 page 2 starts with every minigame unlocked (minigames[i]=2):
        // draw the frame-2 active labels of the mini button clips over the cleaned page.
        static const int miniSid[6] = { 1420, 1423, 1427, 1430, 1437, 1433 }; // flag, sparta, zomb, music, jeeppunch, sandbox
        static const float miniX[6] = { 322.3f, 322.3f, 322.3f, 322.3f, 324.45f, 322.3f };
        static const float miniY[6] = { 176.8f, 202.6f, 227.6f, 253.4f, 280.1f, 306.9f };
        static const float miniS[6] = { 0.8f, 0.8f, 0.8f, 0.8f, 1.f, 0.8f };
        for (int k = 0; k < 6; ++k) {
            DrawSpriteFrame(miniSid[k], 1, { miniX[k], miniY[k] }, 1.f, miniS[k]);
        }
    }
    if (menuPage_ == 3) {
        DrawText("(c) Case Hollingsworth & Robbie Lee - Flash remake in C++", { 325, 380 }, 9, { 60, 60, 60, 255 });
    }
    if (menuPage_ == 5) {
        // sandbox settings drawn inside the original MX control boxes
        char buf[64];
        // white MX input boxes follow live_menu/menu_p5.png bounds
        DrawPanel(212, 40, 44, 21, { 250, 250, 250, 255 }, { 90, 90, 90, 255 });
        DrawText(std::to_string(sandboxWallLvl_).c_str(), { 234, 50.5f }, 14, { 20, 20, 20, 255 }, { 0.5f, 0.5f }, true);
        DrawPanel(378, 41, 91, 21, { 250, 250, 250, 255 }, { 90, 90, 90, 255 });
        std::snprintf(buf, sizeof(buf), "%d", sandboxMoneyStart_);
        DrawText(buf, { 423.5f, 51.5f }, 14, { 20, 20, 20, 255 }, { 0.5f, 0.5f }, true);
        // mode radios
        DrawPanel(205, 77, 90, 21, startAt_ ? RGBA8{ 215, 195, 195, 255 } : RGBA8{ 250, 250, 250, 255 }, { 90, 90, 90, 255 });
        DrawText("START AT DAY", { 250, 87.5f }, 9, startAt_ ? RGBA8{ 160, 25, 20, 255 } : RGBA8{ 40, 40, 40, 255 }, { 0.5f, 0.5f }, true);
        DrawPanel(298, 77, 80, 21, infiniteDay_ ? RGBA8{ 215, 195, 195, 255 } : RGBA8{ 250, 250, 250, 255 }, { 90, 90, 90, 255 });
        DrawText("INFINITE DAY", { 338, 87.5f }, 9, infiniteDay_ ? RGBA8{ 160, 25, 20, 255 } : RGBA8{ 40, 40, 40, 255 }, { 0.5f, 0.5f }, true);
        DrawPanel(384, 77, 42, 21, blitz_ ? RGBA8{ 215, 195, 195, 255 } : RGBA8{ 250, 250, 250, 255 }, { 90, 90, 90, 255 });
        DrawText("BLITZ", { 405, 87.5f }, 10, blitz_ ? RGBA8{ 160, 25, 20, 255 } : RGBA8{ 40, 40, 40, 255 }, { 0.5f, 0.5f }, true);
        if (startAt_) {
            DrawPanel(268, 151, 52, 21, { 250, 250, 250, 255 }, { 90, 90, 90, 255 });
            std::snprintf(buf, sizeof(buf), "%d", startDay_);
            DrawText(buf, { 294, 161.5f }, 14, { 20, 20, 20, 255 }, { 0.5f, 0.5f }, true);
        } else if (blitz_) {
            DrawPanel(190, 142, 290, 34, { 168, 164, 160, 255 });
            static char const* en[ET_COUNT] = { "Sword","Gunner","Jeep","Term","Tank","Truck","Jet","Apache","Plane","Mech" };
            DrawPanel(196, 146, 168, 26, { 245, 245, 245, 255 }, { 90, 90, 90, 255 });
            DrawText((std::string("TYPE: ") + en[std::clamp(sbBlitzType_, 0, ET_COUNT - 1)]).c_str(), { 280, 159 }, 11, { 20, 20, 20, 255 }, { 0.5f, 0.5f }, true);
            DrawPanel(368, 146, 104, 26, { 245, 245, 245, 255 }, { 90, 90, 90, 255 });
            std::snprintf(buf, sizeof(buf), "SPEED %d", sbBlitzSpeed_);
            DrawText(buf, { 420, 159 }, 11, { 20, 20, 20, 255 }, { 0.5f, 0.5f }, true);
        } else if (infiniteDay_) {
            DrawPanel(260, 147, 148, 28, { 168, 164, 160, 255 });
            static char const* names[8] = { "Swords", "Jeeps", "Jets", "Tanks", "Gunners", "Terms", "Apaches", "Mechs" };
            int vals[8] = { sbSword_, sbJeep_, sbJet_, sbTank_, sbGunner_, sbTerm_, sbApache_, sbMech_ };
            for (int k = 0; k < 8; ++k) {
                int col = k / 4, row = k % 4;
                float x0 = col == 0 ? 204.f : 310.f;
                float y0 = 108.f + row * 25.f;
                DrawPanel(x0, y0, 92, 22, { 250, 250, 250, 255 }, { 90, 90, 90, 255 });
                DrawText(names[k], { x0 + 6, y0 + 11 }, 10, { 35, 35, 35, 255 }, { 0.f, 0.5f }, true);
                std::snprintf(buf, sizeof(buf), "- %d +", vals[k]);
                DrawText(buf, { x0 + 62, y0 + 11 }, 11, { 150, 25, 20, 255 }, { 0.5f, 0.5f }, true);
            }
        }
        // checkboxes
        static char const* opts[4] = { "Extra towers", "Infinite money", "God mode", "Fisty McBeefbunch" };
        bool onv[4] = { godoctopussy_, sandboxMoney_, sandboxGod_, godfisty_ };
        float oy[4] = { 250.f, 271.f, 290.f, 310.f };
        static const float ow[4] = { 121.f, 121.f, 153.f, 121.f };
        for (int i = 0; i < 4; ++i) {
            DrawPanel(190, oy[i] - 10, ow[i], 20, { 250, 250, 250, 255 }, { 110, 110, 110, 255 });
            DrawPanel(194, oy[i] - 6, 12, 12, onv[i] ? RGBA8{ 160, 25, 20, 255 } : RGBA8{ 225, 225, 225, 255 }, { 60, 60, 60, 255 });
            DrawText(opts[i], { 211, oy[i] }, 11, { 25, 25, 25, 255 }, { 0.f, 0.5f }, true);
        }
    }
    if (menuPage_ == 6) {
        DrawPanel(166, 76, 320, 258, { 150, 150, 150, 252 }, { 80, 80, 80, 255 });
        DrawText("Click a cheat to toggle it:", { 325, 82 }, 12, { 30, 30, 30, 255 }, { 0.5f, 0.5f }, true);
        static char const* names[9] = { "God mode", "Unlimited ammo", "Unlimited money", "All weapons", "Full wall", "Shorter day length", "More tower slots", "Moonraker", "Fisty McBeefpunch" };
        bool vals[9] = { godmode_, godammo_, godmoney_, showAllWeapons_, godwall_, livingDaylights_, godoctopussy_, moonraker_, godfisty_ };
        for (int i = 0; i < 9; ++i) {
            float y = 112 + i * 24;
            DrawPanel(184, y - 10, 280, 21, i % 2 ? RGBA8{ 60, 60, 60, 255 } : RGBA8{ 42, 42, 42, 255 });
            DrawText(names[i], { 206, y }, 12, { 240, 240, 240, 255 }, { 0.f, 0.5f });
            DrawText(vals[i] ? "ON" : "OFF", { 444, y }, 12, vals[i] ? RGBA8{ 120, 230, 120, 255 } : RGBA8{ 180, 180, 180, 255 }, { 1.f, 0.5f }, true);
        }
    }
    if (showAllWeapons_ || true) {
        // nothing: weapons ownership lives in guns_
    }
}

void Game::DrawWorld(float sunX, float sunY, int groundFrame, int wallFrame, bool showHouse, float shakeX, float shakeY, int slotsToShow, bool showBars) {
    (void)sunX; (void)sunY; (void)showBars;
    bool inMenu = (screen_ == Screen::Menu);
    DrawSpriteFrame(1051, 0, { 324.75f + shakeX, 199.75f + shakeY });
    // the menu timeline places ground 1061 (intro ground); gameplay uses the 3-state 1514 ground
    if (inMenu) DrawSpriteFrame(1061, 0, { 324.95f + shakeX, 258.95f + shakeY });
    else DrawSpriteFrame(1514, std::clamp(groundFrame, 0, 2), { 324.95f + shakeX, 258.95f + shakeY });
    if (gameType_ == 4 && !inMenu) DrawSpriteFrame(1539, 1, { 557.75f + shakeX, 270.10f + shakeY });
    if (showHouse) {
        // house matrix in the SWF is (0.7612, 1.0): stretched vertically, not uniformly scaled
        const float kHouseX = 565.6f + shakeX, kHouseY = 270.85f + shakeY;
        const float kHouseSX = 0.7612f, kHouseSY = 1.0f;
        DrawSpriteFrameStretch(1223, 0, { kHouseX, kHouseY }, kHouseSX, kHouseSY);
        // muzzle flashes (sprite 1222): children flash0..2 of the house, frames 2..6 are the visible flash / fade
        static const float kFlashLX[3] = { -64.65f, -35.85f, -4.3f };
        static const float kFlashLY[3] = { -43.65f, -13.05f, 24.15f };
        static const float kFlashS[3] = { 0.8f, 0.9f, 1.0f };
        for (int i = 0; i < 3; ++i) {
            int ft = houseFlashT_[i];
            if (ft < 2 || ft > 6) continue;
            XY fp{ kHouseX + kFlashLX[i] * kHouseSX, kHouseY + kFlashLY[i] * kHouseSY };
            DrawSpriteFrameStretch(1222, ft, fp, kFlashS[i] * kHouseSX, kFlashS[i] * kHouseSY);
        }
    }
    if (showHouse) DrawSpriteFrame(1232, std::clamp(wallFrame, 0, 5), { 452.45f + shakeX, 240.0f + shakeY });
    for (int i = 0; i < std::min(slotsToShow, 7); ++i) {
        int sf = inMenu ? 0 : slots_[i].frame;
        // menu init parks twrslot3..6 on their blank ("zombie") frame, so only the front 3 slots are visible
        if (inMenu && i >= 3) break;
        if (!inMenu && sf == 0 && i >= twrSlots_) break;
        float sc = inMenu ? kSlotScale[i] : slots_[i].scale;
        if (i == buyHoverSlot_ && screen_ == Screen::Buy && !buyDragging_ && sf != 0) sc += 0.07f;
        DrawSpriteFrame(1299, std::clamp(sf, 0, 8), { slots_[i].x + shakeX, slots_[i].y + shakeY }, 1.f, sc);
    }
    if (gameType_ == 2 && !inMenu) {
        // flag mode markers
        DrawPanel(80 - 3, 299 - 12, 6, 36, { 200, 30, 30, 255 });
        DrawPanel(467 - 3, 266 - 12, 6, 36, { 30, 60, 200, 255 });
    }
}

void Game::DrawHud() {
    auto fillRect = [&](float x, float y, float w, float h, RGBA8 col) {
        Quad().DrawRoundRect(ToScreen({ x + w * 0.5f, y + h * 0.5f }), { w * uiScaleX_, h * uiScaleY_ }, 0.f, col);
    };
    // health bar (left): reference live_fight/live_fight_170.png outer x6..211,y5..24
    fillRect(6, 5, 206, 20, { 0, 0, 0, 255 });
    fillRect(7, 6, 204, 18, { 50, 52, 51, 255 });
    {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%d/%d", int(std::max(0.f, std::round(health_))), int(std::round(maxHealth_)));
        if (health_ < maxHealth_ * 0.25f) fillRect(7, 6, 204, 18, { 90, 0, 0, 130 });
        DrawTextEx(buf, { 111.5f, 15.f }, 19.4f, { 203, 204, 128, 255 }, { 0.5f, 0.5f }, false, 1.065f);
    }
    // ammo bar (right): outer x441..641,y6..25
    fillRect(441, 6, 201, 20, { 0, 0, 0, 255 });
    fillRect(442, 7, 199, 18, { 50, 57, 51, 255 });
    {
        GunDef& g = guns_[std::clamp(curGun_, 0, 11)];
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%d/%d", int(std::max(0.f, std::round(ammo_[std::clamp(gunOut_ - 1, 0, 1)]))), int(std::round(g.maxAmmo)));
        if (reloading_) fillRect(442, 7, 199, 18, { 80, 80, 200, 130 });
        DrawTextEx(buf, { 556.f, 16.f }, 19.4f, { 165, 205, 174, 255 }, { 0.5f, 0.5f }, false, 1.065f);
    }
    // money: reference "$1400" ink x351..428, y5..33 (left-anchored Impact 32)
    {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "$%d", money_);
        // source textfield is right-aligned (DefineEditText 1540 align=1, field right ~x433)
        DrawTextEx(buf, { 429.f, 19.5f }, 32, { 0, 0, 0, 255 }, { 1.f, 0.5f }, false, 0.975f);
    }
    // info box: reference white @41% rounded rect x545.5..643.5, y35..104
    Quad().DrawRoundRect(ToScreen({ 594.5f, 69.5f }), { 99.f * uiScaleX_, 69.f * uiScaleY_ }, 7.f * uiScale_, { 255, 255, 255, 105 });
    {
        char buf[64];
        static const float ly[3] = { 46.5f, 61.5f, 76.5f };
        static char const* labels[3] = { "Shield:", "Gunmen:", "Repairmen:" };
        int vals[3] = { int(std::round((1.f - shieldMod_) * 100.f)), gunmen_, repairmen_ };
        for (int i = 0; i < 3; ++i) {
            DrawTextEx(labels[i], { 610.5f, ly[i] }, 12.f, { 60, 60, 60, 255 }, { 1.f, 0.5f }, true, 0.915f);
            if (i == 0) std::snprintf(buf, sizeof(buf), "%d%%", vals[i]);
            else std::snprintf(buf, sizeof(buf), "%d", vals[i]);
            DrawTextEx(buf, { 624.3f, ly[i] }, 12.f, { 60, 60, 60, 255 }, { 0.5f, 0.5f }, true, 0.87f);
        }
        if (gameType_ == 1) std::snprintf(buf, sizeof(buf), "Day %d", day_);
        else if (gameType_ == 2) std::snprintf(buf, sizeof(buf), "Flag");
        else if (gameType_ == 3) std::snprintf(buf, sizeof(buf), "Sparta");
        else if (gameType_ == 4) std::snprintf(buf, sizeof(buf), "Zombies");
        else if (gameType_ == 5) std::snprintf(buf, sizeof(buf), "Music");
        else std::snprintf(buf, sizeof(buf), "Sandbox");
        DrawTextEx(buf, { 592.5f, 94.5f }, 14.f, { 60, 60, 60, 255 }, { 0.5f, 0.5f }, true, 0.98f);
    }
    // timer/stats for minigames at top-center-left
    if (gameType_ == 2 || gameType_ == 4) {
        char buf[64];
        if (gameType_ == 2) std::snprintf(buf, sizeof(buf), "%d:%02d", zminutes_, zseconds_);
        else {
            int rem = std::max(0, ztarget_ - (zminutes_ * 60 + zseconds_));
            std::snprintf(buf, sizeof(buf), "%d:%02d", rem / 60, rem % 60);
        }
        DrawText(buf, { 435, 58 }, 20, (gameType_ == 4 && zminutes_ * 60 + zseconds_ >= ztarget_) ? RGBA8{ 60,140,220,255 } : RGBA8{ 255,255,255,255 }, { 0.5f, 0.5f }, true);
    }
    if (gameType_ == 3) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "KILL %d/300", spartansKilled_);
        DrawText(buf, { 440, 58 }, 20, { 255, 240, 200, 255 }, { 0.5f, 0.5f }, true);
    }
    // volume button
    DrawSpriteFrame(1586, masterVolume_ > 0.5 ? 0 : 1, { 627.05f, 376.05f });
}

void Game::DrawEnemy(Enemy const& e) {
    if (e.alpha <= 0.01f) return;
    RGBA8 col{ 255, 255, 255, 255 };
    if (e.type == ET_JEEP && e.badGuy) col = { 255, 190, 190, 255 };
    if (e.onFire && (tickCount_ & 2)) col = { 255, 190, 110, 255 };
    // subtle hit flash while falling
    if (e.action == 4 && e.type == ET_JET) {
        DrawEnemyFrame(e, { e.x, e.y }, e.alpha, { 160, 160, 160, 255 });
    } else {
        DrawEnemyFrame(e, { e.x, e.y }, e.alpha, col);
    }
    if (e.onFire) {
        DrawSpriteFrame(478, 0, { e.x, e.y - 8.f }, 0.8f, 0.8f);
    }
    if (gameType_ == 3 && e.type == ET_SWORD && e.action != 4 && e.x > 0 && e.x < 650) {
        // health pips not shown in original; keep clean
    }
    if (gameType_ == 5 && e.type == ET_SWORD && e.action != 4) {
        static char const* noteNames[17] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B","C5","C#5","D5","D#5","E5" };
        int idx = std::clamp((e.flameShotTicks - 65), 0, 16);
        DrawText(noteNames[idx], { std::clamp(e.x, 10.f, 640.f), e.y - 28.f }, 14, { 255, 255, 220, 255 }, { 0.5f, 0.5f }, true);
    }
}

void Game::DrawProjectiles() {
    for (auto const& p : projectiles_) {
        if (p.kind == 0) DrawSpriteFrame(465, 0, { p.x, p.y }, 1.f, 1.0f, p.angle);
        else if (p.kind == 1) DrawSpriteFrame(564, 0, { p.x, p.y }, 1.f, 1.5f, p.rot * kPi / 180.f);
        else if (p.kind == 2) DrawSpriteFrame(461, 0, { p.x, p.y }, 1.f, 1.5f, p.angle);
        else if (p.kind == 3) DrawSpriteFrame(463, 0, { p.x, p.y }, 1.f, 1.5f, p.angle);
        else if (p.kind == 6) DrawSpriteFrame(458, 0, { p.x, p.y }, 1.f, 1.5f, p.angle);
        else if (p.kind == 5) DrawSpriteFrame(562, 0, { p.x, p.y }, 1.f, 1.5f, p.rot * kPi / 180.f);
        else if (p.kind == 4) {
            DrawSpriteFrame(662, std::clamp(p.ticks - 1, 0, 64), { p.x, p.y }, 1.f, 1.f);
        }
    }
}

void Game::DrawEffects() {
    for (auto const& fx : effects_) {
        if (fx.kind == 0) {
            // puffdust (245): scale starts at 10% and grows 5% per tick
            float sc = (10.f + 5.f * fx.ticks) / 100.f;
            DrawSpriteFrame(245, 0, { fx.x, fx.y }, std::max(0.f, fx.alpha), sc);
        } else if (fx.kind == 1) {
            // puffblood (248): red mist cloud
            float sc = (10.f + 5.f * fx.ticks) / 100.f;
            DrawSpriteFrame(248, 0, { fx.x, fx.y }, std::max(0.f, fx.alpha), sc);
        } else if (fx.kind == 2) {
            DrawSpriteFrame(658, 0, { fx.x, fx.y }, std::max(0.f, fx.alpha), 1.f);
        } else if (fx.kind == 3) {
            DrawSpriteFrame(478, 0, { fx.x, fx.y }, std::max(0.f, fx.alpha), fx.param > 0.f ? fx.param : 1.f);
        } else if (fx.kind == 11) {
            DrawSpriteFrame(478, 0, { fx.x, fx.y }, std::max(0.f, fx.alpha), fx.param > 0.f ? fx.param : 0.45f, fx.rot * kPi / 180.f);
        } else if (fx.kind == 12) {
            DrawSpriteFrame(549, 0, { fx.x, fx.y }, std::max(0.f, fx.alpha), fx.param > 0.f ? fx.param : 1.f);
        } else if (fx.kind == 4) {
            DrawSpriteFrame(587, 0, { fx.x, fx.y }, fx.alpha, 1.f);
        } else if (fx.kind == 5) {
            DrawSpriteFrame(589, std::clamp(fx.ticks - 1, 0, 37), { fx.x, fx.y }, 1.f, 1.f);
        } else if (fx.kind == 7) {
            DrawSpriteFrame(525, 0, { fx.x, fx.y }, std::max(0.f, fx.alpha), 1.f);
        } else if (fx.kind == 8) {
            DrawSpriteFrame(fx.texId, 0, { fx.x, fx.y }, std::max(0.f, fx.alpha), 1.f, fx.rot * kPi / 180.f);
        } else if (fx.kind == 9) {
            DrawSpriteFrame(477, 0, { fx.x, fx.y }, std::max(0.f, fx.alpha), 1.f);
        } else if (fx.kind == 6) {
            RGBA8 col = fx.param >= 0 ? RGBA8{ 140, 255, 140, uint8_t(255 * fx.alpha) } : RGBA8{ 255, 90, 70, uint8_t(255 * fx.alpha) };
            DrawText(fx.param >= 0 ? "+$100" : "-$100", { fx.x, fx.y }, 16, col, { 0.5f, 0.5f }, true);
        }
    }
    if (laserBeamT_ > 0.f) {
        float dx = laserBeamX1_ - laserBeamX0_, dy = laserBeamY1_ - laserBeamY0_;
        float len = std::sqrt(dx * dx + dy * dy);
        float ang = std::atan2(dy, dx);
        if (len > 1.f) {
            XY mid{ (laserBeamX0_ + laserBeamX1_) * 0.5f, (laserBeamY0_ + laserBeamY1_) * 0.5f };
            float a = std::min(1.f, laserBeamT_ / 6.f);
            Quad().DrawRoundRect(ToScreen(mid), { len * (uiScaleX_ + uiScaleY_) * 0.5f, 6.f * uiScale_ }, 1.f, { 255, 40, 30, uint8_t(220 * a) }, 0, {}, { 0.5f, 0.5f }, ang);
            Quad().DrawRoundRect(ToScreen(mid), { len * (uiScaleX_ + uiScaleY_) * 0.5f, 2.f * uiScale_ }, 1.f, { 255, 240, 200, uint8_t(240 * a) }, 0, {}, { 0.5f, 0.5f }, ang);
        }
    }
}

void Game::DrawTowerSlot(int i) {}

void Game::DrawFight() {
    DrawWorld(0, 0, gameType_ == 2 ? 1 : (gameType_ == 5 ? 2 : 0), wallLvl_ - 1, true, rootShakeX_, rootShakeY_, twrSlots_, true);
    // sort enemies by depth so closer (lower) units overlap those behind
    std::vector<Enemy const*> order;
    order.reserve(enemies_.size());
    for (auto const& e : enemies_) order.push_back(&e);
    std::stable_sort(order.begin(), order.end(), [](Enemy const* a, Enemy const* b) {
        auto depth = [](Enemy const* e) {
            float d = e->y;
            if (e->type == ET_JET) d += 120.f;
            if (e->type == ET_APACHE) d += 90.f;
            if (e->type == ET_PLANE) d += 200.f;
            if (e->type == ET_MECH) d += 50.f;
            if (e->type == ET_TRUCK) d += 13.f;
            if (e->type == ET_TANK) d += 3.f;
            return d;
        };
        return depth(a) < depth(b);
    });
    for (auto e : order) DrawEnemy(*e);
    DrawProjectiles();
    DrawEffects();
    DrawHud();
    // gun loadout hint + reticle
    {
        int w1 = gun1_, w2 = gun2_;
        char buf[96];
        if (w2 < 12) std::snprintf(buf, sizeof(buf), "[Z] %s   |   %s", guns_[w1].title, guns_[w2].title);
        else std::snprintf(buf, sizeof(buf), "[Z] %s", guns_[w1].title);
        DrawText(buf, { 8, 30 }, 10, { 250, 235, 200, 230 }, { 0.f, 0.5f }, true);
        if (reloading_) {
            DrawText("RELOADING...", { 325, 54 }, 15, { 255, 230, 160, 240 }, { 0.5f, 0.5f }, true);
        }
    }
    if (!victory_ && !defeat_ && !paused_) {
        // reticle follows the virtual mouse; recoil bloom scales it like redicle.crosshair
        DrawSpriteFrame(241, curGun_ == 7 ? 1 : 0, { mouse_.x, mouse_.y }, 1.f, 1.f + redicleSize_ / 100.f);
    }
    // pause overlay
    if (paused_) {
        DrawPanel(0, 0, 650, 400, { 0, 0, 0, 130 });
        DrawText("PAUSED", { 325, 190 }, 46, { 240, 235, 220, 255 }, { 0.5f, 0.5f }, true);
        DrawText("P / ESC to resume", { 325, 240 }, 14, { 230, 230, 230, 230 });
    }
    DrawOverlay();
}

void Game::DrawFisty() {
    DrawWorld(0, 0, 0, wallLvl_ - 1, false, rootShakeX_, rootShakeY_, 0, false);
    std::vector<Enemy const*> order;
    for (auto const& e : enemies_) order.push_back(&e);
    std::stable_sort(order.begin(), order.end(), [](Enemy const* a, Enemy const* b) { return a->y < b->y; });
    for (auto e : order) DrawEnemy(*e);
    DrawEffects();
    // UI: timer and money
    char buf[64];
    std::snprintf(buf, sizeof(buf), "0:%02d", std::max(0, zseconds_));
    DrawText(buf, { 40, 22 }, 28, { 255, 240, 200, 255 }, { 0.f, 0.5f }, true);
    std::snprintf(buf, sizeof(buf), "$%d", money_);
    DrawText(buf, { 640, 18 }, 22, { 255, 240, 200, 255 }, { 1.f, 0.5f }, true);
    DrawText("CLICK (or X) to punch jeeps!  ESC pauses", { 325, 388 }, 12, { 255, 255, 255, 230 }, { 0.5f, 0.5f }, true);
    if (!victory_ && !defeat_ && !paused_) {
        // fist marker
        Quad().DrawRing(ToScreen({ mouse_.x, std::max(mouse_.y, 250.f) }), 40.f * uiScale_, 0.86f, { 255, 220, 120, 200 }, 2.f * uiScale_);
    }
    if (paused_) {
        DrawPanel(0, 0, 650, 400, { 0, 0, 0, 130 });
        DrawText("PAUSED", { 325, 190 }, 46, { 240, 235, 220, 255 }, { 0.5f, 0.5f }, true);
    }
    DrawOverlay();
}

void Game::DrawBuy() {
    DrawWorld(0, 0, gameType_ == 2 ? 1 : (gameType_ == 5 ? 2 : 0), wallLvl_ - 1, gameType_ != 7, 0.f, 0.f, twrSlots_, true);
    DrawHud();
    DrawBuyPanel();
    if (helpOpen_) {
        DrawPanel(486, 150, 158, 118, { 235, 232, 225, 245 }, { 90, 90, 90, 255 });
        DrawText("HELP", { 565, 166 }, 16, { 90, 90, 90, 255 });
        if (helpPage_ == 1) {
            DrawText("Buy a tower, then", { 565, 196 }, 11, { 30, 30, 30, 255 });
            DrawText("click a ground slot", { 565, 214 }, 11, { 30, 30, 30, 255 });
            DrawText("to place it.", { 565, 232 }, 11, { 30, 30, 30, 255 });
        } else {
            DrawText("Click BUY then place", { 565, 196 }, 11, { 30, 30, 30, 255 });
            DrawText("the gun on slot 1/2.", { 565, 214 }, 11, { 30, 30, 30, 255 });
            DrawText("Click to close.", { 565, 236 }, 10, { 80, 80, 80, 255 });
        }
        if (mousePressed_) { /* consumed at top of TickBuy? handled here for convenience */ }
    }
}

void Game::DrawOverlay() {
    if (screen_ == Screen::Fade) {
        // day title card on a black fade
        float t = float(fadeTicks_) / float(fadeWait_);
        float a = t < 0.15f ? t / 0.15f : (t > 0.85f ? (1.f - t) / 0.15f : 1.f);
        DrawPanel(0, 120, 650, 160, { 0, 0, 0, uint8_t(170 * a) });
        char buf[64];
        char const* label = "DAY";
        if (gameType_ == 2) label = "DEFEND!";
        else if (gameType_ == 3) label = "KILL 300";
        else if (gameType_ == 4) label = "LAST FOR 3:00";
        else if (gameType_ == 5) label = "ENTERTAIN!";
        else if (gameType_ == 6) label = "SANDBOX";
        else if (gameType_ == 7) label = "GET 'EM FISTY";
        if (gameType_ == 1) std::snprintf(buf, sizeof(buf), "DAY %d", day_);
        else std::snprintf(buf, sizeof(buf), "%s", label);
        DrawText(buf, { 325, 200 }, 56, { 235, 230, 215, uint8_t(255 * a) }, { 0.5f, 0.5f }, true);
    }
    if (!victory_ && !defeat_) return;
    float a = std::min(1.f, gameOverTicks_ / 24.f);
    DrawPanel(0, 0, 650, 400, { 0, 0, 0, uint8_t(140 * a) });
    if (victory_) {
        DrawText("DAY SURVIVED!", { 325, 140 }, 46, { 255, 235, 170, uint8_t(255 * a) }, { 0.5f, 0.5f }, true);
        if (!victoryScore_.empty()) DrawText(("SCORE  " + victoryScore_).c_str(), { 325, 210 }, 24, { 255, 255, 255, uint8_t(255 * a) }, { 0.5f, 0.5f }, true);
        DrawText(gameType_ == 1 || gameType_ == 6 ? "CLICK / ENTER  ->  SHOP" : "CLICK / ENTER  ->  MAIN MENU", { 325, 300 }, 16, { 240, 240, 240, uint8_t(240 * a) }, { 0.5f, 0.5f }, true);
    } else {
        DrawText("YOU DIED", { 325, 140 }, 56, { 210, 40, 35, uint8_t(255 * a) }, { 0.5f, 0.5f }, true);
        DrawText("CLICK / ENTER  ->  CONTINUE", { 325, 300 }, 16, { 240, 240, 240, uint8_t(240 * a) }, { 0.5f, 0.5f }, true);
    }
}

void Game::DrawBuyInfoBox() {}

void Game::DrawBuyPanel() {
    // main panel from symbol 1777 (timeline anchor 221.85,216.45), 4x-sampled
    DrawSpriteFrame(1777, 0, { 221.85f, 216.45f });
    auto fillRect = [&](float x, float y, float w, float h, RGBA8 col) {
        Quad().DrawRoundRect(ToScreen({ x + w * 0.5f, y + h * 0.5f }), { w * uiScaleX_, h * uiScaleY_ }, 0.f, col);
    };

    static const float bx[4] = { 212.9f, 272.9f, 332.9f, 392.9f };
    static const float by[3] = { 99.85f, 149.85f, 199.85f };
    static int tmap[12] = { 2, 4, 3, 1, 5, 6, 7, 0, 0, 0, 0, 0 };           // button1..7 -> tower frame ids
    auto drawTile = [&](XY c, float sc, float alpha) {
        // 1730 tile uses the 1734 307x222 canvas: its visible center is (-27,+13.5) texture
        // pixels from the anchor, so shift the draw point by (+6.75,-3.375) stage px at sc=1.
        RGBA8 col{ 255, 255, 255, 255 };
        if (alpha < 0.999f) {
            // textures are premultiplied; premultiply the vertex colour too so the whole
            // tile fades like the original button clip's _alpha instead of brightening.
            uint8_t v = uint8_t(std::clamp(alpha * 255.f, 0.f, 255.f));
            col = { v, v, v, 255 };
        }
        DrawSpriteFrame(1730, 0, { c.x + 6.75f * sc, c.y - 3.375f * sc }, alpha, sc, 0.f, col);
    };
    auto drawGunIcon = [&](int frame, XY c, float sc, float alpha = 1.f) {
        // 1733 gunicon frames share the same canvas and art center as the tile.
        RGBA8 col{ 255, 255, 255, 255 };
        if (alpha < 0.999f) {
            // premultiplied texture + premultiplied vertex colour for a clean clip fade
            uint8_t v = uint8_t(std::clamp(alpha * 255.f, 0.f, 255.f));
            col = { v, v, v, 255 };
        }
        DrawSpriteFrame(1733, frame - 1, { c.x + 6.75f * sc, c.y - 3.375f * sc }, alpha, sc, 0.f, col);
    };
    // Dynamic shelf buttons, painted back-to-front by current hover scale so an enlarged
    // cell always covers its neighbours (original swaps it to the highest depth on hover).
    int drawOrder[12];
    for (int i = 0; i < 12; ++i) drawOrder[i] = i;
    std::stable_sort(drawOrder, drawOrder + 12, [&](int a, int b) { return buyBtnScale_[a] < buyBtnScale_[b]; });
    for (int oi = 0; oi < 12; ++oi) {
        int bi = drawOrder[oi];
        int r = bi / 4, c = bi % 4;
        XY cp{ bx[c], by[r] };
        float sc = std::max(0.02f, buyBtnScale_[bi] / 100.f);
        if (!buyTowerTab_) {
            int wi = kGunShelfOrder[bi];
            bool owned = guns_[wi].have;
            drawTile(cp, sc, owned ? 1.f : 0.4f);
            drawGunIcon(kGunFrame[wi], cp, sc, owned ? 1.f : 0.65f);
        } else {
            int tf = tmap[bi];
            if (tf > 0) {
                bool canBuy = money_ >= kTower[tf].cost;
                drawTile(cp, sc, canBuy ? 1.f : 0.4f);
                drawGunIcon(kTowerFrame[tf], cp, sc, canBuy ? 1.f : 0.45f);
            } else {
                drawTile(cp, sc, 0.4f);
            }
        }
    }
    // loadout slots 1 & 2: exact 1730 tile at original button13 1.46 / button14 1.1 scales
    drawTile({ 60.4f, 315.85f }, 1.46f, 1.f);
    if (gun1_ >= 0 && gun1_ < 12) drawGunIcon(kGunFrame[gun1_], { 60.4f, 315.85f }, 1.46f, 1.f);
    drawTile({ 129.4f, 322.85f }, 1.1f, 1.f);
    if (gun2_ >= 0 && gun2_ < 12) drawGunIcon(kGunFrame[gun2_], { 129.4f, 322.85f }, 1.1f, 1.f);

    // dynamic house prices on the left: keep the 4x baked block/labels/icons from 1777,
    // only cover the baked "$100" placeholder and redraw the current price.
    {
        float cy[4] = { 108.5f, 158.5f, 208.5f, 258.5f };
        int costs[4] = { gunmanCost_, repairmanCost_, wallCost_, 100 };
        char b[32];
        for (int k = 0; k < 4; ++k) {
            RGBA8 bg = (k == 0) ? RGBA8{ 125, 124, 119, 255 } : RGBA8{ 103, 101, 100, 255 };
            fillRect(26.f, 98.5f + k * 50.f, 52.f, 20.f, bg);
            std::snprintf(b, sizeof(b), "$%d", costs[k]);
            DrawTextEx(b, { 53.f, cy[k] }, 15.4f, { 21, 21, 21, 255 }, { 0.5f, 0.5f }, false, 1.14f);
        }
    }
    // ----- info panel: bounds measured on original live_buy/buy55.png (x184..421,y236..379) -----
    DrawPanel(184, 236, 238, 144, { 50, 52, 52, 255 }, { 28, 28, 28, 255 });
    static const float uy[3] = { 275.f, 296.5f, 317.f };
    static const float barC[3] = { 273.5f, 294.5f, 315.5f };
    // one upgrade row: name right-aligned to x248, bar outer x253..349, value centered ~x300, price right-aligned x396
    auto drawUpgradeRow = [&](int u, char const* name, float val, float ratio, char const* costText, bool maxed) {
        ratio = std::clamp(ratio, 0.f, 1.f);
        DrawTextEx(name, { 248.5f, uy[u] }, 11.9f, { 240, 240, 240, 255 }, { 1.f, 0.5f }, false, 0.975f);
        fillRect(253.f, barC[u] - 7.5f, 97.f, 15.f, { 31, 31, 31, 255 });
        fillRect(254.f, barC[u] - 6.5f, 95.f, 13.f, { 103, 104, 104, 255 });
        if (ratio > 0.f) fillRect(254.f, barC[u] - 6.5f, 95.f * ratio, 13.f, { 225, 225, 225, 255 });
        DrawTextEx(FloatStr(val).c_str(), { 300.5f, barC[u] + 1.1f }, 11.5f, { 12, 12, 12, 255 }, { 0.5f, 0.5f }, false, 1.014f);
        DrawTextEx(maxed ? "MAX" : costText, { 396.5f, uy[u] }, 12.2f, { 240, 240, 240, 255 }, { 1.f, 0.5f }, false, 1.01f);
    };
    auto drawInfoButton = [&](char const* label, bool enabled) {
        DrawPanel(363, 352, 52, 22, enabled ? RGBA8{ 88, 90, 89, 255 } : RGBA8{ 66, 68, 68, 255 }, { 20, 22, 22, 255 });
        DrawText(label, { 389, 363 }, 14, enabled ? RGBA8{ 16, 18, 18, 255 } : RGBA8{ 42, 44, 44, 255 }, { 0.5f, 0.5f }, true);
    };
    bool noInfo = false;
    if (!buyTowerTab_) {
        if (buySelGun_ < 0 || buySelGun_ >= 12) noInfo = true;
        else {
            GunDef& g = guns_[buySelGun_];
            DrawTextEx(g.title, { 191.f, 254.f }, 20.3f, { 240, 240, 240, 255 }, { 0.f, 0.5f }, false, 0.94f);
            if (!g.have) {
                char b[32]; std::snprintf(b, sizeof(b), "$%d", g.cost);
                DrawTextEx(b, { 414, 254.f }, 20.3f, { 240, 240, 240, 255 }, { 1.f, 0.5f }, false, 0.94f);
                static char const* desc[12] = {
                    "Every game has a starting pistol. You\ncan upgrade it if you want, weirdo, or\nyou could just buy a new gun.",
                    "A drive-by favorite, the uzi is an\naffordable, fully automatic solution to all\nyour semi-automatic problems.",
                    "You're standard automatic rifle.\nAccurate and powerful. A step\nabove that cute lil' uzi.",
                    "Rednecks and zombie slayers agree,\nshotguns are always a good decision.\nDon't forget... shop smart, shop S-Mart.",
                    "A ballsier, automatic version of the\ncombat shotgun. For when you really\nneed to call down the rain.",
                    "Perfect for getting rid of termites, hilarious\nWWII reenactments with friends, or even when\nyour son's little league game runs long. The\nflame thrower. Don't leave home without it.",
                    "Powerful machine gun with a huge magazine.",
                    "There's a chainsaw?  Sweet!",
                    "Perfect for launching grenades.",
                    "This baby focuses a satellite mounted\nlaser at your feeble enemies and\npromptly deatomizes them.",
                    "Handheld tele-geo-dynamics manipulating\noscillator generator capable of knocking\ndown troops and damaging vehicles",
                    "A gun so big it overlaps the buy button."
                };
                // draw the original copy in its authored line breaks
                char const* p = desc[std::clamp(buySelGun_, 0, 11)];
                int line = 0;
                while (*p && line < 5) {
                    char lbuf[128]; int n = 0;
                    while (*p && *p != '\n' && n < 127) lbuf[n++] = *p++;
                    lbuf[n] = 0;
                    if (*p == '\n') ++p;
                    DrawTextEx(lbuf, { 191.f, 278.5f + line * 15.6f }, 11.0f, { 190, 190, 190, 255 }, { 0.f, 0.5f }, true, 1.f);
                    ++line;
                }
                drawGunIcon(kGunFrame[buySelGun_], { 224.f, 351.5f }, 1.66f, 1.f);
                drawInfoButton("BUY", money_ >= g.cost);
            } else {
                drawGunIcon(kGunFrame[buySelGun_], { 224.f, 351.5f }, 1.66f, 1.f);
                auto valOf = [&](int key)->float {
                    switch (key) { case GK_MAXAMMO: return g.maxAmmo; case GK_ACC: return g.acc; case GK_RELOAD: return g.reload; case GK_SHOTS: return g.shots;
                    case GK_DMG: return g.dmg; case GK_SPREAD: return g.spread; case GK_WAIT: return g.wait; case GK_RAD: return g.rad;
                    case GK_RELOADTO: return g.reloadTo; default: return 0.f; }
                };
                for (int u = 0; u < 3; ++u) {
                    float val = valOf(g.up[u].key);
                    float ratio = (g.up[u].maxv > g.up[u].orig) ? (val - g.up[u].orig) / (g.up[u].maxv - g.up[u].orig) : 0.f;
                    char cb[24]; std::snprintf(cb, sizeof(cb), "$%d", int(g.up[u].cost));
                    bool maxed = val >= g.up[u].maxv - 0.0001f;
                    drawUpgradeRow(u, g.up[u].name, val, ratio, cb, maxed);
                }
                DrawTextEx("Owned", { 414.f, 362.f }, 20.4f, { 71, 73, 73, 255 }, { 1.f, 0.5f }, false, 0.90f);
            }
        }
    } else {
        int tf = buySelGun_;
        if (buySelIsTower_ && buySelSlot_ >= 0) tf = slots_[buySelSlot_].frame;
        if (tf < 1 || tf > 7) {
            // towers tab with no selection: source keeps previous info cleared
            noInfo = true;
        } else {
            auto const& td = kTower[tf];
            DrawTextEx(td.title, { 191.f, 254.f }, 20.3f, { 240, 240, 240, 255 }, { 0.f, 0.5f }, false, 0.94f);
            bool selling = buySelIsTower_ && buySelSlot_ >= 0;
            drawGunIcon(kTowerFrame[std::clamp(tf, 1, 7)], { 224.f, 351.5f }, 1.66f, 1.f);
            if (!selling) {
                // unowned tower: original shows cost + a short authored description + BUY
                char b[32]; std::snprintf(b, sizeof(b), "$%d", td.cost);
                DrawTextEx(b, { 414, 254.f }, 20.3f, { 240, 240, 240, 255 }, { 1.f, 0.5f }, false, 0.94f);
                char const* p = td.info;
                int line = 0;
                while (*p && line < 5) {
                    char lbuf[128]; int n = 0;
                    while (*p && *p != '\n' && n < 127) lbuf[n++] = *p++;
                    lbuf[n] = 0;
                    if (*p == '\n') ++p;
                    DrawTextEx(lbuf, { 191.f, 278.5f + line * 15.6f }, 11.0f, { 190, 190, 190, 255 }, { 0.f, 0.5f }, true, 1.f);
                    ++line;
                }
                drawInfoButton("BUY", money_ >= td.cost);
            } else {
                for (int u = 0; u < 3; ++u) {
                    if (td.upKey[u] == 0) continue;
                    float val = slots_[buySelSlot_].v[u];
                    float ratio = (td.maxv[u] > td.init[u]) ? (val - td.init[u]) / (td.maxv[u] - td.init[u]) : 0.f;
                    int uc = slots_[buySelSlot_].upCost[u];
                    char cb[24]; std::snprintf(cb, sizeof(cb), "$%d", uc);
                    bool maxed = val >= td.maxv[u] - 0.0001f;
                    drawUpgradeRow(u, td.upName[u], val, ratio, cb, maxed);
                }
                drawInfoButton("SELL", true);
            }
        }
    }
    if (noInfo) {
        // clear info text area to match clearinfo()
        DrawText("", { 200, 250 }, 10, { 0, 0, 0, 0 });
    }

    // dragging icon follows cursor
    if (buyDragging_) {
        if (!buyTowerTab_) {
            if (buyDragGun_ >= 0 && buyDragGun_ < 12) drawGunIcon(kGunFrame[buyDragGun_], { buyDragX_, buyDragY_ }, 1.5f, 0.85f);
        } else {
            int tf = std::clamp(buyDragGun_, 1, 7);
            drawGunIcon(kTowerFrame[tf], { buyDragX_, buyDragY_ }, 1.4f, 0.85f);
            if (buyHoverSlot_ >= 0) Quad().DrawRing(ToScreen({ slots_[buyHoverSlot_].x, slots_[buyHoverSlot_].y - 20.f }), 30.f * uiScale_, 0.9f, { 120, 255, 120, 220 }, 2.f * uiScale_);
        }
    }
    // loadout drag hints
    if (buyDragging_ && !buyTowerTab_) {
        DrawPanel(0, 0, 0, 0, { 0, 0, 0, 0 });
    }
}

void Game::DrawStats() {
    DrawWorld(0, 0, 0, wallLvl_ - 1, true, 0, 0, twrSlots_, false);
    DrawPanel(0, 0, 650, 400, { 0, 0, 0, 120 });
    DrawText("SERVICE RECORD", { 325, 30 }, 28, { 255, 235, 180, 255 }, { 0.5f, 0.5f }, true);
    DrawPanel(30, 70, 590, 280, { 210, 205, 195, 240 }, { 60, 60, 60, 255 });
    DrawText("DAY", { 70, 95 }, 14, { 30, 30, 30, 255 });
    DrawText("EARNED", { 190, 95 }, 14, { 30, 30, 30, 255 });
    DrawText("CASH", { 310, 95 }, 14, { 30, 30, 30, 255 });
    DrawText("DAMAGE", { 430, 95 }, 14, { 30, 30, 30, 255 });
    DrawText("REPAIRS", { 560, 95 }, 14, { 30, 30, 30, 255 });
    int row = 0;
    for (auto const& kv : stats_) {
        if (row >= 8) break;
        float y = 120 + row * 24;
        char b[32];
        std::snprintf(b, sizeof(b), "%d", kv.first); DrawText(b, { 70, y }, 13, { 30, 30, 30, 255 });
        std::snprintf(b, sizeof(b), "$%.0f", kv.second[0]); DrawText(b, { 190, y }, 13, { 30, 30, 30, 255 });
        std::snprintf(b, sizeof(b), "$%.0f", kv.second[1]); DrawText(b, { 310, y }, 13, { 30, 30, 30, 255 });
        std::snprintf(b, sizeof(b), "%.0f", kv.second[2]); DrawText(b, { 430, y }, 13, { 30, 30, 30, 255 });
        std::snprintf(b, sizeof(b), "%.0f", kv.second[3]); DrawText(b, { 560, y }, 13, { 30, 30, 30, 255 });
        row++;
    }
    DrawText("ESC / CLICK -> BACK", { 555, 372 }, 12, { 255, 255, 255, 230 }, { 0.5f, 0.5f }, true);
}

void Game::DrawGraph() { DrawStats(); }

void Game::TickFisty() {
    if (!dayGo_ || paused_) return;
    if (mousePressed_ && MouseIn(610, 360, 645, 393)) {
        mousePressed_ = false;
        masterVolume_ = masterVolume_ > 0.5 ? 0.0 : 1.0;
        SetMasterVolume(float(masterVolume_));
        return;
    }
    if (KeyPressed(GLFW_KEY_D)) day_++;
    if (KeyPressed(GLFW_KEY_G)) { screen_ = Screen::Graph; return; }
    if (KeyPressed(GLFW_KEY_SPACE) && zseconds_ < 1) { victoryScore_ = std::to_string(money_); YouWin(); return; }
    // countdown from 0:60
    if (zseconds_ > 0) {
        ztimer_++;
        if (ztimer_ > 31) {
            ztimer_ = 0; zseconds_--;
            if (zseconds_ < 1) { victoryScore_ = std::to_string(money_); YouWin(); return; }
        }
    }
    // punch on mouse down or X key
    if (mousePressed_ || KeyPressed(GLFW_KEY_X)) {
        float px = mouse_.x, py = std::max(mouse_.y, 250.f);
        float rad = 40.f, dmg = 4.f;
        for (auto& e : enemies_) {
            if (e.type != ET_JEEP || e.action == 4) continue;
            float dx = (px - e.x) * 0.5f, dy = py - e.y;
            float d = std::sqrt(dx * dx + dy * dy);
            if (d < rad) EnemyBoomHit(e.type, e.idx, rad / std::max(d, 1.f) * dmg, -1, px, py, rad);
        }
        shaking_ = true; shake_ = 15.f; PlaySound("fist", 0.8f);
        mousePressed_ = false;
    }
    // jeep movement
    for (auto& e : enemies_) {
        if (e.type != ET_JEEP) continue;
        if (e.action == 0) {
            if (e.dir == 0) {
                if (e.x > e.tx) { int idx = e.idx; ResetEnemy(e); e.idx = idx; e.badGuy = false; }
                if (e.x > -250.f && !e.sounded) { e.sounded = true; PlaySound("jeepgo", 0.5f); }
            } else {
                if (e.x < e.tx) { int idx = e.idx; ResetEnemy(e); e.idx = idx; }
                if (e.x < 700.f && !e.sounded) { e.sounded = true; PlaySound("jeepgo", 0.5f); }
            }
            e.x += e.speed;
        }
        TickEnemyAnim(e);
    }
    while (pendingBadJeeps_ > 0) {
        pendingBadJeeps_--;
        Enemy ne; ne.type = ET_JEEP; ne.idx = enemyCount_[ET_JEEP]++;
        ne.badGuy = true;
        ResetEnemy(ne);
        ne.badGuy = true;
        enemies_.push_back(ne);
    }
    UpdateEffects();
    if (shaking_ && fxOn_) {
        rootShakeX_ = float(RandInt(0, std::max(1, int(shake_)))) - shake_ * 0.5f;
        rootShakeY_ = float(RandInt(0, std::max(1, int(shake_)))) - shake_ * 0.5f;
        shake_ -= 0.5f;
        if (shake_ < 1.f) { shake_ = 0.f; rootShakeX_ = rootShakeY_ = 0.f; shaking_ = false; }
    } else { rootShakeX_ = rootShakeY_ = 0.f; }
}

} // namespace st
