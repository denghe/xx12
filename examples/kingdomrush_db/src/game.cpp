#include "game.h"

#include "xx_frame.h"
#include "xx_shader_quad.h"
#include "xx_capture.h"
#include "data_text.h"
#include "data_backgrounds.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>

namespace kr {

using namespace xx;

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr int kTickRate = 30;
constexpr float kTickDt = 1.f / kTickRate;
constexpr int kNodeMargin = 10;
constexpr int kExitAhead = 7;
constexpr float kRangeRatio = 0.7f;
constexpr int kBuildTime = 30;

std::mt19937& Rng() {
    static std::mt19937 rng{ 0x5EED1234u };
    return rng;
}

int RandInt(int a, int b) {
    if (b <= a) return a;
    std::uniform_int_distribution<int> d(a, b);
    return d(Rng());
}

float RandF(float a, float b) {
    std::uniform_real_distribution<float> d(a, b);
    return d(Rng());
}

float Len(XY v) { return std::sqrt(v.x * v.x + v.y * v.y); }

RGBA8 Lerp(RGBA8 a, RGBA8 b, float t) {
    return RGBA8{
        uint8_t(a.r + (b.r - a.r) * t), uint8_t(a.g + (b.g - a.g) * t),
        uint8_t(a.b + (b.b - a.b) * t), uint8_t(a.a + (b.a - a.a) * t)
    };
}

RGBA8 Alpha(RGBA8 c, float a) {
    c.a = uint8_t(std::clamp(a, 0.f, 1.f) * c.a);
    return c;
}

struct TowerClass {
    char const* name;
    char const* group;
    int cost;
    char const* icon;
};

const TowerClass kTowerClasses[4] = {
    { "Archer", "archers", 70, "A" },
    { "Mage", "mages", 100, "M" },
    { "Engineer", "engineers", 125, "E" },
    { "Barracks", "soldiers", 70, "B" },
};

const char* kTowerArt[4][3] = {
    { "GTowerArcherStandar1", "GTowerArcherStandar2", "GTowerArcherStandar3" },
    { "GTowerMageStandar1", "GTowerMageStandar2", "GTowerMageStandar3" },
    { "GTowerEngineerStandar1", "GTowerEngineerStandar2", "GTowerEngineerStandar3" },
    { "GTowerSoldierStandar1", "GTowerSoldierStandar2", "GTowerSoldierStandar3" },
};

const char* kSpecKey[4][2] = {
    { "ranger", "musketeer" },
    { "arcane", "sorcerer" },
    { "bfg", "tesla" },
    { "paladin", "barbarian" },
};

const char* kSpecName[4][2] = {
    { "RANGER", "MUSKETEER" },
    { "ARCANE", "SORCERER" },
    { "BFG", "TESLA" },
    { "PALADIN", "BARBARIAN" },
};

const char* kSpecArt[4][2] = {
    { "GTowerArcherStandar3", "GTowerArcherStandar3" },
    { "GTowerMageStandar3", "GTowerMageStandar3" },
    { "GTowerEngineerStandar3", "GTowerEngineerStandar3" },
    { "GTowerSoldierStandar3", "GTowerSoldierStandar3" },
};

TowerStatDef const* FindTowerStat(char const* group, char const* key) {
    for (auto const& t : kTowerStats) {
        if (std::strcmp(t.group, group) == 0 && std::strcmp(t.key, key) == 0) return &t;
    }
    return nullptr;
}

// ---- tower specialization abilities (data_specials.h) ----
TowerSpecSet const* FindTowerSpecSet(int type, int spec) {
    for (auto const& s : kTowerSpecSets) {
        if (s.type == type && s.spec == spec) return &s;
    }
    return nullptr;
}

// Abilities whose gameplay effect is wired up; the radial menu only offers these.
static bool SpecialReady(char const* key) {
    static char const* const kReady[] = { "poison", "thorn", "sniper", "shrapnel", "overcharge", "charged",
        "deathray", "teleport", "polymorph", "cluster", "missile", "healing", "holystrike", "shield",
        "throwing", "dual", "nets", "elemental" };
    for (char const* k : kReady) {
        if (std::strcmp(k, key) == 0) return true;
    }
    return false;
}

static bool IsBossType(char const* type) {
    if (!type) return false;
    if (std::strstr(type, "Boss") || std::strstr(type, "boss")) return true;
    return std::strcmp(type, "EnemyJuggernaut") == 0 || std::strcmp(type, "EnemyVeznan") == 0;
}

// Radial position of specialization button `slot` around the tower menu centre c.
// up / down / left (non-barracks) or upper-right (barracks, left is the rally button).
static XY SpecButtonPos(XY c, int type, int slot) {
    if (slot == 0) return c + XY{ 0.f, -66.f };
    if (slot == 1) return c + XY{ 0.f, 66.f };
    return type == 3 ? c + XY{ 66.f, -66.f } : c + XY{ -66.f, 0.f };
}

static XY PosOnPath(PathCache const& path, float dist) {
    if (path.pts.empty()) return {};
    if (dist <= 0.f) return path.pts[0];
    if (dist >= path.total) return path.pts.back();
    int idx = 0;
    while (idx + 1 < int(path.cum.size()) && path.cum[idx + 1] < dist) ++idx;
    float segStart = path.cum[idx];
    float segEnd = (idx + 1 < int(path.cum.size())) ? path.cum[idx + 1] : path.total;
    float segLen = segEnd - segStart;
    float tt = segLen > 0.001f ? (dist - segStart) / segLen : 0.f;
    XY a = path.pts[idx];
    XY b = path.pts[std::min(idx + 1, int(path.pts.size()) - 1)];
    return a + (b - a) * tt;
}

// Point-in-ellipse test against a tower's attack range (squashed vertically by kRangeRatio).
static bool InTowerRange(XY towerPos, XY p, float rangeW, float rangeMul = 1.f) {
    float rx = rangeW * rangeMul;
    float ry = rx * kRangeRatio;
    float dx = p.x - towerPos.x;
    float dy = p.y - (towerPos.y - 10.f);
    return dx * dx / (rx * rx) + dy * dy / (ry * ry) <= 1.f;
}

EnemyStat MakeEnemyStat(EnemyStatDef const& d) {
    EnemyStat s;
    s.cls = d.cls;
    s.health = d.health;
    s.armor = d.armor;
    s.magicArmor = d.magicArmor;
    s.dodge = d.dodge;
    s.gold = d.gold;
    s.cost = d.cost;
    s.dmgMin = d.minDmg;
    s.dmgMax = d.maxDmg;
    s.reload = d.reload;
    s.speed = d.speed;
    s.yAdjust = d.yAdjust;
    s.flying = d.flying != 0;
    s.size = d.size;
    return s;
}

EnemyStatDef const* FindEnemyStat(char const* cls) {
    for (auto const& e : kEnemyStats) {
        if (std::strcmp(e.cls, cls) == 0) return &e;
    }
    return nullptr;
}

// Barracks soldier table (GameSettings.soldiers.*).
struct BarracksStat {
    int cost, health, armor, dmgMin, dmgMax, reload, respawn, regen, regenReload;
};

BarracksStat const kBarracks[5] = {
    { 70, 50, 0, 1, 3, 30, 300, 5, 30 },
    { 110, 100, 15, 3, 4, 30, 300, 7, 30 },
    { 160, 150, 30, 6, 10, 30, 300, 10, 30 },
    { 230, 200, 50, 12, 18, 30, 420, 25, 30 },   // paladin
    { 230, 250, 0, 16, 24, 30, 300, 20, 30 },    // barbarian
};

// Hero spawn points: first element of LevelN.as §_-0i§ for levels 1..19 (Level.as §_-Ad§ spawns the hero there).
static XY const kHeroSpawn[19] = {
    { 672.f, 346.f }, { 311.f, 541.f }, { 40.f, 362.f }, { 397.f, 51.f }, { 510.f, 25.f },
    { 343.f, 31.f }, { 483.f, 539.f }, { 32.f, 450.f }, { 68.f, 290.f }, { 220.f, 25.f },
    { 345.f, 30.f }, { 530.f, 550.f }, { 417.f, 535.f }, { 40.f, 340.f }, { 40.f, 340.f },
    { 48.f, 280.f }, { 40.f, 265.f }, { 36.f, 350.f }, { 40.f, 253.f },
};
// GameSettings heroes.heroGeneral (Gerald the paladin): per-level arrays indexed by level-1 (1..10),
// plus heroes.masterTable.masterXp (XP needed to reach the next level; SoldierHero.§_-SB§).
struct HeroGeneralDef {
    int health[10], regen[10], armor[10], minDmg[10], maxDmg[10];
    int reload, range, regenReload, respawn, xpMul;
    // blockCounter* (unlocks at hero level 4/7/10 -> level 1/2/3) and courage* (level 2/5/8 -> level 1/2/3)
    int blockReturn, blockReturnInc, blockChance, blockChanceInc, blockMod;
    int courageRange, courageReload, courageDur, courageHealPct, courageArmorInc, courageDmgInc, courageMod;
};
static HeroGeneralDef const kHeroGeneral = {
    { 400, 420, 440, 460, 480, 500, 520, 540, 560, 580 },
    { 100, 105, 110, 115, 120, 125, 130, 135, 140, 145 },
    { 30, 30, 40, 40, 50, 50, 60, 60, 70, 80 },
    { 11, 12, 14, 15, 17, 18, 20, 21, 23, 24 },
    { 18, 20, 23, 25, 28, 30, 33, 35, 38, 40 },
    30, 130, 30, 450, 3,
    50, 50, 0, 20, 2,                      // blockCounterDamageReturn(+50/level), Chance(0+20/level), modifier 2
    180, 180, 180, 15, 5, 2, 1,            // courageRange 180x126, reload 6s=180t, duration 6s=180t, heal 15%, armor 0+5/level, dmg 0+2/level, modifier 1
};
static int const kHeroMasterXp[10] = { 0, 300, 900, 2000, 4000, 8000, 12000, 16000, 20000, 26000 };

char const* SoldierArt(int kind) {
    switch (kind) {
    case 1: return "SoldierKnight";
    case 2: return "SoldierPaladin";
    case 3: return "SoldierBarbarian";
    case 4: return "SoldierReinforcementLevel2A";
    case 5: return "SoldierElemental";
    case 6: return "SoldierHeroGerald";
    default: return "SoldierMilitia";
    }
}

} // namespace

// ---------------------------------------------------------------------------
// assets

void Game::Init() {
    title = "Kingdom Rush 1.2.141 - xx12 C++ rewrite";
    designSize = { 700, 600 };
    windowSize = nativeSize_ ? XY{ 700, 600 } : XY{ 1050, 900 };
    clearColor = { 12, 16, 22, 255 };
    hiddenWindow = false;
    outputConfig.vsync = true;

    Load();
}

void Game::GfxInit() {
    // Locate the asset folder: build dir, repo dir, or absolute project path.
    char const* candidates[] = {
        "assets/",
        "../assets/",
        "../../assets/",
        "../../examples/kingdomrush_db/assets/",
        "../examples/kingdomrush_db/assets/",
        "C:/Codes/xx12/examples/kingdomrush_db/assets/",
    };
    for (auto c : candidates) {
        std::error_code ec;
        if (std::filesystem::exists(std::string(c) + "sprites/TowerMenu.png", ec)) {
            root_ = c;
            break;
        }
    }
    if (root_.empty()) root_ = "assets/";

    std::error_code ec0;

    for (auto const& def : kSpriteSheets) {
        std::string path = root_ + "sprites/" + def.name + ".png";
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) continue;
        Atlas a;
        a.tex = LoadTexture(path);
        if (!a.tex) continue;
        a.tex->SetParm(TextureFilter::Linear);
        a.cellW = def.cellW;
        a.cellH = def.cellH;
        a.cols = def.cols;
        a.rows = def.rows;
        a.count = def.count;
        a.anchorY = def.anchorY;
        a.anchorX = def.anchorX;
        atlases_[def.name] = std::move(a);
    }

    {
        std::string mp = root_ + "map.png";
        std::error_code ec;
        if (std::filesystem::exists(mp, ec)) {
            mapTex_ = LoadTexture(mp);
            if (mapTex_) mapTex_->SetParm(TextureFilter::Linear);
        }
    }

    for (int i = 0; i < 19; ++i) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%slevels/level%d.png", root_.c_str(), i + 1);
        std::error_code ec;
        if (std::filesystem::exists(buf, ec)) {
            terrain_[i] = LoadTexture(buf);
            if (terrain_[i]) terrain_[i]->SetParm(TextureFilter::Linear);
        }
    }

    snd_.arrow = TryLoadSoundSource(root_ + "snd/arrow.opus");
    snd_.arrowHit = TryLoadSoundSource(root_ + "snd/arrowHit.opus");
    snd_.bomb = TryLoadSoundSource(root_ + "snd/bomb.opus");
    snd_.explode = TryLoadSoundSource(root_ + "snd/explode.opus");
    snd_.click = TryLoadSoundSource(root_ + "snd/click.opus");
    snd_.notifOpen = TryLoadSoundSource(root_ + "snd/notifOpen.opus");
    snd_.notifClose = TryLoadSoundSource(root_ + "snd/notifClose.opus");
    snd_.notifOver = TryLoadSoundSource(root_ + "snd/notifOver.opus");
    snd_.notifPopup = TryLoadSoundSource(root_ + "snd/notifPopup.opus");
    snd_.mouseOver = TryLoadSoundSource(root_ + "snd/mouseOver.opus");
    snd_.win = TryLoadSoundSource(root_ + "snd/win.opus");
    snd_.menu = TryLoadSoundSource(root_ + "snd/menu.opus");
    snd_.battle1 = TryLoadSoundSource(root_ + "snd/battle1.opus");
    snd_.battle2 = TryLoadSoundSource(root_ + "snd/battle2.opus");
    for (int i = 0; i < 4; ++i) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%ssnd/dead%d.opus", root_.c_str(), i + 1);
        snd_.dead[i] = TryLoadSoundSource(buf);
    }

    if (snd_.menu) sound.PlayBGM(snd_.menu, 0.45f);

    OnResize(true);

    if (screen_ == 1) StartLevel(menuLevel_, menuMode_);
}

void Game::OnResize(bool) {
    float sx = windowSize.x / designSize.x;
    float sy = windowSize.y / designSize.y;
    uiScale_ = std::min(sx, sy);
    uiOffset_ = { (windowSize.x - designSize.x * uiScale_) * 0.5f,
                  (windowSize.y - designSize.y * uiScale_) * 0.5f };
}

// ---------------------------------------------------------------------------
// save

void Game::Save() {
    std::ofstream f("kr_save.txt");
    if (!f) return;
    for (int i = 0; i < 19; ++i) {
        f << stars_[i][0] << ' ' << stars_[i][1] << ' ' << stars_[i][2] << '\n';
    }
}

void Game::Load() {
    std::ifstream f("kr_save.txt");
    if (!f) return;
    for (int i = 0; i < 19; ++i) {
        f >> stars_[i][0] >> stars_[i][1] >> stars_[i][2];
        if (!f) break;
    }
}

// ---------------------------------------------------------------------------
// text/draw helpers

void Game::DrawText(char const* s, XY pos, float size, RGBA8 color, XY anchor) {
    if (!uiDefaults.font) return;
    text_.SetEx(uiDefaults.font, s, ToScreen(pos), size * uiScale_, color, anchor);
    text_.DrawCached();
}

void Game::DrawFontText(char const* s, XY pen, FontDef const& f, RGBA8 color, float tracking) {
    auto it = atlases_.find(f.atlas);
    if (it == atlases_.end()) return;
    Atlas const& a = it->second;
    float x = pen.x;
    for (char const* p = s; *p; ++p) {
        unsigned char c = static_cast<unsigned char>(*p);
        GlyphDef const* g = nullptr;
        for (int i = 0; i < f.count; ++i) {
            if (f.glyphs[i].ch == static_cast<int>(c)) { g = &f.glyphs[i]; break; }
        }
        if (!g) {
            if (c == ' ') x += f.px * 0.28f + tracking;
            continue;
        }
        if (c != ' ') {
            // the glyph ink sits at (1,1) inside its cell (see tools/gen_font.py).
            // snap to whole pixels: the atlas is 1:1, any fraction would blur it.
            XY gp{ x + g->bx - 1.f, pen.y + g->by - 1.f };
            DrawSprite(a, g->cell, { std::floor(gp.x + 0.5f), std::floor(gp.y + 0.5f) },
                1.f, 0.f, 1.f, color);
        }
        x += g->adv + tracking;
    }
}

float Game::TextW(char const* s, float size) const {
    return float(std::strlen(s)) * size * 0.58f;
}

void Game::DrawFrameSprite(Frame& f, XY pos, float scale, float rot, float colorMult, RGBA8 color) {
    Quad().DrawFrame(f, pos, { scale, scale }, rot, colorMult, color);
}

void Game::DrawSprite(Atlas const& a, int frame, XY pos, float scale, float rot, float colorMult, RGBA8 color) {
    if (!a.tex || a.count <= 0) return;
    frame = std::clamp(frame, 0, a.count - 1);
    int cx = frame % a.cols;
    int cy = frame / a.cols;
    Frame f(a.tex, cx * a.cellW, cy * a.cellH, a.cellW, a.cellH, { a.anchorX, a.anchorY });
    DrawFrameSprite(f, ToScreen(pos), scale * uiScale_, rot, colorMult, color);
}

void Game::DrawBar(XY center, XY size, float ratio, RGBA8 fg, RGBA8 bg) {
    auto& q = Quad();
    q.DrawRoundRect(ToScreen(center), size * uiScale_, 2.f * uiScale_, bg);
    if (ratio > 0.f) {
        ratio = std::min(ratio, 1.f);
        XY s = { size.x * ratio, size.y };
        XY c = { center.x - size.x * 0.5f + s.x * 0.5f, center.y };
        q.DrawRoundRect(ToScreen(c), s * uiScale_, 2.f * uiScale_, fg);
    }
}

bool Game::InCircle(XY p, XY c, float r) const {
    XY d = p - c;
    return d.x * d.x + d.y * d.y <= r * r;
}
// Axis-aligned hit box in level (700x600) coordinates.
static bool HitBox(XY p, float x0, float y0, float x1, float y1) {
    return p.x >= x0 && p.x <= x1 && p.y >= y0 && p.y <= y1;
}


void Game::ButtonCircle(XY c, float r, char const* label, RGBA8 fill, bool enabled, float iconScale) {
    auto& q = Quad();
    RGBA8 border = enabled ? RGBA8{ 226, 190, 120, 255 } : RGBA8{ 90, 90, 90, 200 };
    if (enabled && InCircle(mouse_, c, r)) {
        fill = Lerp(fill, RGBA8{ 255, 240, 200, 255 }, 0.22f);
        border = { 255, 236, 180, 255 };
    }
    q.DrawGlow(ToScreen(c), (r + 4.f) * uiScale_, Alpha(border, 0.25f), 2.2f, 0.f);
    q.DrawRoundRect(ToScreen(c), XY{ r * 2.f, r * 2.f } * uiScale_, r * uiScale_,
        fill, 2.f * uiScale_, border);
    if (label && *label) {
        DrawText(label, c + XY{ 0, 1 }, r * 0.85f * iconScale,
            enabled ? RGBA8{ 255, 248, 230, 255 } : RGBA8{ 140, 140, 140, 255 });
    }
}

// ---------------------------------------------------------------------------
// menu

void Game::StartLevel(int levelIndex, int modeIndex) {
    levelIndex_ = std::clamp(levelIndex, 0, 18);
    level_ = kLevels[levelIndex_];
    modeIndex_ = std::clamp(modeIndex, 0, level_->nmodes - 1);
    mode_ = &level_->modes[modeIndex_];
    screen_ = 1;
    ResetLevel();
    if (snd_.battle1) sound.PlayBGM(((levelIndex_ + modeIndex_) & 1) ? snd_.battle2 : snd_.battle1, 0.4f);
}

void Game::BuildLevelState() {
    paths_.clear();
    for (int g = 0; g < level_->ngroups; ++g) {
        for (int v = 0; v < level_->groups[g].n; ++v) {
            PathCache c;
            auto const& pv = level_->groups[g].variants[v];
            c.pts.reserve(pv.n);
            for (int i = 0; i < pv.n; ++i) c.pts.push_back({ pv.pts[i].x, pv.pts[i].y });
            c.cum.reserve(c.pts.size());
            float total = 0.f;
            for (size_t i = 0; i < c.pts.size(); ++i) {
                if (i > 0) total += Len(c.pts[i] - c.pts[i - 1]);
                c.cum.push_back(total);
            }
            c.total = total;
            paths_.push_back(std::move(c));
        }
    }
    // store group start offsets in a parallel vector
}

void Game::ResetLevel() {
    lives_ = mode_->lives;
    cash_ = mode_->cash;
    if (devCash_ > 0) cash_ = devCash_;
    waveIndex_ = 0;
    waveCountdown_ = 0;
    allWavesStarted_ = false;
    firstWave_ = false;
    preBattle_ = true;
    // Level.as:721 — campaign level 0: pause(true) + gui.addChild(new TutorialIntro(Point(0,0))).
    bool tutOn = (levelIndex_ == 0 && modeIndex_ == 0);
    tutPage_ = tutOn ? 0 : -1;
    tutStatus_ = 0;
    tutFrame_ = 0;
    tutStopFrame_ = 12;
    tutInCounter_ = 0;
    tutOutTicks_ = 0;
    tutDimTicks_ = 0;
    tutDimOut_ = false;
    tutDimAlpha_ = 0.f;
    tutAcc_ = 0.f;
    tutHover_ = 0;
    tutPress_ = false;
    if (tutOn && snd_.notifOpen) sound.Play(snd_.notifOpen, 1.f);
    notifActive_ = false;
    powerSignActive_ = false;
    powerSignLeft_ = 113;
    notifBubble_ = false;
    notifStatus_ = 0;
    notifOpenTick_ = 0;
    notifCloseTick_ = 0;
    notifHover_ = false;
    notifPress_ = false;
    notifAcc_ = 0.f;
    pmType_ = -1;
    pmStatus_ = 0;
    pmInTicks_ = 0;
    pmOutCounter_ = 0;
    pmBtnState_ = 0;
    pmAcc_ = 0.f;
    pmDimTicks_ = 0;
    pmDimOut_ = false;
    pmDimAlpha_ = 0.f;
    buildSignActive_ = false;
    shockRings_.clear();
    arcs_.clear();
    for (bool& b : waveNoteModalShown_) b = false;
    phase_ = Phase::Playing;
    endTimer_ = 0.f;
    paused_ = 0;
    selSpot_ = -1;
    menuOpen_ = false;
    menuIsTower_ = false;
    pendingPower_ = -1;
    // §_-B5§ ctor: gotoAndStop("opening") -> both buttons start locked on the closed rune doors (frame 20).
    powers_[0] = PowerSlot{};
    powers_[1] = PowerSlot{};
    powers_[0].cdMax = kFireballCooldown;
    powers_[1].cdMax = kReinforceCooldown;
    lightningCd_ = 0.f;
    levelTime_ = 0.f;
    acc_ = 0.f;
    speedMul_ = 1.f;

    paths_.clear();
    towers_.clear();
    soldiers_.clear();
    hero_.Reset();
    heroSelected_ = false;
    heroXp_ = 0;
    heroLevel_ = 1;
    heroCourageLevel_ = 0;
    heroBlockLevel_ = 0;
    heroCourageReload_ = 0;
    heroCourageCharge_ = 0;
    heroBlockCharge_ = 0;
    heroBlockDmg_ = 0;
    enemies_.clear();
    shots_.clear();
    effects_.clear();
    popups_.clear();
    waves_.clear();
    spots_.clear();

    for (int g = 0; g < level_->ngroups; ++g) {
        for (int v = 0; v < level_->groups[g].n; ++v) {
            PathCache c;
            auto const& pv = level_->groups[g].variants[v];
            c.pts.reserve(pv.n);
            for (int i = 0; i < pv.n; ++i) c.pts.push_back({ pv.pts[i].x, pv.pts[i].y });
            c.cum.reserve(c.pts.size());
            float total = 0.f;
            for (size_t i = 0; i < c.pts.size(); ++i) {
                if (i > 0) total += Len(c.pts[i] - c.pts[i - 1]);
                c.cum.push_back(total);
            }
            c.total = total;
            paths_.push_back(std::move(c));
        }
    }

    for (int i = 0; i < mode_->ntowers; ++i) {
        Spot s;
        s.def = &mode_->towers[i];
        spots_.push_back(s);
    }

    waves_.resize(mode_->nwaves);
    for (int i = 0; i < mode_->nwaves; ++i) {
        waves_[i].idx = i;
        waves_[i].spawns.resize(mode_->waves[i].nspawns);
    }

    // Pre-built towers from the level data.
    for (int i = 0; i < mode_->ntowers; ++i) {
        auto const& td = mode_->towers[i];
        if (td.level && td.level[0] && std::strcmp(td.level, "TowerHolder") != 0) {
            // A pre-placed tower: not present in the base campaign data paths we
            // extract, so treat unknown classes as buildable holders.
        }
    }

    // Level.as §_-Ad§: deploy the selected hero at the level's hero spawn point. (Hero Room / selectedHero
    // upgrade state is not ported yet, so Gerald / heroGeneral is always deployed.)
    SpawnHero();

    // Level.as:726-732 — first non-campaign start of the session shows NotificationTipChallenges.
    if (modeIndex_ != 0 && !challengeShow_) {
        challengeShow_ = true;
        OpenPauseModal(3);
    }
}

void Game::BackToMenu() {
    screen_ = 0;
    if (snd_.menu) sound.PlayBGM(snd_.menu, 0.45f);
}

void Game::Finish(Phase p) {
    if (phase_ != Phase::Playing) return;
    phase_ = p;
    endTimer_ = 0.f;
    if (p == Phase::Victory) {
        int s = 3;
        if (modeIndex_ == 0) {
            if (lives_ >= 18) s = 3;
            else if (lives_ > 5) s = 2;
            else s = 1;
        }
        stars_[levelIndex_][modeIndex_] = std::max(stars_[levelIndex_][modeIndex_], s);
        Save();
        if (snd_.win) sound.Play(snd_.win, 0.8f);
    }
}

// ---------------------------------------------------------------------------
// main loop

void Game::Update() {
    mouse_ = hoverOverride_ ? hoverPos_ : ToLogic(mousePos);
    bool down = pressOverride_ || bool(mouse[GLFW_MOUSE_BUTTON_LEFT]);
    mousePressed_ = down && !mouseDown_;
    mouseDown_ = down;

    if (autoQuitSeconds_ > 0.f && time >= autoQuitSeconds_) {
        running = false;
        return;
    }
    if (!shotPath_.empty() && !shotDone_ && time >= shotAt_) {
        shotDone_ = true;
        RequestAsyncCapture(shotPath_);
        quitAt_ = time + 1.5f;
    }
    for (size_t bi = 0; bi < burst_.size(); ++bi) {
        if (bi < burstDone_.size() && !burstDone_[bi] && time >= burst_[bi].first) {
            burstDone_[bi] = true;
            RequestAsyncCapture(burst_[bi].second);
            quitAt_ = std::max(quitAt_, time + 1.5f);
        }
    }
    if (quitAt_ > 0.f && time >= quitAt_) { running = false; return; }
    bool escDown = bool(keyboard[GLFW_KEY_ESCAPE]);
    bool escPressed = escDown && !escPrev_;
    escPrev_ = escDown;
    if (escPressed) {
        if (screen_ == 1) {
            if (menuOpen_) { menuOpen_ = false; }
            else if (phase_ != Phase::Playing) BackToMenu();
            else BackToMenu();
        }
        else running = false;
        return;
    }

    // scripted clicks (dev only): fire through the same path as a real LMB press
    for (auto& sc : clicks_) {
        if (!sc.done && time >= sc.t) {
            sc.done = true;
            mouse_ = sc.p;
            mousePressed_ = true;
        }
    }

    if (screen_ == 0) {
        mapT_ += delta;
        float target = panelOpen_ ? 1.f : 0.f;
        float step = delta / 0.7f;                                  // LevelSelect's 0.7 s tween
        panelT_ = (panelT_ < target) ? std::min(target, panelT_ + step) : std::max(target, panelT_ - step);
        if (mousePressed_) { HandleMenuClick(mouse_); mousePressed_ = false; }
        return;
    }

    if (mousePressed_) { HandleLevelClick(mouse_); mousePressed_ = false; }

    if (phase_ != Phase::Playing) {
        endTimer_ += delta;
        return;
    }

    bool spaceDown = bool(keyboard[GLFW_KEY_SPACE]);
    if (spaceDown && !spacePrev_) paused_ = !paused_;
    spacePrev_ = spaceDown;
    UpdateTutorial(delta);
    UpdatePauseModal(delta);
    if (pmType_ < 0) UpdateNotificationCard(delta);   // notificationHolder.update() only runs in LEVEL_NORMAL
    if (paused_) return;

    levelTime_ += delta;
    if (autoPlay_ && autoBuild_ && !autoBuilt_ && levelTime_ > 1.f) {
        autoBuilt_ = true;
        int types[4] = { 0, 3, 1, 2 };
        int ti = 0;
        for (size_t i = 0; i < spots_.size(); ++i) {
            if (spots_[i].tower) continue;
            BuildTower(int(i), types[ti++ % 4]);
            if (cash_ < 90) break;
        }
    }
    if (autoPlay_ && preBattle_ && levelTime_ > 1.5f) {
        preBattle_ = false;
        waveCountdown_ = 1;
        firstWave_ = false;
    }
    acc_ += delta;
    int guard = 0;
    while (acc_ >= kTickDt && guard++ < 8) {
        Tick();
        acc_ -= kTickDt;
    }
}

void Game::UnlockPower(int idx) {
    auto& s = powers_[idx];
    if (s.phase != PowerPhase::Locked) return;
    s.phase = PowerPhase::UnlockDelay;
    s.animTick = 0;
}

void Game::UpdateTutorial(float delta) {
    // Advance at the SWF's 30 fps timeline cadence.
    tutAcc_ += delta;
    int steps = int(std::floor(tutAcc_ * 30.f));
    if (steps > 0) {
        tutAcc_ -= float(steps) / 30.f;
        steps = std::min(steps, 10);
    }
    auto strongEaseOut = [](float t) {
        float u = t - 1.f;
        return u * u * u * u * u + 1.f;
    };
    for (int s = 0; s < steps; ++s) {
        if (tutPage_ >= 0) {
            tutDimTicks_ = std::min(20, tutDimTicks_ + 1);
            if (tutStatus_ == 0) {
                tutFrame_ = std::min(12, tutFrame_ + 1);
                if (++tutInCounter_ >= 12) tutStatus_ = 1;
            } else if (tutStatus_ == 1) {
                if (tutFrame_ < tutStopFrame_) tutFrame_ = std::min(tutStopFrame_, tutFrame_ + 1);
            } else if (tutStatus_ == 2) {
                // TutorialIntro.eFrameEvents destroys on the very next ENTER_FRAME after OUT.
                if (++tutOutTicks_ >= 1) {
                    // destroyThis(): level.pause(true) unpauses, playGUINotificationClose, SignBuildHere.
                    tutPage_ = -1;
                    if (levelIndex_ == 0) buildSignActive_ = true;
                    tutDimOut_ = true;
                    tutDimTicks_ = 0;
                    tutHover_ = 0;
                    tutPress_ = false;
                    if (snd_.notifClose) sound.Play(snd_.notifClose, 1.f);
                }
            }
        } else if (tutDimOut_) {
            tutDimTicks_ = std::min(20, tutDimTicks_ + 1);
        }
    }
    float e = strongEaseOut(float(tutDimTicks_) / 20.f);
    tutDimAlpha_ = tutDimOut_ ? 0.25f * (1.f - e) : 0.25f * e;
    if (tutDimAlpha_ < 0.f) tutDimAlpha_ = 0.f;

    // Button ROLL_OVER / ROLL_OUT / press states (listeners exist only once ENABLED).
    int prevHover = tutHover_;
    tutHover_ = 0;
    tutPress_ = false;
    if (tutPage_ >= 0 && tutStatus_ == 1) {
        auto inBox = [&](float x0, float y0, float x1, float y1) {
            return mouse_.x >= x0 && mouse_.x <= x1 && mouse_.y >= y0 && mouse_.y <= y1;
        };
        if (tutFrame_ == 12 || tutFrame_ == 27) {
            bool p1 = (tutFrame_ == 12);
            float ny0 = p1 ? 460.f : 416.f, ny1 = p1 ? 514.f : 470.f;
            float sy0 = p1 ? 461.f : 417.f, sy1 = p1 ? 512.f : 468.f;
            if (inBox(363.f, ny0, 550.f, ny1)) tutHover_ = 1;
            else if (inBox(174.f, sy0, 360.f, sy1)) tutHover_ = 2;
        } else if (tutFrame_ == 42) {
            if (inBox(264.f, 411.f, 460.f, 472.f)) tutHover_ = 1;
        }
        if (tutHover_ != 0) {
            tutPress_ = mouseDown_;
            if (prevHover != tutHover_ && snd_.notifOver) sound.Play(snd_.notifOver, 0.6f);
        }
    }
}

// PauseLayer tween used by the 20-frame dim (same easing as UpdateTutorial).
static float StrongEaseOut(float t) {
    float u = t - 1.f;
    return u * u * u * u * u + 1.f;
}

namespace {
// Pause encyclopedia/unlock modals (COMPARE.md §24.2/24.3): atlas, integer stage top-left, idle index,
// in/out timings, butClose hit box and over/press patch top-left.
struct PauseModalDef {
    char const* anim;
    float tlX, tlY;
    int idleIdx, inTime, outStart, outStop, outTime;
    float hitX0, hitY0, hitX1, hitY1;
    char const* overAtlas;
    char const* pressAtlas;
    float patchX, patchY;
};
PauseModalDef const kPauseModalDefs[4] = {
    { "ModalAnimGoblin", 13.f, 79.f, 33, 34, 34, 47, 15, 414.f, 345.f, 558.f, 414.f, "ModalBtnGoblinOver", "ModalBtnGoblinPress", 402.f, 363.f },
    { "NotificationPowerReinforcement", 64.f, 88.f, 33, 34, 34, 49, 15, 460.f, 357.f, 604.f, 426.f, "ModalBtnReinfOver", "ModalBtnReinfPress", 433.f, 350.f },
    { "NotificationPowerFireball", 64.f, 88.f, 33, 34, 34, 49, 15, 449.f, 382.f, 593.f, 451.f, "ModalBtnFireballOver", "ModalBtnFireballPress", 433.f, 376.f },
    { "ModalAnimTip", 84.f, 31.f, 17, 17, 18, 25, 7, 422.f, 448.f, 566.f, 517.f, "ModalBtnTipOver", "ModalBtnTipPress", 410.f, 448.f },
};
} // namespace

void Game::OpenPauseModal(int type) {
    if (type < 0 || type > 3) return;
    pmType_ = type;
    pmStatus_ = 0;
    pmInTicks_ = 0;
    pmOutCounter_ = 0;
    pmBtnState_ = 0;
    pmDimTicks_ = 0;
    pmDimOut_ = false;
    notifHover_ = false;
    notifPress_ = false;
    // Notification ctor: playGUINotificationOpen at volume 1.0.
    if (snd_.notifOpen) sound.Play(snd_.notifOpen, 1.f);
}

void Game::ClosePauseModal() {
    if (pmType_ < 0 || pmStatus_ != 1) return;
    // Notification.close(): (1) close sound, (2) onExit(), (3) status = OUT, gotoAndPlay("out").
    if (snd_.notifClose) sound.Play(snd_.notifClose, 1.f);
    if (pmType_ == 0) {
        // NotificationEnemyGoblin.onExit(): notificationHolder.closeSelected() closes the second-level card.
        if (notifActive_ && notifStatus_ == 0) {
            notifStatus_ = 2;
            notifCloseTick_ = 0;
            notifHover_ = false;
            notifPress_ = false;
        }
    } else if (pmType_ == 1) {
        // NotificationPowerReinforcement.onExit()
        UnlockPower(1);
        if (levelIndex_ == 0) { powerSignActive_ = true; powerSignLeft_ = 113; }
    } else if (pmType_ == 2) {
        // NotificationPowerFireball.onExit()
        UnlockPower(0);
        if (levelIndex_ == 0) { powerSignActive_ = true; powerSignLeft_ = 48; }
    }
    pmStatus_ = 2;
    pmOutCounter_ = 0;
    pmBtnState_ = 0;
}

void Game::UpdatePauseModal(float delta) {
    pmAcc_ += delta;
    int steps = int(std::floor(pmAcc_ * 30.f));
    if (steps > 0) {
        pmAcc_ -= float(steps) / 30.f;
        steps = std::min(steps, 10);
    }
    for (int s = 0; s < steps; ++s) {
        if (pmType_ >= 0) {
            pmDimTicks_ = std::min(20, pmDimTicks_ + 1);
            auto const& d = kPauseModalDefs[pmType_];
            if (pmStatus_ == 0) {
                // eFrameEvents: ++inTimeCounter; == inTime -> listeners attach, ENABLED.
                if (++pmInTicks_ >= d.inTime) { pmInTicks_ = d.inTime; pmStatus_ = 1; }
            } else if (pmStatus_ == 2) {
                // eFrameEvents: ++outTimeCounter; == outTime -> level.pause(true) + destroyThis.
                if (++pmOutCounter_ >= d.outTime) {
                    pmType_ = -1;
                    pmStatus_ = 0;
                    pmBtnState_ = 0;
                    pmDimOut_ = true;
                    pmDimTicks_ = 0;
                }
            }
        } else if (pmDimOut_) {
            pmDimTicks_ = std::min(20, pmDimTicks_ + 1);
        }
    }
    float e = StrongEaseOut(float(pmDimTicks_) / 20.f);
    pmDimAlpha_ = pmDimOut_ ? 0.25f * (1.f - e) : 0.25f * e;
    if (pmDimAlpha_ < 0.f) pmDimAlpha_ = 0.f;

    // butClose ROLL_OVER / ROLL_OUT / MOUSE_DOWN / MOUSE_UP (listeners exist only while ENABLED).
    int prev = pmBtnState_;
    pmBtnState_ = 0;
    if (pmType_ >= 0 && pmStatus_ == 1) {
        auto const& d = kPauseModalDefs[pmType_];
        if (HitBox(mouse_, d.hitX0, d.hitY0, d.hitX1, d.hitY1)) pmBtnState_ = mouseDown_ ? 2 : 1;
    }
    if (prev == 0 && pmBtnState_ > 0 && snd_.notifOver) sound.Play(snd_.notifOver, 0.6f);
}

void Game::DrawPauseModal() {
    if (pmType_ < 0) return;
    auto const& d = kPauseModalDefs[pmType_];
    int frame = d.idleIdx;
    if (pmStatus_ == 0) frame = std::min(pmInTicks_, d.idleIdx);
    else if (pmStatus_ == 2) frame = std::min(d.outStart + pmOutCounter_, d.outStop);
    auto it = atlases_.find(d.anim);
    if (it != atlases_.end()) DrawSprite(it->second, frame, { d.tlX, d.tlY }, 1.f, 0.f, 1.f);
    if (pmStatus_ == 1 && pmBtnState_ > 0) {
        auto bi = atlases_.find(pmBtnState_ == 2 ? d.pressAtlas : d.overAtlas);
        if (bi != atlases_.end()) DrawSprite(bi->second, 0, { d.patchX, d.patchY }, 1.f, 0.f, 1.f);
    }
}

void Game::UpdateNotificationCard(float delta) {
    notifAcc_ += delta;
    int steps = int(std::floor(notifAcc_ * 30.f));
    if (steps > 0) {
        notifAcc_ -= float(steps) / 30.f;
        steps = std::min(steps, 10);
    }
    for (int s = 0; s < steps; ++s) {
        if (!notifActive_) break;
        if (notifStatus_ == 0) {
            if (notifOpenTick_ < 11) ++notifOpenTick_;
        } else if (notifStatus_ == 2) {
            // NotificationSecondLevel.update: if outTimerCounter < outTimer(8) ++counter else destroyThis()
            ++notifCloseTick_;
            if (notifCloseTick_ > 8) {
                notifActive_ = false;
                notifStatus_ = 0;
                notifHover_ = false;
                notifPress_ = false;
            }
        }
    }

    bool prevHover = notifHover_;
    notifHover_ = false;
    notifPress_ = false;
    if (notifActive_ && notifStatus_ == 0 && HitBox(mouse_, 22.f, 70.f, 82.f, 125.f)) {
        notifHover_ = true;
        notifPress_ = mouseDown_;
        if (!prevHover && snd_.mouseOver) sound.Play(snd_.mouseOver, 0.4f);   // playGUIMouseOverCommon at V_FX_GUI_SOUNDS_LOW
    }
}

void Game::DrawTutorial() {
    auto& q = Quad();
    // PauseLayer is shared with the pause modals: draw a single dim rect at the larger alpha.
    float dimAlpha = std::max(tutDimAlpha_, pmDimAlpha_);
    if (dimAlpha > 0.001f) {
        int a = int(std::round(dimAlpha * 255.f));
        a = std::clamp(a, 0, 255);
        q.DrawRoundRect(ToScreen({ 350, 300 }), XY{ 700, 600 } * uiScale_, 0.f, { 0, 0, 0, uint8_t(a) });
    }
    if (tutPage_ < 0) return;

    int f = std::clamp(tutFrame_, 0, 43);
    // Crop (127,52) of 830x616 raw export drawn at stage (-2, 1) aligns static pages with ref05/runT2.
    if (f < 24) {
        auto it = atlases_.find("TutorialA");
        if (it != atlases_.end()) DrawSprite(it->second, f, { -2.f, 1.f }, 1.f, 0.f, 1.f);
    } else {
        auto it = atlases_.find("TutorialB");
        if (it != atlases_.end()) DrawSprite(it->second, f - 24, { -2.f, 1.f }, 1.f, 0.f, 1.f);
    }

    if (tutStatus_ != 1 || tutHover_ == 0) return;
    int stateIdx = tutPress_ ? 1 : 0;   // atlas frame 0 = over, 1 = press

    auto drawBtnPart = [&](char const* name, int cellW, int cellH, int cropY, float sx, float sy) {
        auto it = atlases_.find(name);
        if (it == atlases_.end()) return;
        Atlas const& a = it->second;
        int h = cellH - cropY;
        Frame fr(a.tex, stateIdx * cellW, cropY, cellW, h, { 0.f, 0.f });
        DrawFrameSprite(fr, ToScreen({ sx, sy }), uiScale_, 0.f, 1.f, { 255, 255, 255, 255 });
    };

    if (tutFrame_ == 12 || tutFrame_ == 27) {
        bool first = (tutFrame_ == 12);
        if (tutHover_ == 1) {
            // NEXT over/press cell (188x71) measured on original hover frames at (362,447)/(362,403).
            drawBtnPart("TutBtnNext", 188, 71, 24, 362.f, (first ? 447.f : 403.f) + 24.f);
        } else {
            // SKIP over/press cell (188x84) measured at (172,435)/(172,391); rows >=33 are unoccluded.
            drawBtnPart("TutBtnSkip", 188, 84, 33, 172.f, (first ? 435.f : 391.f) + 33.f);
        }
    } else if (tutFrame_ == 42 && tutHover_ == 1) {
        drawBtnPart("TutBtnGotIt", 198, 89, 24, 263.f, 389.f + 24.f);
    }
}

void Game::UpdatePowers() {
    // Level.as §_-3v§ (§_-Fo§ branch, first wave start): power2 unlocks fireball, power1 unlocks reinforcement.
    if (!preBattle_) {
        if (mode_->power2) UnlockPower(0);
        if (mode_->power1) UnlockPower(1);
    }
    for (int i = 0; i < 2; ++i) {
        auto& s = powers_[i];
        switch (s.phase) {
            case PowerPhase::UnlockDelay:
                // unlock() waits §_-GR§=15 frames before activate() plays from "opening".
                if (++s.animTick >= 15) { s.phase = PowerPhase::Opening; s.animTick = 0; }
                break;
            case PowerPhase::Opening:
                // onFrameUpdate counts §_-0D§ to §_-AP§=17, then sets isActive and runs §_-m§().
                if (++s.animTick > 17) { s.phase = PowerPhase::Refresh; s.animTick = 0; }
                break;
            case PowerPhase::Refresh:
                // §_-m§: gotoAndPlay("refresh") from index 1; frame18 script stops at index 17.
                if (++s.animTick >= 17) { s.phase = PowerPhase::Ready; s.animTick = 0; s.rest17 = true; }
                break;
            case PowerPhase::Ready: {
                // rollOverEvents -> "over", rollOutEvents -> "idle" (index 0, clears frame-17 rest pose).
                float tx = i == 0 ? 47.f : 112.f;
                if (HitBox(mouse_, tx, 529.f, tx + 55.f, 529.f + 63.f)) s.rest17 = false;
                break;
            }
            case PowerPhase::Cooling:
                // §_-79§: reloadTimeCounter ticks down while idle icon is covered by notLoadedMask + bar;
                // at 0 §_-m§() plays "refresh" again.
                s.cd -= kTickDt;
                if (s.cd <= 0.f) { s.cd = 0.f; s.phase = PowerPhase::Refresh; s.animTick = 0; }
                break;
            default:
                break;
        }
    }
    if (lightningCd_ > 0.f) lightningCd_ -= kTickDt;
}

void Game::UpdateWaves() {
    // Pre-battle phase: nothing advances until the player presses START BATTLE!.
    if (preBattle_) return;
    // release next wave
    if (!allWavesStarted_ && waveIndex_ < mode_->nwaves) {
        if (!firstWave_) {
            waveCountdown_--;
            if (waveCountdown_ <= 0) {
                firstWave_ = true;
                StartWave(0);
                // NotificationSecondLevelHolder: the first enemy notification of level 1 spawns the
                // SignNewNotification(378) "CLICK HERE!" bubble at Point(85,100).
                if (levelIndex_ == 0 && !notifActive_) {
                    // NotificationSecondLevelHolder.addNotification("NotificationEnemyGoblin"):
                    // card at (23, 5 + 65*1) + SignNewNotification(Point(85,100)) bubble once.
                    notifActive_ = true;
                    notifBubble_ = true;
                    notifStatus_ = 0;
                    notifOpenTick_ = 0;
                    notifCloseTick_ = 0;
                    notifHover_ = false;
                    notifPress_ = false;
                    if (snd_.notifPopup) sound.Play(snd_.notifPopup, 0.4f);
                }
                waveIndex_ = 1;
                if (waveIndex_ < mode_->nwaves)
                    waveCountdown_ = mode_->waves[waveIndex_].interval;
            }
        }
        else if (waveCountdown_ > 0) {
            waveCountdown_--;
            if (waveCountdown_ <= 0 && waveIndex_ < mode_->nwaves) {
                // start all waves whose interval has elapsed; interval 0 chains
                while (waveIndex_ < mode_->nwaves) {
                    StartWave(waveIndex_);
                    ++waveIndex_;
                    if (waveIndex_ >= mode_->nwaves) break;
                    if (mode_->waves[waveIndex_].interval > 0) {
                        waveCountdown_ = mode_->waves[waveIndex_].interval;
                        break;
                    }
                }
            }
        }
        if (waveIndex_ >= mode_->nwaves) allWavesStarted_ = true;
    }

    for (auto& w : waves_) {
        if (!w.started) continue;
        auto const& def = mode_->waves[w.idx];
        if (w.spawnIndex >= size_t(def.nspawns)) {
            if (w.nextWait > 100000) continue;
            w.nextWait = 100001;
            continue;
        }
        auto const& sp = def.spawns[w.spawnIndex];
        auto& rt = w.spawns[w.spawnIndex];
        if (rt.indexCant > sp.count) {
            w.nextWait++;
            if (w.nextWait > sp.next) {
                ++w.spawnIndex;
                w.nextWait = 0;
            }
            continue;
        }
        if (sp.interval - 1 > rt.counter) {
            rt.counter++;
            continue;
        }
        char const* type = sp.type;
        if (sp.aux && sp.aux[0]) {
            if (rt.indexSwap == sp.maxSame) {
                if (std::strcmp(type, sp.aux) == 0) type = sp.type; // never true
                rt.indexSwap = 0;
                // toggle: store current in indexSwap low bit is not enough; use flag
            }
        }
        // toggle logic with a per-spawn boolean emulated via indexSwap parity
        if (sp.aux && sp.aux[0] && sp.maxSame > 0) {
            int group = (rt.indexCant - 1) / sp.maxSame;
            type = (group % 2 == 0) ? sp.type : sp.aux;
        }
        int group = def.path;
        int variant = 0;
        if (sp.flying) {
            variant = sp.path;
        }
        else if (group >= 0 && group < level_->ngroups) {
            variant = RandInt(0, level_->groups[group].n - 1);
        }
        SpawnEnemy(type, group, variant);
        rt.indexSwap++;
        rt.indexCant++;
        rt.counter = 0;
    }

    if (allWavesStarted_ && enemies_.empty() && shots_.empty()) {
        bool done = true;
        for (auto& w : waves_) {
            if (w.started && w.spawnIndex < size_t(mode_->waves[w.idx].nspawns)) done = false;
        }
        if (done) Finish(Phase::Victory);
    }
}

void Game::StartWave(size_t i) {
    waves_[i].started = true;
    // Level.as:1217 — wave start (indexWaves != 0) with a notification pauses the level and opens
    // the matching modal; the power unlock + SignNewPower happen later in its onExit().
    if (i >= 1 && i < size_t(mode_->nwaves) && i < 64) {
        char const* n = mode_->waves[i].note1;
        int mt = -1;
        if (n && std::strcmp(n, "NotificationPowerReinforcement") == 0) mt = 1;
        else if (n && std::strcmp(n, "NotificationPowerFireball") == 0) mt = 2;
        if (mt >= 0 && !waveNoteModalShown_[i] && pmType_ < 0) {
            waveNoteModalShown_[i] = true;
            OpenPauseModal(mt);
        }
    }
}

void Game::SpawnEnemy(char const* type, int group, int variant) {
    auto const* def = FindEnemyStat(type);
    if (!def) return;
    auto e = MakeShared<Enemy>();
    e->st = MakeEnemyStat(*def);
    e->type = type;
    e->uid = nextEnemyUid_++;
    e->maxHp = e->hp = float(def->health);
    int gi = 0;
    for (int g = 0; g < group && g < level_->ngroups; ++g) gi += level_->groups[g].n;
    if (group < 0 || group >= level_->ngroups) group = 0;
    gi = 0;
    for (int g = 0; g < group; ++g) gi += level_->groups[g].n;
    variant = std::clamp(variant, 0, level_->groups[group].n - 1);
    e->path = &paths_[gi + variant];
    if (!e->path->pts.empty()) e->pos = e->path->pts[0];
    e->animT = RandF(0.f, 10.f);
    e->wobble = RandF(0.f, 6.28f);
    enemies_.push_back(std::move(e));
}

void Game::Tick() {
    // Level.as level loop runs updateEntities/menu.updateMenu only when status is LEVEL_NORMAL/PRE_WIN;
    // TutorialIntro pauses the level via level.pause(true) and resumes in destroyThis().
    if (tutPage_ >= 0 || pmType_ >= 0) return;   // TutorialIntro / pause modal hold level.pause(true)
    UpdatePowers();
    UpdateWaves();
    UpdateEnemies();
    UpdateTowers();
    UpdateSoldiers();
    UpdateShots();
    UpdateEffects();

    for (size_t i = 0; i < popups_.size();) {
        popups_[i].t -= kTickDt;
        popups_[i].pos.y -= 26.f * kTickDt;
        if (popups_[i].t <= 0.f) {
            popups_.erase(popups_.begin() + i);
        }
        else ++i;
    }

    for (size_t i = 0; i < effects_.size();) {
        effects_[i].t -= kTickDt;
        if (effects_[i].t <= 0.f) effects_.erase(effects_.begin() + i);
        else ++i;
    }

    for (size_t i = 0; i < enemies_.size();) {
        if (enemies_[i]->dead) {
            enemies_[i] = std::move(enemies_.back());
            enemies_.pop_back();
        }
        else ++i;
    }

    if (lives_ <= 0 && phase_ == Phase::Playing) Finish(Phase::Defeat);
}

void Game::UpdateEnemyClip(Enemy& e) {
    ClipSet const* cs = FindClips(e.type.c_str());
    if (!cs) { e.frame_ = 0; e.scaleX_ = 1.f; return; }

    auto playSeg = [&](int seg, ClipRange r, bool restart) {
        if (r.count <= 0) { e.frame_ = 0; return; }
        if (restart || e.animSeg_ != seg) { e.animSeg_ = seg; e.animTick_ = 0; }
        else ++e.animTick_;
        int off = r.loop ? (e.animTick_ % r.count) : std::min(e.animTick_, r.count - 1);
        e.frame_ = r.start + off;
    };

    if (e.dead) {
        ClipRange r = cs->dead.count > 0 ? cs->dead : cs->walking;
        if (r.count > 0) {
            int off = r.loop ? (e.deadTicks_ % r.count) : std::min(e.deadTicks_, r.count - 1);
            e.frame_ = r.start + off;
        } else e.frame_ = 0;
        return;
    }

    if (e.blocker) {
        if (cs->fighting.count > 0) {
            // chargeAttack plays "fighting" once (stop() on fightingEnd) and returns to idle between swings.
            bool fresh = (e.animSeg_ != 3);
            if (fresh) { e.animSeg_ = 3; e.animTick_ = 0; }
            else ++e.animTick_;
            if (e.animTick_ < cs->fighting.count) {
                e.frame_ = cs->fighting.start + std::min(e.animTick_, cs->fighting.count - 1);
            } else {
                e.frame_ = cs->idle.count > 0 ? cs->idle.start : (cs->fighting.start + cs->fighting.count - 1);
            }
            return;
        }
    }

    // getFacing(): angle = round(atan2(-dy, dx)*180/PI), wrapped to 0..360.
    float deg = std::atan2(-e.dirY, e.dirX) * 180.f / 3.14159265f;
    int a = int(std::lround(deg));
    if (a < 0) a += 360;
    int ds = (a > 55 && a < 135) ? 0 : (a >= 135 && a <= 240) ? 1 : (a > 240 && a < 315) ? 2 : 3;
    bool changed = (ds != e.dirState_);
    if (changed) {
        e.dirState_ = ds;
        if (ds == 1) e.scaleX_ = -1.f;
        else if (ds == 3) e.scaleX_ = 1.f;
        // up/down keep previous scaleX, matching getFacing().
    }
    int seg = (ds == 0) ? 1 : (ds == 2) ? 2 : 0;
    ClipRange r = (seg == 1) ? cs->walkingUp : (seg == 2) ? cs->walkingDown : cs->walking;
    if (r.count <= 0) { r = cs->walking; seg = 0; }
    playSeg(seg, r, changed);
}

void Game::UpdateEnemies() {
    for (auto& ep : enemies_) {
        auto& e = *ep;
        if (e.dead) {
            if (e.showCorpse_) {
                ++e.deadTicks_;
                UpdateEnemyClip(e);
                int dt = 50;
                if (auto cs = FindClips(e.type.c_str())) dt = cs->deadTime;
                if (e.deadTicks_ >= dt) e.showCorpse_ = false;
            }
            continue;
        }

        if (e.hitFlash > 0.f) e.hitFlash -= kTickDt * 4.f;
        if (e.slowT > 0.f) e.slowT -= kTickDt;
        else e.slowFactor = 1.f;
        if (e.poisonT > 0.f) {
            e.poisonT -= kTickDt;
            float d = e.poisonDps * kTickDt;
            e.hp -= d;
            if (e.hp <= 0.f) { KillEnemy(e, false); continue; }
        }
        if (e.burnT > 0.f) {
            e.burnT -= kTickDt;
            e.hp -= e.burnDps * kTickDt;
            if (e.hp <= 0.f) { KillEnemy(e, false); continue; }
        }
        if (e.rootT > 0.f) {
            // Ranger thorns: root for thornDuration*level frames, 40 damage every thornDamageTime (30) frames.
            e.rootT -= kTickDt;
            e.rootTickT -= kTickDt;
            if (e.rootTickT <= 0.f) {
                e.rootTickT += 1.f;
                DamageEnemyTrue(e, 40.f);
                if (e.hp <= 0.f) continue;
            }
        }

        if (e.fxFrames > 0) --e.fxFrames;
        e.animT += kTickDt;

        bool blocked = false;
        if (e.blocker) {
            auto* s = e.blocker;
            if (s->dead || s->hp <= 0.f) e.blocker = nullptr;
            else blocked = true;
        }

        if (e.rootT > 0.f) {
            // Thorned enemies cannot move or fight (EnemyCommon §_-QW§ returns true from specialMove).
            UpdateEnemyClip(e);
            continue;
        }

        if (blocked) {
            e.atkTimer--;
            if (e.atkTimer <= 0) {
                e.atkTimer = std::max(10, e.st.reload);
                e.animSeg_ = -1;   // restart "fighting" playhead on next attack swing (chargeAttack)
                auto* s = e.blocker;
                if (s) {
                    int dmg = RandInt(e.st.dmgMin, e.st.dmgMax);
                    bool negated = false;
                    if (s->kind == 6 && hero_ && hero_.pointer == s && heroBlockLevel_ > 0 && heroBlockCharge_ == 0 &&
                        heroCourageCharge_ == 0 && s->lvlAnim == 0) {
                        // SoldierHeroGerald.dodgeHit: 20*level % chance to negate the hit, play the "block" clip
                        // and counter for dodgeDamage * blockCounterDamageReturn / 100 (dodgeDamage = this hit).
                        int chance = kHeroGeneral.blockChance + kHeroGeneral.blockChanceInc * heroBlockLevel_;
                        if (RandInt(1, 100) <= chance) {
                            negated = true;
                            heroBlockCharge_ = 1;
                            heroBlockDmg_ = dmg;
                            HeroAddXp(50 * heroBlockLevel_ * kHeroGeneral.blockMod);   // §_-Aw§(2, blockCounterLevel)
                            TraceEvent("hero block lv=%d chance=%d hit=%d xp=%d", heroBlockLevel_, chance, dmg, heroXp_);
                        }
                    }
                    float mul = 1.f - std::clamp(s->armor, 0, 90) / 100.f;
                    if (!negated) s->hp -= dmg * mul;
                    if (!negated && s->hp <= 0.f) {
                        s->dead = true;
                        s->deadT = 0.f;
                        s->respawnT = float(std::max(30, s->respawnTicks));
                        if (s->kind == 6) {
                            TraceEvent("hero died at=(%.0f,%.0f) respawn=%d ticks", s->pos.x, s->pos.y, s->respawnTicks);
                            if (hero_.pointer == s) heroSelected_ = false;
                        }
                        for (auto& ee : enemies_) if (ee->blocker == s) ee->blocker = nullptr;
                    }
                }
            }
            UpdateEnemyClip(e);
            continue;
        }

        float speed = e.st.speed * e.slowFactor;
        e.dist += speed;
        XY prevPos = e.pos;
        e.pos = e.path->pts[0];
        if (e.dist >= e.path->total) {
            e.pos = e.path->pts.back();
        }
        else {
            int idx = 0;
            while (idx + 1 < int(e.path->cum.size()) && e.path->cum[idx + 1] < e.dist) ++idx;
            float segStart = e.path->cum[idx];
            float segLen = (idx + 1 < int(e.path->cum.size()) ? e.path->cum[idx + 1] : e.path->total) - segStart;
            float t = segLen > 0.001f ? (e.dist - segStart) / segLen : 0.f;
            XY a = e.path->pts[idx];
            XY b = e.path->pts[std::min(idx + 1, int(e.path->pts.size()) - 1)];
            e.pos = a + (b - a) * t;
        }

        {
            XY d = e.pos - prevPos;
            float len = std::sqrt(d.x * d.x + d.y * d.y);
            if (len > 0.001f) { e.dirX = d.x / len; e.dirY = d.y / len; }
        }

        // activation + escape: roughly 7 nodes before the end (~5.5 px/node)
        int node = 0;
        while (node + 1 < int(e.path->cum.size()) && e.path->cum[node + 1] < e.dist) ++node;
        e.active = node >= kNodeMargin;
        if (node + kExitAhead >= int(e.path->pts.size()) - 1 || e.dist >= e.path->total - 40.f) {
            KillEnemy(e, true);
            continue;
        }
        UpdateEnemyClip(e);
    }
}

Enemy* Game::FindTarget(Tower& t) {
    Enemy* best = nullptr;
    float bestDist = -1.f;
    XY center = { t.pos.x, t.pos.y - 10.f };
    for (auto& ep : enemies_) {
        auto& e = *ep;
        if (e.dead || !e.active) continue;
        XY d = e.pos - center;
        float rx = t.range;
        float ry = t.range * kRangeRatio;
        if (d.x * d.x / (rx * rx) + d.y * d.y / (ry * ry) > 1.f) continue;
        if (e.dist > bestDist) {
            bestDist = e.dist;
            best = &e;
        }
    }
    return best;
}

void Game::UpdateTowers() {
    for (auto& tp : towers_) {
        auto& t = *tp;
        if (t.timer > 0) t.timer--;
        if (t.abilityTimer > 0) t.abilityTimer--;
        if (t.flash > 0.f) t.flash -= kTickDt * 4.f;
        t.animT += kTickDt;
        for (int i = 0; i < 3; ++i) {
            if (t.specLv_[i] > 0 && t.specCd_[i] > 0) t.specCd_[i]--;
        }

        // Soldiers of any tower (barracks squads and the sorcerer's elemental) respawn after their timer.
        for (auto& sp : t.soldiers) {
            auto& s = *sp;
            if (s.removed) continue;
            if (s.dead) {
                s.respawnT -= 1.f;
                s.deadT += kTickDt;
                if (s.respawnT <= 0.f) {
                    s.dead = false;
                    s.hp = s.maxHp;
                    s.pos = t.pos + XY{ RandF(-14.f, 14.f), 6.f };
                    s.atkTimer = 0;
                }
            }
        }

        TowerSpecSet const* sset = (t.tier >= 4 && t.spec > 0) ? FindTowerSpecSet(t.type, t.spec) : nullptr;
        int sPoison = -1, sThorn = -1, sSniper = -1, sShrapnel = -1, sOver = -1, sCharged = -1;
        int sDeath = -1, sTele = -1, sPoly = -1, sMissile = -1, sCluster = -1;
        int sHealing = -1, sHoly = -1, sThrow = -1, sNets = -1;
        if (sset) {
            for (int i = 0; i < sset->count && i < 3; ++i) {
                if (t.specLv_[i] <= 0) continue;
                char const* k = sset->items[i].key;
                if (std::strcmp(k, "poison") == 0) sPoison = i;
                else if (std::strcmp(k, "thorn") == 0) sThorn = i;
                else if (std::strcmp(k, "sniper") == 0) sSniper = i;
                else if (std::strcmp(k, "shrapnel") == 0) sShrapnel = i;
                else if (std::strcmp(k, "overcharge") == 0) sOver = i;
                else if (std::strcmp(k, "charged") == 0) sCharged = i;
                else if (std::strcmp(k, "deathray") == 0) sDeath = i;
                else if (std::strcmp(k, "teleport") == 0) sTele = i;
                else if (std::strcmp(k, "polymorph") == 0) sPoly = i;
                else if (std::strcmp(k, "missile") == 0) sMissile = i;
                else if (std::strcmp(k, "cluster") == 0) sCluster = i;
                else if (std::strcmp(k, "healing") == 0) sHealing = i;
                else if (std::strcmp(k, "holystrike") == 0) sHoly = i;
                else if (std::strcmp(k, "throwing") == 0) sThrow = i;
                else if (std::strcmp(k, "nets") == 0) sNets = i;
            }
        }

        if (t.type == 3) {
            // ---- Paladin healing (SoldierPaladin § true§): every healingCoolDown frames, if a paladin is at
            // <= 70% health, charge 20 ticks then heal every hurt paladin for 40..60 * level.
            if (sHealing >= 0) {
                auto const& d = sset->items[sHealing];
                int lv = t.specLv_[sHealing];
                if (t.specAux_[sHealing] > 0) {
                    if (++t.specAux_[sHealing] >= 20) {
                        t.specAux_[sHealing] = 0;
                        t.specCd_[sHealing] = d.cd;
                        int healed = 0, total = 0;
                        int mask = t.specUid_[sHealing];   // paladins that were at <= 70% when the heal started
                        for (int si = 0; si < int(t.soldiers.size()); ++si) {
                            auto& s = *t.soldiers[si];
                            if ((mask & (1 << si)) == 0 || s.dead || s.removed) continue;
                            int amt = RandInt(d.p[0] * lv, d.p[1] * lv);
                            float before = s.hp;
                            s.hp = std::min(s.maxHp, s.hp + float(amt));
                            total += int(s.hp - before);
                            Effect fx; fx.pos = s.pos + XY{ 0, -12 }; fx.t = 0.35f; fx.life = 0.35f; fx.kind = 4; fx.radius = 16.f;
                            fx.color = { 255, 240, 160, 230 };
                            effects_.push_back(fx);
                            ++healed;
                        }
                        TraceEvent("healing lv=%d healed=%d hp=%d", lv, healed, total);
                    }
                } else if (t.specCd_[sHealing] <= 0) {
                    // SoldierPaladin.canHeal: this paladin's own health <= 70%; the original heals itself after 20 ticks.
                    int mask = 0, hurt = 0;
                    for (int si = 0; si < int(t.soldiers.size()); ++si) {
                        auto& s = *t.soldiers[si];
                        if (s.dead || s.removed) continue;
                        if (s.hp <= s.maxHp * 0.7f) { mask |= (1 << si); ++hurt; }
                    }
                    if (hurt > 0) { t.specUid_[sHealing] = mask; t.specAux_[sHealing] = 1; }
                }
            }
            // ---- Paladin holy strike (SoldierPaladin §_-AY§): 10% roll per tick with a ground enemy in the
            // 80px area; charge 31 ticks, at tick 15 hit every ground enemy in range for 25..45 * level (I_ARMOR).
            if (sHoly >= 0) {
                auto const& d = sset->items[sHoly];
                int lv = t.specLv_[sHoly];
                if (t.specAux_[sHoly] > 0) {
                    int a = ++t.specAux_[sHoly];
                    if (a == 15) {
                        int n = 0;
                        for (auto& ep : enemies_) {
                            auto& e = *ep;
                            if (e.dead || !e.active || e.st.flying) continue;
                            if (!InTowerRange(t.pos, e.pos, float(d.p[0]))) continue;
                            int dmg = RandInt(d.p[2] * lv, d.p[3] * lv);
                            e.fxKind = 2; e.fxFrames = 11;   // effect_HolyStrike (11 frames)
                            DamageEnemyTrue(e, float(dmg));   // holyStrike(): setDamage(dmg) default armor type
                            Effect fx; fx.pos = e.pos + XY{ 0, -10 }; fx.t = 0.35f; fx.life = 0.35f; fx.kind = 4; fx.radius = 22.f;
                            fx.color = { 255, 240, 170, 255 };
                            effects_.push_back(fx);
                            ++n;
                        }
                        TraceEvent("holystrike lv=%d hits=%d", lv, n);
                    }
                    if (t.specAux_[sHoly] >= 31) t.specAux_[sHoly] = 0;
                } else if (RandInt(1, 100) <= d.p[4]) {
                    int n = 0;
                    for (auto& ep : enemies_) {
                        auto& e = *ep;
                        if (e.dead || !e.active || e.st.flying) continue;
                        if (InTowerRange(t.pos, e.pos, float(d.p[0]))) { if (++n >= d.p[1]) break; }
                    }
                    if (n >= d.p[1]) t.specAux_[sHoly] = 1;
                }
            }
            // ---- Barbarian throwing axes (SoldierBarbarian §_-D6§ / Axe.as): each soldier every 90 frames
            // throws a fixed 24 + 10*level axe (P_ARMOR) at an active enemy 40px .. (240 + 20*level)px away.
            if (sThrow >= 0) {
                auto const& d = sset->items[sThrow];
                int lv = t.specLv_[sThrow];
                float width = float(d.p[0] + lv * d.p[5]);
                int axeDmg = d.p[2] + d.p[4] * lv;   // Axe.setLevelSettings: throwingMinDamage + inc*level
                for (auto& sp : t.soldiers) {
                    auto& s = *sp;
                    if (s.dead || s.removed) continue;
                    if (s.spCd > 0) { --s.spCd; continue; }
                    Enemy* best = nullptr;
                    for (auto& ep : enemies_) {
                        auto& e = *ep;
                        if (e.dead || !e.active) continue;
                        float dx = e.pos.x - s.pos.x, dy = e.pos.y - s.pos.y;
                        float rx = width * 0.5f, ry = rx * kRangeRatio;
                        if (dx * dx / (rx * rx) + dy * dy / (ry * ry) > 1.f) continue;
                        if (Len(e.pos - s.pos) <= float(d.p[1])) continue;
                        if (!best || e.dist > best->dist) best = &e;
                    }
                    if (best) {
                        s.spCd = d.cd;
                        Shot sh;
                        sh.kind = 0;
                        sh.from = s.pos + XY{ 0, -12 };
                        sh.pos = sh.from;
                        XY dir = best->pos - sh.from;
                        float len = Len(dir);
                        if (len < 1.f) len = 1.f;
                        sh.to = best->pos + (dir / len) * (best->st.speed * 4.f);
                        sh.target = best;
                        sh.dmg = axeDmg;
                        sh.magic = false;
                        sh.dur = 0.3f;
                        shots_.push_back(sh);
                        TraceEvent("throwing lv=%d dmg=%d target=%s", lv, axeDmg, best->type.c_str());
                    }
                }
            }
            // ---- Barbarian hunting nets (SoldierBarbarian §_-FY§ / DebuffNet): every 90 frames net one
            // un-slowed flying enemy in the 150px range -> speed -=(30 + 15*level)% for 90 frames.
            if (sNets >= 0) {
                auto const& d = sset->items[sNets];
                int lv = t.specLv_[sNets];
                if (t.specCd_[sNets] <= 0) {
                    Enemy* best = nullptr;
                    for (auto& ep : enemies_) {
                        auto& e = *ep;
                        if (e.dead || !e.active || !e.st.flying) continue;
                        if (e.slowT > 0.f) continue;   // DebuffNet/rocketeer/slow already active
                        if (!InTowerRange(t.pos, e.pos, float(d.p[0]))) continue;
                        best = &e;
                        break;
                    }
                    if (best) {
                        t.specCd_[sNets] = d.cd;
                        float pct = float(d.p[2] + d.p[3] * lv) / 100.f;   // 30 + 15*level %
                        float f = 1.f - pct;
                        if (f < best->slowFactor) best->slowFactor = f;
                        best->slowT = float(d.p[1]) / 30.f;                // 90 frames = 3 s
                        Effect fx; fx.pos = best->pos; fx.t = 0.4f; fx.life = 0.4f; fx.kind = 4; fx.radius = 20.f;
                        fx.color = { 210, 230, 255, 230 };
                        effects_.push_back(fx);
                        TraceEvent("nets lv=%d slow=%.0f%% target=%s", lv, pct * 100.f, best->type.c_str());
                    }
                }
            }
            continue;
        }

        bool busy = false;

        // Musketeer sniper (TowerArcherMusketeer §_-Gg§): 5 seek + 18 crosshair ticks, fire, 18 recovery ticks.
        // Blocks the normal reload like runSpecial() == true. Snipe chance = sniperDamagePercent * level.
        if (sSniper >= 0) {
            auto const& d = sset->items[sSniper];
            int lv = t.specLv_[sSniper];
            if (t.specAux_[sSniper] == 0 && t.specCd_[sSniper] <= 0) {
                Enemy* best = nullptr;
                float mul = float(d.p[1]) / 100.f;
                for (auto& ep : enemies_) {
                    auto& e = *ep;
                    if (e.dead || !e.active || IsBossType(e.type.c_str())) continue;
                    if (!InTowerRange(t.pos, e.pos, t.range, mul)) continue;
                    if (!best || e.dist > best->dist) best = &e;
                }
                if (best) { t.specUid_[sSniper] = best->uid; t.specAux_[sSniper] = 1; }
            }
            if (t.specAux_[sSniper] > 0) {
                busy = true;
                int a = t.specAux_[sSniper];
                if (a == 23) {
                    float pct = float(d.p[0] * lv);
                    Enemy* tg = EnemyByUid(t.specUid_[sSniper]);
                    if (tg && !tg->dead && tg->active) {
                        XY at = tg->pos;
                        bool head = RandInt(1, 100) <= int(pct);
                        TraceEvent("sniper lv=%d chance=%.0f headshot=%d target=%s hp=%.0f", lv, pct, head ? 1 : 0, tg->type.c_str(), tg->hp);
                        if (head) {
                            Popup p; p.pos = at + XY{ 0, -30 }; p.text = "headshot"; p.t = 0.8f; p.color = { 255, 130, 110, 255 };
                            popups_.push_back(p);
                            KillEnemy(*tg, false);
                        } else {
                            int dmg = RandInt(t.dmgMin, t.dmgMax) + int(pct * tg->maxHp / 100.f);
                            DamageEnemy(*tg, dmg, false);
                            TraceEvent("sniper body dmg=%d target=%s hp=%.0f", dmg, tg->type.c_str(), tg->hp);
                        }
                        Effect fx; fx.pos = at + XY{ 0, -14 }; fx.t = 0.2f; fx.life = 0.2f; fx.kind = 0; fx.radius = 14.f;
                        fx.color = { 255, 240, 200, 255 };
                        effects_.push_back(fx);
                        if (snd_.arrowHit) sound.Play(snd_.arrowHit, 0.35f);
                    }
                }
                ++t.specAux_[sSniper];
                if (t.specAux_[sSniper] >= 5 + 18 + 18) {
                    t.specAux_[sSniper] = 0;
                    t.specCd_[sSniper] = d.cd;
                    t.timer = 0;
                }
            }
        }

        // Musketeer shrapnel (TowerArcherMusketeer §_-Ds§): 16 fuse ticks then 6 bombs around the road
        // ahead of the target (70 degree steps), 26 ticks total; blocks the normal reload.
        if (sShrapnel >= 0 && !busy) {
            auto const& d = sset->items[sShrapnel];
            int lv = t.specLv_[sShrapnel];
            if (t.specAux_[sShrapnel] == 0 && t.specCd_[sShrapnel] <= 0) {
                Enemy* best = nullptr;
                float mul = float(d.p[3]) / 100.f;
                for (auto& ep : enemies_) {
                    auto& e = *ep;
                    if (e.dead || !e.active || e.st.flying) continue;
                    if (!InTowerRange(t.pos, e.pos, t.range, mul)) continue;
                    if (!best || e.dist > best->dist) best = &e;
                }
                if (best) { t.specUid_[sShrapnel] = best->uid; t.specAux_[sShrapnel] = 1; }
            }
            if (t.specAux_[sShrapnel] > 0) {
                busy = true;
                int a = t.specAux_[sShrapnel];
                if (a == 16) {
                    Enemy* tg = EnemyByUid(t.specUid_[sShrapnel]);
                    XY center = tg ? PosOnPath(*tg->path, tg->dist + 24.f) : t.pos;
                    for (int bi = 0; bi < d.p[5]; ++bi) {
                        float rad = float(bi * 70) * kPi / 180.f;
                        float rx = RandF(25.f, 65.f);
                        float ry = rx * 0.7f;
                        Shot s;
                        s.kind = 3;
                        s.from = center;
                        s.to = center + XY{ std::cos(rad) * rx, std::sin(rad) * ry };
                        s.pos = s.from;
                        s.dur = float(RandInt(4, 8)) / 30.f;
                        s.t = 0.f;
                        s.dmg = d.p[1] * lv;       // max (centre) damage
                        s.dmgHi = d.p[0] * lv;     // min (rim) damage
                        s.area = float(d.p[2]);
                        s.areaHalfArmor = true;
                        shots_.push_back(s);
                    }
                    if (snd_.bomb) sound.Play(snd_.bomb, 0.45f);
                    TraceEvent("shrapnel lv=%d bombs=%d center=(%.0f,%.0f)", lv, d.p[5], center.x, center.y);
                }
                ++t.specAux_[sShrapnel];
                if (t.specAux_[sShrapnel] >= 26) {
                    t.specAux_[sShrapnel] = 0;
                    t.specCd_[sShrapnel] = d.cd;
                    t.timer = 0;
                }
            }
        }

        // Ranger thorns (TowerArcherDruid): when >= thornMinEnemies unblocked ground enemies are in range,
        // charge 34 ticks; at charge tick 17 root up to thornMaxEnemies + 2*level enemies.
        if (sThorn >= 0) {
            auto const& d = sset->items[sThorn];
            int lv = t.specLv_[sThorn];
            if (t.specAux_[sThorn] > 0) {
                if (t.specAux_[sThorn] == d.p[5] - 17) {
                    int maxT = d.p[1] + 2 * lv;
                    int n = 0;
                    for (auto& ep : enemies_) {
                        auto& e = *ep;
                        if (e.dead || !e.active || e.st.flying || IsBossType(e.type.c_str())) continue;
                        if (e.blocker) continue;
                        if (!InTowerRange(t.pos, e.pos, t.range)) continue;
                        if (e.st.dodge > 0 && RandInt(1, 100) <= e.st.dodge) continue;
                        e.rootT = float(d.p[2] * lv) / 30.f;
                        e.rootTickT = 1.f;
                        Effect fx; fx.pos = e.pos + XY{ 0, -10 }; fx.t = 0.4f; fx.life = 0.4f; fx.kind = 4; fx.radius = 20.f;
                        fx.color = { 110, 220, 90, 255 };
                        effects_.push_back(fx);
                        if (++n >= maxT) break;
                    }
                    TraceEvent("thorn lv=%d rooted=%d max=%d", lv, n, maxT);
                }
                --t.specAux_[sThorn];
            } else if (t.specCd_[sThorn] <= 0) {
                int cnt = 0;
                for (auto& ep : enemies_) {
                    auto& e = *ep;
                    if (e.dead || !e.active || e.st.flying || IsBossType(e.type.c_str())) continue;
                    if (e.blocker) continue;
                    if (!InTowerRange(t.pos, e.pos, t.range)) continue;
                    if (++cnt >= d.p[0]) break;
                }
                if (cnt >= d.p[0]) {
                    t.specAux_[sThorn] = d.p[5];
                    t.specCd_[sThorn] = d.cd + d.p[5];
                }
            }
        }

        // ---- BFG cluster (TowerEngineerBfg §_-6w§ / BombBox / BombFragment): every 510 frames fires a
        // carrier at the road ahead of a ground target; it opens after 25 ticks into 1+2*level fragments
        // (area 70, 60..80 physical half armor).
        if (sCluster >= 0 && !busy) {
            auto const& d = sset->items[sCluster];
            int lv = t.specLv_[sCluster];
            if (t.specAux_[sCluster] == 0 && t.specCd_[sCluster] <= 0) {
                Enemy* best = nullptr;
                for (auto& ep : enemies_) {
                    auto& e = *ep;
                    if (e.dead || !e.active || e.st.flying) continue;
                    if (!InTowerRange(t.pos, e.pos, t.range)) continue;
                    if (!best || e.dist > best->dist) best = &e;
                }
                if (best) { t.specUid_[sCluster] = best->uid; t.specAux_[sCluster] = 1; }
            }
            if (t.specAux_[sCluster] > 0) {
                busy = true;
                int a = ++t.specAux_[sCluster];
                if (a == 15) {
                    Enemy* tg = EnemyByUid(t.specUid_[sCluster]);
                    Shot s;
                    s.kind = 4;              // BombBox carrier
                    s.from = t.pos + XY{ 0.f, -40.f };
                    s.pos = s.from;
                    s.to = tg ? PosOnPath(*tg->path, tg->dist + 24.f) + XY{ 0.f, -60.f } : s.from;
                    s.dur = 25.f / 30.f;
                    s.dmg = lv;
                    s.tgtUid = tg ? tg->uid : 0;
                    shots_.push_back(s);
                    TraceEvent("cluster lv=%d bombs=%d at=(%.0f,%.0f)", lv, d.p[3] + d.p[4] * lv, s.to.x, s.to.y);
                }
                if (t.specAux_[sCluster] >= 41) {
                    t.specAux_[sCluster] = 0;
                    t.specCd_[sCluster] = d.cd;
                    t.timer = 0;
                }
            }
        }
        // ---- BFG homing missile (TowerEngineerBfg §_-P3§ / Missile.as): every 330 frames, 14 tick launch
        // then a homing missile: area 40 ellipse, damage 60+40*level .. 100+40*level falling to the rim.
        if (sMissile >= 0 && !busy) {
            auto const& d = sset->items[sMissile];
            int lv = t.specLv_[sMissile];
            if (t.specAux_[sMissile] == 0 && t.specCd_[sMissile] <= 0) {
                float mul = 1.f + float(d.p[0]) / 100.f * float(lv);   // range * (1 + 0.2*level)
                Enemy* best = nullptr;
                for (auto& ep : enemies_) {
                    auto& e = *ep;
                    if (e.dead || !e.active) continue;
                    if (!InTowerRange(t.pos, e.pos, t.range, mul)) continue;
                    if (!best || e.dist > best->dist) best = &e;
                }
                if (best) { t.specUid_[sMissile] = best->uid; t.specAux_[sMissile] = 1; }
            }
            if (t.specAux_[sMissile] > 0) {
                busy = true;
                int a = ++t.specAux_[sMissile];
                if (a == 14) {
                    Enemy* tg = EnemyByUid(t.specUid_[sMissile]);
                    if (tg) {
                        Shot s;
                        s.kind = 5;             // homing missile (area falloff handled like kind 3)
                        s.from = t.pos + XY{ 0.f, -56.f };
                        s.pos = s.from;
                        s.to = tg->pos;
                        s.dur = 0.6f;
                        s.tgtUid = tg->uid;
                        s.dmg = d.p[3] + d.p[4] * lv;   // maxDamage 100 + 40*level
                        s.dmgHi = d.p[2] + d.p[4] * lv; // minDamage 60 + 40*level
                        s.area = float(d.p[1]);         // 40
                        shots_.push_back(s);
                        TraceEvent("missile lv=%d dmg=%d..%d", lv, s.dmgHi, s.dmg);
                    }
                }
                if (t.specAux_[sMissile] >= 24) {
                    t.specAux_[sMissile] = 0;
                    t.specCd_[sMissile] = d.cd;
                    t.timer = 0;
                }
            }
        }
        // ---- Arcane teleport (TowerMageArcane.evalTeleport / TeleportPortal): every 300 frames opens a
        // 50x35 portal at the most advanced enemy; up to (3+level)*level enemies are sent back
        // (20 + 5*level + rand(-3..6)) nodes, each enemy at most 3 times.
        if (sTele >= 0 && !busy) {
            auto const& d = sset->items[sTele];
            int lv = t.specLv_[sTele];
            if (t.specAux_[sTele] == 0 && t.specCd_[sTele] <= 0) {
                Enemy* best = nullptr;
                for (auto& ep : enemies_) {
                    auto& e = *ep;
                    if (e.dead || !e.active || IsBossType(e.type.c_str())) continue;
                    if (e.teleN >= d.p[4]) continue;
                    if (!InTowerRange(t.pos, e.pos, t.range)) continue;
                    if (!best || e.dist > best->dist) best = &e;
                }
                if (best) { t.specUid_[sTele] = best->uid; t.specAux_[sTele] = 1; }
            }
            if (t.specAux_[sTele] > 0) {
                busy = true;
                int a = ++t.specAux_[sTele];
                Enemy* tg = EnemyByUid(t.specUid_[sTele]);
                if (a == 5 && tg) {
                    int maxE = (d.p[0] + lv * d.p[1]) * lv;                  // teleportingMaxEnemies * level
                    int nodes = d.p[2] + lv * d.p[3] + RandInt(-3, 6);        // teleportingNodes + §_-H7§(-3,6)
                    XY portal = tg->pos;
                    std::vector<Enemy*> cand;
                    for (auto& ep : enemies_) {
                        auto& e = *ep;
                        if (e.dead || !e.active || IsBossType(e.type.c_str()) || e.teleN >= d.p[4]) continue;
                        float dx = (e.pos.x - portal.x) / 25.f, dy = (e.pos.y - portal.y) / 17.5f;
                        if (dx * dx + dy * dy > 1.f) continue;
                        cand.push_back(ep.pointer);
                    }
                    int n = 0;
                    for (auto* e : cand) {
                        if (n >= maxE) break;
                        TeleportEnemy(*e, nodes);
                        ++n;
                    }
                    Effect fx; fx.pos = portal + XY{ 0, -6 }; fx.t = 0.5f; fx.life = 0.5f; fx.kind = 4; fx.radius = 30.f;
                    fx.color = { 180, 140, 255, 240 };
                    effects_.push_back(fx);
                    TraceEvent("teleport lv=%d nodes=%d max=%d teleported=%d", lv, nodes, maxE, n);
                }
                if (t.specAux_[sTele] >= 12) {
                    t.specAux_[sTele] = 0;
                    t.specCd_[sTele] = d.cd;
                    t.timer = 0;
                }
            }
        }
        // ---- Sorcerer polymorph (TowerMageSorcerer.evalPolymorph / RayPolymorph): cooldown
        // 660 - 60*level frames; 10 tick charge then the target becomes a sheep (50% hp, no gold, +50% speed).
        if (sPoly >= 0 && !busy) {
            auto const& d = sset->items[sPoly];
            int lv = t.specLv_[sPoly];
            if (t.specAux_[sPoly] == 0 && t.specCd_[sPoly] <= 0) {
                Enemy* best = nullptr;
                for (auto& ep : enemies_) {
                    auto& e = *ep;
                    if (e.dead || !e.active || IsBossType(e.type.c_str())) continue;
                    if (e.type.rfind("EnemySheep", 0) == 0) continue;
                    if (!InTowerRange(t.pos, e.pos, t.range)) continue;
                    if (!best || e.dist > best->dist) best = &e;
                }
                if (best) { t.specUid_[sPoly] = best->uid; t.specAux_[sPoly] = 1; }
            }
            if (t.specAux_[sPoly] > 0) {
                busy = true;
                int a = ++t.specAux_[sPoly];
                if (a == 10) {
                    Enemy* tg = EnemyByUid(t.specUid_[sPoly]);
                    if (tg) {
                        XY at = tg->pos;
                        PolymorphEnemy(*tg, lv);
                        Effect fx; fx.pos = at + XY{ 0, -10 }; fx.t = 0.4f; fx.life = 0.4f; fx.kind = 4; fx.radius = 24.f;
                        fx.color = { 240, 200, 255, 240 };
                        effects_.push_back(fx);
                        TraceEvent("polymorph lv=%d", lv);
                    }
                }
                if (t.specAux_[sPoly] >= 20) {
                    t.specAux_[sPoly] = 0;
                    t.specCd_[sPoly] = d.cd - d.p[1] * lv;   // polymorphCoolDown - polymorphLessCoolDown * level
                    t.timer = 0;
                }
            }
        }

        if (!busy && t.timer <= 0) {
            Enemy* target = FindTarget(t);
            if (target) {
                bool fired = false;
                // Arcane death ray (TowerMageArcane.shoot / §_-G3§): when the cooldown (660 - 60*level frames)
                // is ready, the next normal attack disintegrates a non-boss target instead of a normal bolt.
                if (t.type == 1 && t.spec == 1 && sDeath >= 0 && t.specCd_[sDeath] <= 0 && !IsBossType(target->type.c_str())) {
                    auto const& d = sset->items[sDeath];
                    int lv = t.specLv_[sDeath];
                    XY at = target->pos;
                    DesintegrateEnemy(*target);
                    Effect fx; fx.pos = at + XY{ 0, -16 }; fx.t = 0.4f; fx.life = 0.4f; fx.kind = 4; fx.radius = 26.f;
                    fx.color = { 150, 200, 255, 255 };
                    effects_.push_back(fx);
                    t.specCd_[sDeath] = d.cd - d.p[0] * lv;
                    t.timer = std::max(4, t.reloadTicks);
                    t.flash = 1.f;
                    fired = true;
                    TraceEvent("deathray lv=%d target=%s", lv, target->type.c_str());
                }
                if (fired) {
                } else if (t.type == 2 && t.tier >= 4 && t.spec == 2) {

                    // Tesla (TowerEngineerTesla.shoot / RayTesla): instant chain lightning (3 + chargedBolt
                    // level jumps, damage 100% / 75% / 50%); every shot also spawns the overcharge StaticField.
                    if (sOver >= 0) {
                        ShockRing r; r.pos = t.pos; r.level = t.specLv_[sOver]; r.tick = 0;
                        shockRings_.push_back(r);
                    }
                    int chains = 3 + (sCharged >= 0 ? t.specLv_[sCharged] : 0);
                    int jumpRange = sCharged >= 0 ? sset->items[sCharged].p[2] : 80;
                    int hitUids[8]; int nh = 0;
                    Enemy* cur = target;
                    XY muzzle = t.pos + XY{ 6.f, -62.f };
                    XY arcFrom = muzzle;
                    for (int j = 0; j < chains && j < 8 && cur; ++j) {
                        float f = (j == 0) ? 1.f : (j == 1 ? 0.75f : 0.5f);
                        int dmg = std::max(1, int(RandInt(t.dmgMin, t.dmgMax) * f));
                        XY at = cur->pos;
                        { LightningArc arc; arc.from = arcFrom; arc.to = at + XY{ 0, -16 }; arcs_.push_back(arc); arcFrom = arc.to; }
                        cur->fxKind = 1; cur->fxFrames = 14;   // effect_TeslaHit follows the 14-tick RayTesla
                        hitUids[nh++] = cur->uid;
                        DamageEnemy(*cur, dmg, false, true);   // E_ARMOR
                        Effect fx; fx.pos = at + XY{ 0, -18 }; fx.t = 0.2f; fx.life = 0.2f; fx.kind = 4; fx.radius = 18.f;
                        fx.color = { 160, 210, 255, 255 };
                        effects_.push_back(fx);
                        Enemy* next = nullptr; float bestD = 1e9f;
                        for (auto& ep : enemies_) {
                            auto& e = *ep;
                            if (e.dead || !e.active) continue;
                            bool seen = false; for (int u = 0; u < nh; ++u) if (hitUids[u] == e.uid) { seen = true; break; }
                            if (seen) continue;
                            float dist = Len(e.pos - at);
                            if (dist <= float(jumpRange) && dist < bestD) { bestD = dist; next = &e; }
                        }
                        cur = next;
                    }
                    t.angle = std::atan2(target->pos.y - muzzle.y, target->pos.x - muzzle.x);
                    t.timer = std::max(4, t.reloadTicks);
                    t.flash = 1.f;
                    TraceEvent("tesla chains=%d/%d first=%s", nh, chains, target->type.c_str());
                } else {
                    // Ranger poison (TowerArcherRanger.createBullet): while the poison cooldown (12 ticks) is
                    // ready, prefer an un-poisoned target in range and carry DebuffPoison on the arrow.
                    int poisonSlot = -1;
                    if (sPoison >= 0 && t.specCd_[sPoison] <= 0) {
                        Enemy* best = nullptr;
                        for (auto& ep : enemies_) {
                            auto& e = *ep;
                            if (e.dead || !e.active || e.poisonT > 0.f) continue;
                            if (!InTowerRange(t.pos, e.pos, t.range)) continue;
                            if (!best || e.dist > best->dist) best = &e;
                        }
                        if (best) {
                            target = best;
                            poisonSlot = sPoison;
                            t.specCd_[sPoison] = sset->items[sPoison].cd;
                        }
                    }
                    XY muzzle = t.pos + XY{ 0, -34.f };
                    // aim a little ahead
                    XY dir = target->pos - muzzle;
                    float len = Len(dir);
                    if (len < 1.f) len = 1.f;
                    Shot s;
                    s.from = muzzle;
                    s.pos = muzzle;
                    s.to = target->pos + (dir / len) * (target->st.speed * 6.f);
                    s.target = target;
                    s.dmg = RandInt(t.dmgMin, t.dmgMax);
                    s.magic = t.type == 1;
                    s.areaHalfArmor = t.type == 2;
                    s.area = 0.f;
                    if (t.type == 2) {
                        s.kind = 2;
                        s.area = 55.f;
                        s.dur = 0.45f;
                        if (snd_.bomb) sound.Play(snd_.bomb, 0.4f);
                    }
                    else if (t.type == 1) {
                        s.kind = 1;
                        s.dur = 0.3f;
                    }
                    else {
                        s.kind = 0;
                        s.dur = 0.22f;
                        if (snd_.arrow) sound.Play(snd_.arrow, 0.35f);
                    }
                    if (poisonSlot >= 0) {
                        auto const& pd = sset->items[poisonSlot];
                        s.poisonDps = float(pd.p[1] * t.specLv_[poisonSlot]);
                        s.poisonDur = float(pd.p[0]) / 30.f;
                        TraceEvent("poison arrow lv=%d dps=%.0f dur=%.2f target=%s", t.specLv_[poisonSlot], s.poisonDps, s.poisonDur, target->type.c_str());
                    }
                    t.angle = std::atan2(s.to.y - muzzle.y, s.to.x - muzzle.x);
                    shots_.push_back(s);
                    t.timer = std::max(4, t.reloadTicks);
                    t.flash = 1.f;
                }
            }
        }

        // Mage special: occasional area blast.
        if (t.type == 1 && t.tier >= 2 && t.abilityTimer <= 0) {
            Enemy* target = FindTarget(t);
            if (target) {
                t.abilityTimer = 300;
                Effect fx; fx.pos = target->pos; fx.t = 0.35f; fx.life = 0.35f; fx.kind = 4; fx.radius = 34.f;
                fx.color = { 120, 160, 255, 255 };
                effects_.push_back(fx);
                for (auto& ep : enemies_) {
                    if (Len(ep->pos - target->pos) < 40.f) DamageEnemy(*ep, t.dmgMax, true);
                }
            }
        }
    }
}

void Game::UpdateSoldiers() {
    for (auto& sp : soldiers_) {
        auto& s = *sp;
        if (s.removed) continue;
        if (s.courageT > 0 && --s.courageT == 0) {
            // DebuffSoldierCourage.removeDebuff: revert the armor / damage bonus after 6 s.
            s.armor -= s.courageArmorB;
            s.dmgMin -= s.courageDmgB;
            s.dmgMax -= s.courageDmgB;
            s.courageArmorB = 0;
            s.courageDmgB = 0;
        }
        if (s.dead) {
            // Barracks soldiers respawn from their tower loop; the hero has no tower, so tick him here.
            if (s.kind == 6) {
                s.respawnT -= 1.f;
                s.deadT += kTickDt;
                if (s.respawnT <= 0.f) {
                    s.dead = false;
                    s.hp = s.maxHp;
                    s.pos = s.rally;
                    s.atkTimer = 0;
                    TraceEvent("hero respawn at=(%.0f,%.0f)", s.pos.x, s.pos.y);
                }
            }
            continue;
        }
        if (s.life > 0.f) {
            s.life -= kTickDt;
            if (s.life <= 0.f) { s.removed = true; continue; }
        }
        if (s.lvlAnim > 0) {
            // Hero level-up animation ("lvlUp" frames 30..55): stands still for 26 ticks.
            --s.lvlAnim;
            s.animT += kTickDt;
            continue;
        }
        if (s.kind == 6 && hero_ && hero_.pointer == &s) {
            // SoldierHeroGerald.runSpecial: courageReloadTimeCounter ticks every frame; the 24-tick "block"
            // counter and the 52-tick "courage" cast hold the hero in place (no move / attack).
            ++heroCourageReload_;
            if (heroBlockCharge_ > 0) {
                ++heroBlockCharge_;
                if (heroBlockCharge_ == 5) {
                    // evalBlockCounterAttack: at charge tick 5 counter for dodgeDamage * return% (I_ARMOR).
                    int pct = kHeroGeneral.blockReturn + kHeroGeneral.blockReturnInc * heroBlockLevel_;
                    if (s.target && !s.target->dead) {
                        int dmg = heroBlockDmg_ * pct / 100;
                        TraceEvent("hero block counter lv=%d pct=%d dmg=%d target=%s", heroBlockLevel_, pct, dmg, s.target->type.c_str());
                        DamageEnemyTrue(*s.target, float(dmg));
                    }
                }
                s.animT += kTickDt;
                if (heroBlockCharge_ >= 24) heroBlockCharge_ = 0;
                continue;
            }
            if (heroCourageCharge_ > 0) {
                ++heroCourageCharge_;
                if (heroCourageCharge_ == 17) {
                    // doCourage: buff every soldier inside 180x126 for 6 s (heal 15% max hp, +5*level armor,
                    // +2*level min/max damage) — DebuffSoldierCourage.
                    int lv = heroCourageLevel_;
                    int n = 0;
                    for (auto& osp : soldiers_) {
                        auto& o = *osp;
                        if (o.removed || o.dead || o.kind == 6) continue;
                        float dx = (o.pos.x - s.pos.x) / 90.f, dy = (o.pos.y - s.pos.y) / 63.f;
                        if (dx * dx + dy * dy > 1.f) continue;
                        int heal = int(o.maxHp * float(kHeroGeneral.courageHealPct) / 100.f);
                        o.hp = std::min(o.maxHp, o.hp + float(heal));
                        if (o.courageT == 0) {
                            o.courageArmorB = kHeroGeneral.courageArmorInc * lv;
                            o.courageDmgB = kHeroGeneral.courageDmgInc * lv;
                            o.armor += o.courageArmorB;
                            o.dmgMin += o.courageDmgB;
                            o.dmgMax += o.courageDmgB;
                        }
                        o.courageT = kHeroGeneral.courageDur;
                        Effect fx; fx.pos = o.pos + XY{ 0, -14 }; fx.t = 0.4f; fx.life = 0.4f; fx.kind = 4; fx.radius = 16.f;
                        fx.color = { 255, 220, 110, 230 };
                        effects_.push_back(fx);
                        ++n;
                    }
                    TraceEvent("hero courage lv=%d buffed=%d +heal%d%% +armor%d +dmg%d", lv, n, kHeroGeneral.courageHealPct, kHeroGeneral.courageArmorInc * lv, kHeroGeneral.courageDmgInc * lv);
                }
                s.animT += kTickDt;
                if (heroCourageCharge_ >= 52) { heroCourageCharge_ = 0; heroCourageReload_ = 0; }
                continue;
            }
            // canCourage: ready + at least 2 fighting buffable soldiers inside 180x126 around the hero.
            if (heroCourageLevel_ > 0 && heroCourageReload_ >= kHeroGeneral.courageReload && s.target != nullptr) {
                int cnt = 0;
                for (auto& osp : soldiers_) {
                    auto& o = *osp;
                    if (o.removed || o.dead || o.kind == 6 || !o.target) continue;
                    float dx = (o.pos.x - s.pos.x) / 90.f, dy = (o.pos.y - s.pos.y) / 63.f;
                    if (dx * dx + dy * dy > 1.f) continue;
                    if (++cnt >= 2) break;
                }
                if (cnt >= 2) {
                    heroCourageCharge_ = 1;
                    HeroAddXp(50 * heroCourageLevel_ * kHeroGeneral.courageMod);   // §_-Aw§(1, courageLevel)
                    TraceEvent("hero courage start lv=%d xp=%d", heroCourageLevel_, heroXp_);
                    continue;
                }
            }
        }

        // Regen from GameSettings soldiers.*.regen every regenReload frames (was a flat 10 hp/s for all kinds).
        if (s.hp < s.maxHp && ++s.regenTick >= std::max(1, s.regenReload)) {
            s.regenTick = 0;
            s.hp = std::min(s.maxHp, s.hp + float(s.regen));
        }
        if (!s.lowLogged && s.hp <= s.maxHp * 0.7f) {
            s.lowLogged = true;
            TraceEvent("soldier low kind=%d hp=%.0f/%.0f", s.kind, s.hp, s.maxHp);
        } else if (s.lowLogged && s.hp > s.maxHp * 0.75f) {
            s.lowLogged = false;
        }
        s.animT += kTickDt;

        if (s.target) {
            if (s.target->dead || s.target->hp <= 0.f) {
                if (s.target->blocker == &s) s.target->blocker = nullptr;
                s.target = nullptr;
            }
        }

        if (!s.target) {
            // acquire nearest unblocked ground enemy near the rally point
            Enemy* best = nullptr;
            float bestD = 1e9f;
            for (auto& ep : enemies_) {
                auto& e = *ep;
                if (e.dead || e.st.flying) continue;
                if (e.blocker && e.blocker != &s) continue;
                float d = Len(e.pos - s.rally);
                if (d < s.range && d < bestD) { bestD = d; best = &e; }
            }
            if (best) {
                s.target = best;
                best->blocker = &s;
                TraceEvent("soldier kind=%d engages %s hp=%.0f at=(%.0f,%.0f)", s.kind, best->type.c_str(), best->hp, best->pos.x, best->pos.y);
            }
        }

        XY goal = s.rally;
        if (s.target) {
            XY to = s.target->pos - s.pos;
            float d = Len(to);
            if (d > 22.f) goal = s.target->pos - to * (22.f / d);
            else goal = s.pos;
        }

        XY d = goal - s.pos;
        float dist = Len(d);
        if (dist > 1.f) {
            float sp2 = 60.f * kTickDt;
            if (dist < sp2) s.pos = goal;
            else s.pos += d * (sp2 / dist);
            s.facing = d.x >= 0.f ? 1.f : -1.f;
        }

        // attack
        s.atkTimer--;
        if (s.atkTimer <= 0) {
            Enemy* victim = nullptr;
            for (auto& ep : enemies_) {
                auto& e = *ep;
                if (e.dead || e.st.flying) continue;
                if (e.blocker == &s || (s.target == &e)) { victim = &e; break; }
            }
            if (!victim) {
                for (auto& ep : enemies_) {
                    auto& e = *ep;
                    if (e.dead || e.st.flying) continue;
                    if (Len(e.pos - s.pos) < 26.f) { victim = &e; break; }
                }
            }
            if (victim) {
                s.atkTimer = s.reload;
                if (s.kind == 5) {
                    // SoldierElemental.areaAttack: ellipse 70 x (70*rangeRatio) centred 30px in front of the
                    // elemental, up to 4 active ground enemies, physical (P_ARMOR).
                    XY ac{ s.pos.x + s.facing * 30.f, s.pos.y };
                    float rx = 35.f, ry = 35.f * kRangeRatio;
                    int n = 0;
                    for (auto& ep : enemies_) {
                        auto& e = *ep;
                        if (e.dead || !e.active || e.st.flying) continue;
                        float dx = (e.pos.x - ac.x) / rx, dy = (e.pos.y - ac.y) / ry;
                        if (dx * dx + dy * dy > 1.f) continue;
                        DamageEnemy(e, RandInt(s.dmgMin, s.dmgMax), false);
                        if (++n >= 4) break;
                    }
                    Effect fx; fx.pos = ac; fx.t = 0.25f; fx.life = 0.25f; fx.kind = 1; fx.radius = 34.f;
                    fx.color = { 170, 140, 110, 200 };
                    effects_.push_back(fx);
                    TraceEvent("elemental area hits=%d dmg=%d..%d", n, s.dmgMin, s.dmgMax);
                } else if (s.kind == 6) {
                    // SoldierHero.hitEnemy: XP = armor-reduced damage dealt * xpMultiplier(3); a killing blow adds
                    // 20% of the enemy's max health (min 1) — §_-AB§.
                    int dmg = RandInt(s.dmgMin, s.dmgMax);
                    float before = victim->hp;
                    DamageEnemy(*victim, dmg, false);
                    float dealt = std::clamp(before - victim->hp, 0.f, before);
                    if (dealt >= 0.5f || victim->dead) {
                        int gain = int(dealt) * kHeroGeneral.xpMul;
                        if (victim->dead) gain += std::max(1, int(victim->maxHp) * 20 / 100);
                        HeroAddXp(gain);
                        TraceEvent("hero xp +%d (total %d lvl %d) target=%s", gain, heroXp_, heroLevel_, victim->type.c_str());
                    }
                } else {
                    int dmg = RandInt(s.dmgMin, s.dmgMax);
                    DamageEnemy(*victim, dmg, false);
                }
            }
        }
    }

    for (size_t i = 0; i < soldiers_.size();) {
        if (soldiers_[i]->removed) { soldiers_[i] = std::move(soldiers_.back()); soldiers_.pop_back(); }
        else ++i;
    }
}

void Game::DamageEnemy(Enemy& e, int dmg, bool magic, bool halfArmor) {
    if (e.dead) return;
    if (!magic && e.st.dodge > 0 && RandInt(1, 100) <= e.st.dodge) {
        Popup p; p.pos = e.pos + XY{ 0, -30 }; p.text = "miss"; p.t = 0.6f; p.color = { 220, 220, 220, 255 };
        popups_.push_back(p);
        return;
    }
    int armor = magic ? e.st.magicArmor : e.st.armor;
    if (halfArmor) armor /= 2;
    float mul = 1.f - std::clamp(armor, 0, 95) / 100.f;
    e.hp -= dmg * mul;
    e.hitFlash = 1.f;
    Effect fx; fx.pos = e.pos + XY{ 0, -18 }; fx.t = 0.18f; fx.life = 0.18f; fx.kind = 0; fx.radius = 10.f;
    fx.color = magic ? RGBA8{ 120, 150, 255, 255 } : RGBA8{ 255, 230, 160, 255 };
    effects_.push_back(fx);
    if (e.hp <= 0.f) KillEnemy(e, false);
}

// I_ARMOR damage (poison ticks, Tesla overcharge): never dodged, ignores armor.
void Game::DamageEnemyTrue(Enemy& e, float dmg) {
    if (e.dead) return;
    e.hp -= dmg;
    e.hitFlash = 1.f;
    if (e.hp <= 0.f) KillEnemy(e, false);
}

Enemy* Game::EnemyByUid(int uid) {
    if (uid <= 0) return nullptr;
    for (auto& ep : enemies_) {
        if (!ep->dead && ep->uid == uid) return ep.pointer;
    }
    return nullptr;
}

// Arcane death ray (RayArcaneDesintegrate / EnemyCommon.desintegrate): removed without gold or corpse.
void Game::DesintegrateEnemy(Enemy& e) {
    if (e.dead) return;
    e.dead = true;
    e.hitFlash = 0.f;
    e.showCorpse_ = false;
    e.deadTicks_ = 0;
    e.animSeg_ = -1;
    if (e.blocker) {
        if (e.blocker->target == &e) e.blocker->target = nullptr;
        e.blocker = nullptr;
    }
    Popup p; p.pos = e.pos + XY{ 0, -32 }; p.text = "zap"; p.t = 0.7f; p.color = { 160, 200, 255, 255 };
    popups_.push_back(p);
}

// Sorcerer polymorph (EnemyCommon.polymorph): target becomes EnemySheepGround / EnemySheepFlying with
// polymorphDamage (50%) of current and max health, no gold, speed * 1.5, and is released from melee.
void Game::PolymorphEnemy(Enemy& e, int lv) {
    if (e.dead) return;
    (void)lv;
    float nh = std::max(1.f, e.hp * 50.f / 100.f);
    float nm = std::max(1.f, e.maxHp * 50.f / 100.f);
    e.type = e.st.flying ? "EnemySheepFlying" : "EnemySheepGround";
    e.maxHp = nm;
    e.hp = nh;
    e.st.gold = 0;
    e.st.speed *= 1.5f;
    e.st.armor = 0;
    e.st.magicArmor = 0;
    e.st.dodge = 0;
    if (e.blocker) {
        if (e.blocker->target == &e) e.blocker->target = nullptr;
        e.blocker = nullptr;
    }
    e.animSeg_ = -1;
    e.animTick_ = 0;
}

// Arcane teleport (EnemyCommon.teleportMe): jumps back `nodes` path nodes (our paths are point lists,
// so the enemy's distance is snapped to the cumulative length of the earlier node).
void Game::TeleportEnemy(Enemy& e, int nodes) {
    if (e.dead || !e.path || e.path->pts.size() < 2) return;
    int cur = 0;
    while (cur + 1 < int(e.path->cum.size()) && e.path->cum[cur + 1] < e.dist) ++cur;
    int dst = std::max(0, cur - std::max(1, nodes));
    e.dist = e.path->cum[dst];
    e.pos = e.path->pts[dst];
    e.teleN++;
    e.blocker = nullptr;
    e.animSeg_ = -1;
    Effect fx; fx.pos = e.pos + XY{ 0, -10 }; fx.t = 0.3f; fx.life = 0.3f; fx.kind = 4; fx.radius = 18.f;
    fx.color = { 180, 140, 255, 230 };
    effects_.push_back(fx);
}

void Game::KillEnemy(Enemy& e, bool escaped) {
    if (e.dead) return;
    e.dead = true;
    e.hitFlash = 0.f;
    e.deadTicks_ = 0;
    e.showCorpse_ = !escaped;
    e.animSeg_ = -1;
    e.animTick_ = 0;
    if (e.blocker) {
        if (e.blocker->target == &e) e.blocker->target = nullptr;
        e.blocker = nullptr;
    }
    if (escaped) {
        lives_ -= e.st.cost;
        if (snd_.lose) sound.Play(snd_.lose, 0.6f);
        Effect fx; fx.pos = { 350, 300 }; fx.t = 0.4f; fx.life = 0.4f; fx.kind = 1; fx.radius = 60.f;
        fx.color = { 220, 60, 50, 200 };
        effects_.push_back(fx);
    }
    else {
        cash_ += e.st.gold;
        Popup p; p.pos = e.pos + XY{ 0, -36 }; p.text = "+" + std::to_string(e.st.gold); p.t = 0.8f;
        popups_.push_back(p);
        Effect fx; fx.pos = e.pos; fx.t = 0.35f; fx.life = 0.35f; fx.kind = 5; fx.radius = 18.f;
        fx.color = { 220, 220, 220, 120 };
        effects_.push_back(fx);
        if (RandInt(0, 3) == 0 && snd_.dead[RandInt(0, 3)]) sound.Play(snd_.dead[RandInt(0, 3)], 0.3f);
    }
}

void Game::UpdateShots() {
    for (size_t i = 0; i < shots_.size();) {
        Shot cur = shots_[i];   // copy: impact/spawn may push_back and reallocate shots_
        cur.t += kTickDt / std::max(0.01f, cur.dur);
        if (cur.kind == 5) {
            Enemy* tg = EnemyByUid(cur.tgtUid);
            if (tg && !tg->dead) cur.to = tg->pos;
        }
        if (cur.t >= 1.f) {
            // impact
            XY at = cur.to;
            if (cur.kind == 5 || cur.kind == 3) {
                // Shrapnel bomb / homing missile: ellipse area*1.5 x area, damage falls off from
                // max at the centre to min at the rim, physical half armor (bombHit / E_ARMOR).
                float w = cur.area * 1.5f, h = cur.area;
                Effect fx; fx.pos = at; fx.t = 0.25f; fx.life = 0.25f; fx.kind = 4; fx.radius = cur.area * 0.6f;
                fx.color = { 255, 200, 120, 235 };
                effects_.push_back(fx);
                if (snd_.explode) sound.Play(snd_.explode, 0.25f);
                for (auto& ep : enemies_) {
                    auto& e = *ep;
                    if (e.dead || !e.active) continue;
                    float dx = (e.pos.x - at.x) / (w * 0.5f);
                    float dy = (e.pos.y - at.y) / (h * 0.5f);
                    float re = std::sqrt(dx * dx + dy * dy);
                    if (re > 1.f) continue;
                    int dmg = int(std::lround(float(cur.dmg) - re * float(cur.dmg - cur.dmgHi)));
                    dmg = std::clamp(dmg, cur.dmgHi, cur.dmg);
                    DamageEnemy(e, dmg, false, true);
                }
                if (cur.kind == 5) TraceEvent("missile hit at=(%.0f,%.0f)", at.x, at.y);
            }
            else if (cur.kind == 4) {
                // BFG BombBox opens: 1 + 2*level BombFragment drops along the target's road nodes
                // (every 7 nodes around currentNode + 2, +-6px jitter); each is a kind 3 bomb: area 70, 60..80.
                TowerSpecSet const* bfgSet = FindTowerSpecSet(2, 1);
                int frags = 0;
                if (bfgSet) {
                    auto const& d = bfgSet->items[0];   // cluster
                    int lv = std::max(1, cur.dmg);
                    int nBombs = d.p[3] + d.p[4] * lv;
                    int half = (nBombs / 2) * 7;
                    Enemy* tg = EnemyByUid(cur.tgtUid);
                    for (int k = -half; k <= half; k += 7) {
                        XY pt = at;
                        if (tg) {
                            int node = 0;
                            while (node + 1 < int(tg->path->cum.size()) && tg->path->cum[node + 1] < tg->dist) ++node;
                            int ni = node + 2 + k;
                            if (ni < 0 || ni >= int(tg->path->pts.size())) continue;
                            pt = tg->path->pts[ni] + XY{ RandF(-6.f, 6.f), RandF(-6.f, 6.f) };
                        } else {
                            pt = at + XY{ RandF(-30.f, 30.f) + float(k) * 2.f, RandF(-20.f, 20.f) };
                        }
                        Shot f;
                        f.kind = 3;
                        f.from = at;
                        f.pos = at;
                        f.to = pt;
                        f.dur = float(10 + frags) / 30.f;
                        f.dmg = d.p[2];            // 80 max
                        f.dmgHi = d.p[1];          // 60 min
                        f.area = float(d.p[0]);    // 70
                        shots_.push_back(f);
                        ++frags;
                    }
                }
                Effect fx; fx.pos = at; fx.t = 0.25f; fx.life = 0.25f; fx.kind = 4; fx.radius = 18.f;
                fx.color = { 255, 220, 140, 230 };
                effects_.push_back(fx);
                TraceEvent("cluster open fragments=%d", frags);
            }
            else if (cur.area > 0.f) {
                Effect fx; fx.pos = at; fx.t = 0.4f; fx.life = 0.4f; fx.kind = 1; fx.radius = cur.area;
                fx.color = { 255, 190, 90, 255 };
                effects_.push_back(fx);
                if (snd_.explode) sound.Play(snd_.explode, 0.45f);
                for (auto& ep : enemies_) {
                    if (!ep->dead && Len(ep->pos - at) < cur.area) {
                        DamageEnemy(*ep, cur.dmg, false, true);
                    }
                }
            }
            else if (cur.target && !cur.target->dead) {
                DamageEnemy(*cur.target, cur.dmg, cur.magic);
                if (cur.poisonDps > 0.f && !cur.target->dead) {
                    // DebuffPoison: poisonDamage * level per second for poisonDuration (90) frames, ignores armor.
                    cur.target->poisonDps = cur.poisonDps;
                    cur.target->poisonT = cur.poisonDur;
                }
                if (snd_.arrowHit) sound.Play(snd_.arrowHit, 0.3f);
            }
            shots_[i] = std::move(shots_.back());
            shots_.pop_back();
        }
        else {
            XY p;
            if (cur.kind == 2) {
                // parabola
                p = cur.from + (cur.to - cur.from) * cur.t;
                p.y -= std::sin(cur.t * kPi) * 46.f;
            }
            else {
                p = cur.from + (cur.to - cur.from) * cur.t;
            }
            shots_[i].t = cur.t;
            shots_[i].to = cur.to;
            shots_[i].pos = p;
            ++i;
        }
    }
}

void Game::UpdateEffects() {
    for (size_t i = 0; i < arcs_.size();) {
        arcs_[i].t -= kTickDt;
        if (arcs_[i].t <= 0.f) arcs_.erase(arcs_.begin() + i);
        else ++i;
    }
    // Tesla overcharge StaticField (StaticField.as): expands 15 px/tick to overchargeArea (260) over 18 ticks,
    // then hits every active enemy inside the 260 x 260*rangeRatio ellipse for I_ARMOR damage 10*lv-10+10*lv.
    for (size_t i = 0; i < shockRings_.size();) {
        auto& r = shockRings_[i];
        ++r.tick;
        if (r.tick >= 18) {
            float w = 260.f, h = 260.f * kRangeRatio;
            XY c = { r.pos.x, r.pos.y - 10.f };
            int dmin = 10 * r.level, dmax = 10 + 10 * r.level;
            int hitN = 0;
            for (auto& ep : enemies_) {
                auto& e = *ep;
                if (e.dead || !e.active) continue;
                float dx = (e.pos.x - c.x) / (w * 0.5f), dy = (e.pos.y - c.y) / (h * 0.5f);
                if (dx * dx + dy * dy <= 1.f) {
                    int dmg = dmin + RandInt(0, std::max(0, dmax - dmin));
                    DamageEnemyTrue(e, float(dmg));
                    ++hitN;
                }
            }
            TraceEvent("overcharge lv=%d hits=%d", r.level, hitN);
            Effect fx; fx.pos = c; fx.t = 0.35f; fx.life = 0.35f; fx.kind = 4; fx.radius = 110.f;
            fx.color = { 150, 200, 255, 220 };
            effects_.push_back(fx);
            shockRings_.erase(shockRings_.begin() + i);
        }
        else ++i;
    }
}

// ---------------------------------------------------------------------------
// interaction

int Game::SpotAt(XY p) {
    for (int i = 0; i < int(spots_.size()); ++i) {
        auto& s = spots_[i];
        if (!s.tower && Len(p - XY{ s.def->x, s.def->y }) < 28.f) return i;
    }
    return -1;
}

Tower* Game::TowerAt(XY p) {
    for (auto& t : towers_) {
        if (Len(p - t->pos) < 30.f) return t.pointer;
    }
    return nullptr;
}

void Game::HandleLevelClick(XY p) {
    if (phase_ != Phase::Playing) {
        // overlay buttons
        if (p.y > 400.f && p.y < 440.f) {
            if (p.x > 230.f && p.x < 330.f) { ResetLevel(); return; }
            if (p.x > 370.f && p.x < 470.f) { BackToMenu(); return; }
        }
        return;
    }

    // Pause modal (Level.sendPauseNotification): blocks every level click until destroyed; only butClose
    // accepts CLICK while ENABLED.
    if (pmType_ >= 0) {
        if (pmStatus_ == 1) {
            auto const& d = kPauseModalDefs[pmType_];
            if (HitBox(p, d.hitX0, d.hitY0, d.hitX1, d.hitY1)) ClosePauseModal();
        }
        return;
    }

    // TutorialIntro.as: button CLICK listeners attach when currentStatus becomes ENABLED (after 12 IN frames).
    if (tutPage_ >= 0) {
        if (tutStatus_ != 1) return;
        struct Box { float x0, y0, x1, y1; };
        auto hit = [](Box b, XY q) { return q.x >= b.x0 && q.x <= b.x1 && q.y >= b.y0 && q.y <= b.y1; };
        if (tutFrame_ == 12 || tutFrame_ == 27) {
            bool first = (tutFrame_ == 12);
            Box nb = first ? Box{ 363, 460, 550, 514 } : Box{ 363, 416, 550, 470 };
            Box sb = first ? Box{ 174, 461, 360, 512 } : Box{ 174, 417, 360, 468 };
            if (hit(nb, p)) {
                // §_-3Q§: ++pageCounter; play() to enabled2 (27) or enabled3 (42). Second NEXT removes
                // listeners and plays no open sound; nextPage 1 plays playGUINotificationOpen.
                tutPage_ = first ? 1 : 2;
                tutStopFrame_ = first ? 27 : 42;
                if (first && snd_.notifOpen) sound.Play(snd_.notifOpen, 1.f);
                tutHover_ = 0;
                tutPress_ = false;
            }
            else if (hit(sb, p)) {
                // §_-12§ SKIP: currentStatus = OUT, gotoAndPlay("out").
                tutStatus_ = 2;
                tutOutTicks_ = 0;
                tutHover_ = 0;
                tutPress_ = false;
            }
            return;
        }
        if (tutFrame_ == 42) {
            if (hit(Box{ 264, 411, 460, 472 }, p)) {   // clickNext2 (butNext2, page 3 "Got it!")
                tutStatus_ = 2;
                tutOutTicks_ = 0;
                tutHover_ = 0;
                tutPress_ = false;
            }
            return;
        }
        return;
    }

    if (pendingPower_ >= 0) {
        int pw = pendingPower_;
        pendingPower_ = -1;
        if (pw == 0 || pw == 1) {
            auto& s = powers_[pw];
            if (s.phase == PowerPhase::Ready) {
                if (pw == 0) FireBall(p); else Reinforce(p);
                s.phase = PowerPhase::Cooling;
                s.cd = s.cdMax;
            }
        } else if (pw == 2 && lightningCd_ <= 0.f) { Lightning(p); lightningCd_ = 18.f; }
        return;
    }

    // NotificationSecondLevel.click (status == NORMAL): closes notificationSign bubble immediately
    // and opens the pause encyclopedia modal (modal not ported); closing that modal calls
    // closeSelected() -> closeMe() on the card. Here we close the bubble and run closeMe() animation.
    // notificationClose (7348) is permanently visible=false in this build, so it has no hit area.
    // Hero control (SoldierHero.clickEvents / §_-Nh§ -> heroRallyPoint): click the hero to select him,
    // then click the map to move his rally point (changeRallyPoint).
    if (hero_ && !hero_->removed) {
        // Hero portrait HUD rect (35,60)-(87,120) behaves like clicking the hero (click() toggles selection).
        if (!hero_->dead && HitBox(p, 35.f, 60.f, 87.f, 120.f)) {
            if (heroSelected_) { heroSelected_ = false; TraceEvent("hero deselect (portrait)"); }
            else { heroSelected_ = true; TraceEvent("hero select (portrait)"); }
            return;
        }
        if (heroSelected_) {
            ChangeHeroRally(p);
            return;
        }
        if (!hero_->dead && Len(p - hero_->pos) < 34.f) {
            heroSelected_ = true;
            TraceEvent("hero select at=(%.0f,%.0f)", hero_->pos.x, hero_->pos.y);
            return;
        }
    }

    // NotificationSecondLevel.click (status == NORMAL): closes the bubble (notificationSign.closeMe())
    // and opens NotificationEnemyGoblin (Level.sendPauseNotification); onExit() runs closeSelected().
    if (notifActive_ && notifStatus_ == 0 && HitBox(p, 22.f, 70.f, 82.f, 125.f)) {
        notifBubble_ = false;
        OpenPauseModal(0);
        return;
    }

    // START BATTLE! sign (pre-battle phase); building is still allowed here
    if (preBattle_) {
        if (p.x > 546.f && p.x < 700.f && p.y > 518.f && p.y < 578.f) {
            preBattle_ = false;
            waveCountdown_ = 1;
            firstWave_ = false;
            return;
        }
    }

    // top-right buttons
    if (InCircle(p, { 616, 37 }, 21)) { paused_ = paused_ ? 0 : 1; return; }

    // power buttons (two slots inside the MenuBottom wood panel)
    if (p.y > 528.f && p.y < 596.f) {
        for (int i = 0; i < 2; ++i) {
            float bx = i == 0 ? 47.f : 112.f;
            if (HitBox(p, bx, 529.f, bx + 55.f, 592.f)) {
                // §_-3J§::intro clicking the selected power button cancels its pointer.
                if (pendingPower_ == i) pendingPower_ = -1;
                else if (powers_[i].phase == PowerPhase::Ready || powers_[i].phase == PowerPhase::Refresh) {
                    // §_-B5§ isActive turns true as soon as opening finishes (before refresh plays).
                    powers_[i].phase = PowerPhase::Ready;
                    powers_[i].rest17 = false;
                    pendingPower_ = i;
                    // §_-B5§::§_-Cj§ closes Level1.powerSign when a power pointer is created.
                    powerSignActive_ = false;
                }
                return;
            }
        }
        if (InCircle(p, { 663, 573 }, 22)) { paused_ = paused_ ? 0 : 1; return; }
    }

    // wave flag
    if (InCircle(p, { 310, 42 }, 24)) {
        if (!allWavesStarted_ && waveIndex_ < mode_->nwaves) {
            int bonus = std::max(0, waveCountdown_) / 30;
            AddCash(bonus, { 310, 66 });
            // Level.as §_-3v§: menu.§_-d§(interval - intervalWaveCounter) shortens active cooldowns.
            for (auto& s : powers_) {
                if (s.phase == PowerPhase::Cooling) {
                    s.cd = std::max(0.01f, s.cd - std::max(0, waveCountdown_) * kTickDt);
                }
            }
            while (waveIndex_ < mode_->nwaves) {
                StartWave(waveIndex_);
                ++waveIndex_;
                if (waveIndex_ >= mode_->nwaves) { allWavesStarted_ = true; break; }
                if (mode_->waves[waveIndex_].interval > 0) { waveCountdown_ = 0; break; }
            }
        }
        return;
    }

    if (menuOpen_) {
        // build menu buttons
        auto& spot = spots_[selSpot_];
        XY c = { spot.def->x, spot.def->y - 6 };
        if (!menuIsTower_) {
            for (int i = 0; i < 4; ++i) {
                XY bp = c + XY{ 0, -66 };
                if (i == 1) bp = c + XY{ 66, 0 };
                if (i == 2) bp = c + XY{ 0, 66 };
                if (i == 3) bp = c + XY{ -66, 0 };
                if (InCircle(p, bp, 26)) {
                    BuildTower(selSpot_, i);
                    menuOpen_ = false;
                    return;
                }
            }
        }
        else {
            auto& t = *spot.tower;
            TowerStatDef const* up = nullptr;
            char const* key = nullptr;
            if (t.tier == 1) key = "level2";
            else if (t.tier == 2) key = "level3";
            if (key) up = FindTowerStat(kTowerClasses[t.type].group, key);
            if (t.tier < 3) {
                if (InCircle(p, c + XY{ 0, -66 }, 26) && up && cash_ >= up->cost) {
                    UpgradeTower(t);
                    menuOpen_ = false;
                    return;
                }
            }
            else if (t.spec == 0) {
                TowerStatDef const* s1 = FindTowerStat(kTowerClasses[t.type].group, kSpecKey[t.type][0]);
                TowerStatDef const* s2 = FindTowerStat(kTowerClasses[t.type].group, kSpecKey[t.type][1]);
                if (InCircle(p, c + XY{ 0, -66 }, 26) && s1 && cash_ >= s1->cost) {
                    UpgradeTower(t);
                    t.spec = 1;
                    menuOpen_ = false;
                    return;
                }
                if (InCircle(p, c + XY{ 0, 66 }, 26) && s2 && cash_ >= s2->cost) {
                    UpgradeTower(t);
                    t.spec = 2;
                    menuOpen_ = false;
                    return;
                }
            }
            else {
                // Specialization abilities: buy / level up in place; the menu stays open.
                TowerSpecSet const* sset = FindTowerSpecSet(t.type, t.spec);
                if (sset) {
                    for (int j = 0; j < sset->count && j < 3; ++j) {
                        if (!SpecialReady(sset->items[j].key)) continue;
                        if (InCircle(p, SpecButtonPos(c, t.type, j), 24)) {
                            BuySpecial(t, j);
                            return;
                        }
                    }
                }
            }
            if (InCircle(p, c + XY{ 66, 0 }, 26)) {
                SellTower(t);
                menuOpen_ = false;
                return;
            }
            if (t.type == 3 && InCircle(p, c + XY{ -66, 0 }, 26)) {
                // move rally point
                t.rally = p;
                for (auto& s : t.soldiers) s->rally = p + XY{ RandF(-10.f, 10.f), RandF(-6.f, 10.f) };
                menuOpen_ = false;
                return;
            }
        }
        menuOpen_ = false;
        return;
    }

    if (auto* t = TowerAt(p)) {
        for (int i = 0; i < int(spots_.size()); ++i) {
            if (spots_[i].tower.pointer == t) { selSpot_ = i; break; }
        }
        if (selSpot_ >= 0) {
            menuOpen_ = true;
            menuIsTower_ = true;
            menuAnim_ = 0.f;
            if (snd_.click) sound.Play(snd_.click, 0.4f);
        }
        return;
    }

    int si = SpotAt(p);
    if (si >= 0) {
        selSpot_ = si;
        menuOpen_ = true;
        menuIsTower_ = false;
        menuAnim_ = 0.f;
        if (snd_.click) sound.Play(snd_.click, 0.4f);
    }
}

void Game::BuildTower(int spot, int type) {
    auto& s = spots_[spot];
    auto const* st = FindTowerStat(kTowerClasses[type].group, "level1");
    int cost = st ? st->cost : kTowerClasses[type].cost;
    if (cash_ < cost) return;
    // mode upgrade restrictions (0 = locked)
    int unlock = 3;
    if (type == 0) unlock = mode_->unlockA;
    else if (type == 1) unlock = mode_->unlockM;
    else if (type == 2) unlock = mode_->unlockE;
    else unlock = mode_->unlockB;
    if (unlock <= 0) return;

    cash_ -= cost;
    buildSignActive_ = false;   // TowerHolder: Level1.buildSign.closeMe() once a tower is built
    auto t = MakeShared<Tower>();
    t->type = type;
    t->tier = 1;
    t->pos = { s.def->x, s.def->y };
    t->rally = { s.def->px ? s.def->px : s.def->x + 30.f, s.def->py ? s.def->py : s.def->y + 30.f };
    t->spot = spot;
    t->spent = cost;
    if (st) {
        t->range = float(st->range);
        t->dmgMin = st->dmgMin;
        t->dmgMax = st->dmgMax;
        t->reloadTicks = std::max(6, st->reload);
    }
    if (type == 3) {
        auto const& bs = kBarracks[0];
        int kind = 0;
        for (int i = 0; i < 3; ++i) {
            auto sd = MakeShared<Soldier>();
            sd->maxHp = sd->hp = float(bs.health);
            sd->armor = bs.armor;
            sd->dmgMin = bs.dmgMin; sd->dmgMax = bs.dmgMax;
            sd->reload = bs.reload;
            sd->regen = bs.regen; sd->regenReload = bs.regenReload;
            sd->respawnTicks = bs.respawn;
            float ang = (3.14159f * 2.f / 3.f) * i + 0.5f;
            sd->rally = t->rally + XY{ std::cos(ang) * 18.f, std::sin(ang) * 10.f };
            sd->pos = t->pos + XY{ std::cos(ang) * 12.f, std::sin(ang) * 8.f };
            sd->home = sd->rally;
            sd->kind = kind;
            t->soldiers.push_back(sd);
            soldiers_.push_back(sd);
        }
    }
    s.tower = t;
    towers_.push_back(t);

    Effect fx; fx.pos = t->pos + XY{ 0, -20 }; fx.t = 0.5f; fx.life = 0.5f; fx.kind = 5; fx.radius = 30.f;
    fx.color = { 240, 220, 180, 180 };
    effects_.push_back(fx);
    if (snd_.click) sound.Play(snd_.click, 0.5f);
}

void Game::UpgradeTower(Tower& t) {
    TowerStatDef const* st = nullptr;
    int cost = 0;
    if (t.tier < 3) {
        char const* key = t.tier == 1 ? "level2" : "level3";
        st = FindTowerStat(kTowerClasses[t.type].group, key);
        if (!st) return;
        cost = st->cost;
        if (cash_ < cost) return;
        cash_ -= cost;
        t.spent += cost;
        t.tier++;
    }
    else {
        char const* key = kSpecKey[t.type][t.spec == 0 ? 0 : 1];
        st = FindTowerStat(kTowerClasses[t.type].group, key);
        if (!st) return;
        cost = st->cost;
        if (cash_ < cost) return;
        cash_ -= cost;
        t.spent += cost;
        if (t.spec == 0) t.spec = 1;
        t.tier = 4;
    }
    if (st) {
        t.range = float(st->range);
        t.dmgMin = st->dmgMin;
        t.dmgMax = st->dmgMax;
        t.reloadTicks = std::max(6, st->reload);
    }
    if (t.type == 3) {
        int idx = t.tier >= 4 ? (t.spec == 1 ? 3 : 4) : (t.tier - 1);
        auto const& bs = kBarracks[std::clamp(idx, 0, 4)];
        for (auto& sp : t.soldiers) {
            sp->maxHp = float(bs.health);
            sp->hp = sp->maxHp;
            sp->armor = bs.armor;
            sp->dmgMin = bs.dmgMin;
            sp->dmgMax = bs.dmgMax;
            sp->regen = bs.regen; sp->regenReload = bs.regenReload;
            sp->respawnTicks = bs.respawn;
            sp->kind = t.tier >= 4 ? (t.spec == 1 ? 2 : 3) : (t.tier - 1);
        }
    }
    if (snd_.click) sound.Play(snd_.click, 0.5f);
}

void Game::TraceEvent(char const* fmt, ...) {
    if (tracePath_.empty()) return;
    FILE* f = nullptr;
    if (fopen_s(&f, tracePath_.c_str(), "a") != 0 || !f) return;
    fprintf(f, "[%.2f] ", levelTime_);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

void Game::SpawnHero() {
    auto sd = MakeShared<Soldier>();
    int li = std::clamp(levelIndex_, 0, 18);
    // Dev flag --hero-level N starts Gerald at level N (same stats / skill unlocks as leveling up normally).
    heroLevel_ = std::clamp(devHeroLevel_, 1, 10);
    int lv = heroLevel_ - 1;
    sd->kind = 6;
    sd->pos = kHeroSpawn[li];
    sd->home = sd->rally = kHeroSpawn[li];
    sd->maxHp = sd->hp = float(kHeroGeneral.health[lv]);
    sd->armor = kHeroGeneral.armor[lv];
    sd->dmgMin = kHeroGeneral.minDmg[lv];
    sd->dmgMax = kHeroGeneral.maxDmg[lv];
    sd->reload = kHeroGeneral.reload;
    sd->range = float(kHeroGeneral.range);
    sd->regen = kHeroGeneral.regen[lv];
    sd->regenReload = kHeroGeneral.regenReload;
    sd->respawnTicks = kHeroGeneral.respawn;
    sd->life = -1.f;
    hero_ = sd;
    heroXp_ = 0;
    heroCourageLevel_ = heroLevel_ >= 8 ? 3 : heroLevel_ >= 5 ? 2 : heroLevel_ >= 2 ? 1 : 0;
    heroBlockLevel_ = heroLevel_ >= 10 ? 3 : heroLevel_ >= 7 ? 2 : heroLevel_ >= 4 ? 1 : 0;
    heroCourageReload_ = 0;
    heroCourageCharge_ = 0;
    heroBlockCharge_ = 0;
    heroBlockDmg_ = 0;
    soldiers_.push_back(sd);
    TraceEvent("hero spawn Gerald lvl=%d at=(%.0f,%.0f) hp=%.0f armor=%d dmg=%d..%d range=%.0f courageLv=%d blockLv=%d", heroLevel_, sd->pos.x, sd->pos.y, sd->maxHp, sd->armor, sd->dmgMin, sd->dmgMax, sd->range, heroCourageLevel_, heroBlockLevel_);
}

// SoldierHero.changeRallyPoint: the hero walks to the new point; dead/respawning heroes keep it for the next respawn.
void Game::ChangeHeroRally(XY p) {
    if (!hero_ || hero_->removed) return;
    hero_->rally = p;
    hero_->home = p;
    if (hero_->target) {
        if (hero_->target->blocker == hero_.pointer) hero_->target->blocker = nullptr;
        hero_->target = nullptr;
    }
    hero_->atkTimer = 0;
    Effect fx; fx.pos = p; fx.t = 0.4f; fx.life = 0.4f; fx.kind = 4; fx.radius = 22.f;
    fx.color = { 255, 230, 140, 230 };
    effects_.push_back(fx);
    heroSelected_ = false;
    TraceEvent("hero move to=(%.0f,%.0f)", p.x, p.y);
}

// SoldierHero.§_-SB§ + SoldierHeroGerald.levelUpWithAnimation: add XP, level up while xp >= masterXp[level]
// (stops at level 10 like the original), re-apply heroGeneral arrays and play the 26-tick "lvlUp" clip.
void Game::HeroAddXp(int xp) {
    if (!hero_ || hero_->removed || xp <= 0) return;
    heroXp_ += xp;
    while (heroLevel_ < 10 && heroXp_ >= kHeroMasterXp[heroLevel_]) {
        ++heroLevel_;
        auto& s = *hero_;
        int i = heroLevel_ - 1;
        s.maxHp = s.hp = float(kHeroGeneral.health[i]);
        s.regen = kHeroGeneral.regen[i];
        s.armor = kHeroGeneral.armor[i];
        s.dmgMin = kHeroGeneral.minDmg[i];
        s.dmgMax = kHeroGeneral.maxDmg[i];
        // upgradeCourage(): level 2/5/8 -> 1/2/3 ; upgradeBlockCounterAttack(): level 4/7/10 -> 1/2/3
        if (heroLevel_ == 2) heroCourageLevel_ = 1;
        if (heroLevel_ == 5) heroCourageLevel_ = 2;
        if (heroLevel_ == 8) heroCourageLevel_ = 3;
        if (heroLevel_ == 4) heroBlockLevel_ = 1;
        if (heroLevel_ == 7) heroBlockLevel_ = 2;
        if (heroLevel_ == 10) heroBlockLevel_ = 3;
        s.lvlAnim = 26;   // "lvlUp" frames 30..55
        Effect fx; fx.pos = s.pos + XY{ 0, -22 }; fx.t = 0.6f; fx.life = 0.6f; fx.kind = 4; fx.radius = 30.f;
        fx.color = { 255, 230, 120, 240 };
        effects_.push_back(fx);
        TraceEvent("hero level up lvl=%d xp=%d hp=%.0f regen=%d armor=%d dmg=%d..%d", heroLevel_, heroXp_, s.maxHp, s.regen, s.armor, s.dmgMin, s.dmgMax);
    }
}

void Game::BuySpecial(Tower& t, int slot) {
    // TowerXxx.upgradeTower("special_*"): first level costs cost1, further levels costNext;
    // the tower menu stays open (quickMenu closeOnExcec == false for specials).
    TowerSpecSet const* sset = FindTowerSpecSet(t.type, t.spec);
    if (!sset || slot < 0 || slot >= sset->count || slot >= 3) return;
    TowerSpecialDef const& d = sset->items[slot];
    if (!SpecialReady(d.key)) return;
    int lv = t.specLv_[slot];
    if (lv >= d.maxLevel) return;
    int cost = lv == 0 ? d.cost1 : d.costNext;
    if (cash_ < cost) return;
    cash_ -= cost;
    t.spent += cost;
    t.specLv_[slot] = lv + 1;
    int nl = lv + 1;
    if (std::strcmp(d.key, "dual") == 0) {
        // Barbarian dual weapons: +dualWeaponsIncrementDamage (10) per level to every soldier (SoldierBarbarian.upgradeDualWeapons).
        for (auto& sp : t.soldiers) { sp->dmgMin += d.p[0]; sp->dmgMax += d.p[0]; }
    } else if (std::strcmp(d.key, "shield") == 0) {
        // Shield of Valor: armor += shieldArmor (15) to every soldier (SoldierPaladin.upgradeShiledOfValor).
        for (auto& sp : t.soldiers) sp->armor += d.p[0];
    } else if (std::strcmp(d.key, "throwing") == 0) {
        if (lv == 0) for (auto& sp : t.soldiers) sp->spCd = d.cd;
    } else if (std::strcmp(d.key, "deathray") == 0) {
        t.specCd_[slot] = d.cd - d.p[0] * nl;             // deathRayCoolDown - deathRayLessCoolDown * level
    } else if (std::strcmp(d.key, "polymorph") == 0) {
        t.specCd_[slot] = d.cd - d.p[1] * nl;             // polymorphCoolDown - polymorphLessCoolDown * level
    } else if (std::strcmp(d.key, "teleport") == 0 || std::strcmp(d.key, "cluster") == 0 ||
               std::strcmp(d.key, "missile") == 0 || std::strcmp(d.key, "healing") == 0 || std::strcmp(d.key, "nets") == 0) {
        if (t.specCd_[slot] <= 0) t.specCd_[slot] = d.cd;
    } else if (std::strcmp(d.key, "elemental") == 0) {
        // TowerMageSorcerer.spawnElemental / SoldierElemental.upgrade: one earth elemental per tower.
        // health = 500 + 100*level, armor = 30 + 10*level, damage = 40+10*level .. 80+10*level,
        // reload 60, regen 20 per 30 ticks, respawn 240 ticks, area attack 70x49 up to 4 ground enemies.
        Soldier* el = nullptr;
        for (auto& sp : t.soldiers) if (sp->kind == 5) el = sp.pointer;
        if (!el) {
            auto sd = MakeShared<Soldier>();
            sd->kind = 5;
            sd->pos = t.rally;
            sd->home = sd->rally = t.rally;
            sd->reload = 60;
            sd->regen = 20; sd->regenReload = 30;
            sd->respawnTicks = 240;   // elementalRespawnTime
            sd->life = -1.f;
            t.soldiers.push_back(sd);
            soldiers_.push_back(sd);
            el = sd.pointer;
        }
        el->maxHp = el->hp = float(500 + 100 * nl);
        el->armor = 30 + 10 * nl;
        el->dmgMin = 40 + 10 * nl;
        el->dmgMax = 80 + 10 * nl;
        el->dead = false; el->respawnT = 0.f;
    }
    TraceEvent("buy %s lv=%d cost=%d cash=%d tower=(%.0f,%.0f)", d.key, lv + 1, cost, cash_, t.pos.x, t.pos.y);
    if (snd_.click) sound.Play(snd_.click, 0.5f);
}

void Game::SellTower(Tower& t) {
    int refund = int(t.spent * 0.6f);
    cash_ += refund;
    Popup p; p.pos = t.pos + XY{ 0, -30 }; p.text = "+" + std::to_string(refund); p.t = 0.9f; p.color = { 255, 210, 90, 255 };
    popups_.push_back(p);
    for (auto& sp : t.soldiers) {
        sp->removed = true;
        for (auto& e : enemies_) if (e->blocker == sp.pointer) e->blocker = nullptr;
    }
    if (t.spot >= 0 && t.spot < int(spots_.size())) spots_[t.spot].tower.Reset();
    for (size_t i = 0; i < towers_.size(); ++i) {
        if (towers_[i].pointer == &t) { towers_.erase(towers_.begin() + i); break; }
    }
    if (snd_.click) sound.Play(snd_.click, 0.5f);
}

void Game::AddCash(int amount, XY at) {
    if (amount <= 0) return;
    cash_ += amount;
    Popup p; p.pos = at; p.text = "+" + std::to_string(amount); p.t = 1.f; p.color = { 255, 220, 110, 255 };
    popups_.push_back(p);
}

void Game::FireBall(XY p) {
    Effect fx; fx.pos = p; fx.t = 0.5f; fx.life = 0.5f; fx.kind = 1; fx.radius = 78.f;
    fx.color = { 255, 150, 60, 255 };
    effects_.push_back(fx);
    if (snd_.explode) sound.Play(snd_.explode, 0.8f);
    for (auto& ep : enemies_) {
        if (ep->dead) continue;
        if (Len(ep->pos - p) < 78.f) {
            DamageEnemy(*ep, RandInt(40, 70), true);
            ep->burnT = 2.f;
            ep->burnDps = 20.f;
        }
    }
}

void Game::Reinforce(XY p) {
    for (int i = 0; i < 2; ++i) {
        auto sd = MakeShared<Soldier>();
        auto const& bs = kBarracks[1];
        sd->maxHp = sd->hp = float(bs.health);
        sd->armor = bs.armor;
        sd->dmgMin = bs.dmgMin; sd->dmgMax = bs.dmgMax;
        sd->reload = bs.reload;
        sd->regen = bs.regen; sd->regenReload = bs.regenReload;
        sd->respawnTicks = bs.respawn;
        sd->kind = 4;
        sd->pos = p + XY{ float(i * 16 - 8), float(i * 6) };
        sd->home = sd->rally = sd->pos;
        sd->life = 20.f;
        soldiers_.push_back(sd);
    }
    Effect fx; fx.pos = p; fx.t = 0.5f; fx.life = 0.5f; fx.kind = 4; fx.radius = 40.f;
    fx.color = { 150, 200, 255, 200 };
    effects_.push_back(fx);
}

void Game::Lightning(XY p) {
    int hits = 0;
    std::vector<Enemy*> sorted;
    for (auto& ep : enemies_) if (!ep->dead) sorted.push_back(ep.pointer);
    std::sort(sorted.begin(), sorted.end(), [&](Enemy* a, Enemy* b) {
        return Len(a->pos - p) < Len(b->pos - p);
    });
    for (auto* e : sorted) {
        if (hits >= 3) break;
        if (Len(e->pos - p) > 150.f) break;
        Effect fx; fx.pos = e->pos; fx.t = 0.3f; fx.life = 0.3f; fx.kind = 4; fx.radius = 40.f;
        fx.color = { 180, 200, 255, 255 };
        effects_.push_back(fx);
        DamageEnemy(*e, RandInt(60, 100), true);
        ++hits;
    }
    Effect fx; fx.pos = p; fx.t = 0.4f; fx.life = 0.4f; fx.kind = 1; fx.radius = 40.f;
    fx.color = { 200, 220, 255, 255 };
    effects_.push_back(fx);
}

// ---------------------------------------------------------------------------
// menu input

// Flag positions come from Map.as:698 (`§_-Bg§`), in the same 0-based order as
// kLevels.  Widget placements are the Stage coordinates from Map.as (`§_-El§`)
// with the offsets measured against a live capture (tools/locate_map_widgets.py).
static XY const kMapFlagPos[19] = {
    {104,482},{87,422},{144,398},{206,373},{152,290},{141,186},{278,123},{359,118},{437,151},
    {530,206},{526,301},{557,393},{222,85},{323,316},{613,176},{201,191},{260,205},{383,282},{424,246}
};

static constexpr int kMaxStars = 62;      // game.maxStars in the SWF
static constexpr float kPanelX0 = 76.f, kPanelY0 = 118.f;
static constexpr float kPanelX1 = 628.f, kPanelY1 = 474.f;   // 551x356 plate

// A level flag is 84x115 drawn bottom-centred on its Map.as point, so the clickable
// area is that rectangle (not a small circle around the pole tip).
static bool FlagHit(XY q, XY f) {
    return q.x > f.x - 42.f && q.x < f.x + 42.f && q.y > f.y - 116.f && q.y < f.y + 6.f;
}

void Game::HandleMenuClick(XY p) {
    // levels
    for (int i = 0; i < 19; ++i) {
        if (!LevelUnlocked(i)) continue;
        XY f = kMapFlagPos[i];
        if (FlagHit(p, f)) {
            if (menuLevel_ != i) menuMode_ = 0;
            menuLevel_ = i;
            panelOpen_ = true;
            panelT_ = 0.f;
            if (snd_.click) sound.Play(snd_.click, 0.4f);
            return;
        }
    }
    if (panelOpen_) {
        // close
        if (InCircle(p, { kPanelX0 + 518.f, kPanelY0 + 28.f }, 16.f)) {
            panelOpen_ = false;
            return;
        }
        // game mode row
        auto const* lv = kLevels[menuLevel_];
        for (int m = 0; m < 3; ++m) {
            XY c = { kPanelX0 + 75.f + m * 58.f, kPanelY0 + 320.f };
            if (InCircle(p, c, 22.f) && m < lv->nmodes) {
                menuMode_ = m;
                if (snd_.click) sound.Play(snd_.click, 0.4f);
                return;
            }
        }
        // to battle
        if (InCircle(p, { kPanelX0 + 469.f, kPanelY0 + 314.f }, 42.f)) {
            StartLevel(menuLevel_, menuMode_);
            panelOpen_ = false;
            return;
        }
        return;
    }
    // bottom bar: only MENU is wired (closes the map), the rest need their own screens
    if (InCircle(p, { 82, 548 }, 26.f)) { running = false; return; }
}

// ---------------------------------------------------------------------------
// drawing

void Game::DrawTerrain() {
    if (levelIndex_ < 19 && terrain_[levelIndex_]) {
        Frame f(terrain_[levelIndex_], 0, 0, 700, 600, { 0.f, 0.f });
        Quad().DrawFrame(f, ToScreen({ 0, 0 }), { uiScale_, uiScale_ });
    }
    else {
        Quad().DrawRoundRect(ToScreen({ 350, 300 }), XY{ 700, 600 } * uiScale_, 0.f, { 40, 52, 40, 255 });
    }
    DrawBackgroundElements();
}

// Scenery seeded by `LevelN.as`: addBackground(new C(new Point(x,y))).  The atlas tables and
// every placement (66 across 19 levels) come from tools/build_background_elements.py, which
// reads the coordinates straight out of the decompiled scripts and the art out of the SWF.
void Game::DrawBackgroundElements() {
    int lv = levelIndex_ + 1;
    for (auto const& p : kBgPlacements) {
        if (p.level != lv) continue;
        auto it = atlases_.find(p.sprite);
        if (it == atlases_.end() || it->second.count <= 0) continue;

        auto& a = it->second;
        int const cnt = a.count;
        // Per-class timing, straight from the AS3 classes:
        //  * BackgroundElementSheep: gotoAndStop("idle") and, every `§_-BU§`=130 frames of a
        //    random counter, gotoAndPlay("eating") for `§_-S6§`=26 frames -> the 27-frame
        //    timeline is 1 idle pose + 26 eating frames, so the flock stands still most of
        //    the time instead of wiggling.
        //  * mills / birds / plants / fish are plain loops playing at 30 fps.
        unsigned h = unsigned(int(std::abs(p.x) * 131.f + std::abs(p.y) * 197.f));
        int frame = 0;
        if (cnt >= 27 && std::strncmp(p.sprite, "BgSheep", 7) == 0) {
            int const idle = 130, eat = 26, cycle = idle + eat;
            int ph = (int(levelTime_ * 30.f) + int(h % unsigned(cycle))) % cycle;
            frame = ph < idle ? 0 : 1 + (ph - idle) % eat;
        }
        else if (cnt > 1) {
            // stable per-element phase so a field does not pulse in lockstep
            float phase = float(h % unsigned(cnt));
            frame = int(std::fmod(levelTime_ * 30.f + phase, float(cnt)));
        }
        Frame f(a.tex, (frame % a.cols) * a.cellW, (frame / a.cols) * a.cellH,
            a.cellW, a.cellH, { 0.f, 0.f });
        Quad().DrawFrame(f, ToScreen({ p.x, p.y }), { uiScale_, uiScale_ });
    }
}

void Game::DrawTower(Tower const& t) {
    char const* art = nullptr;
    if (t.tier >= 4 && t.spec > 0) art = kSpecArt[t.type][t.spec - 1];
    else art = kTowerArt[t.type][std::clamp(t.tier, 1, 3) - 1];
    auto it = atlases_.find(art);
    if (it != atlases_.end()) {
        int frame = 0;
        if (t.type == 1 && it->second.count > 1) frame = int(t.animT * 8.f) % it->second.count;
        if (t.type == 2 && it->second.count > 1) frame = int(t.animT * 6.f) % it->second.count;
        if (t.type == 3 && it->second.count > 1) frame = 0;
        DrawSprite(it->second, frame, t.pos, 1.f, 0.f,
            t.flash > 0.f ? 1.f + t.flash * 0.25f : 1.f);
    }
    // range indicator when menu open
    if (menuOpen_ && selSpot_ >= 0 && spots_[selSpot_].tower.pointer == &t) {
        auto& q = Quad();
        XY c = { t.pos.x, t.pos.y - 10 };
        q.DrawRing(ToScreen(c), t.range * uiScale_, 0.985f, { 255, 240, 180, 90 }, 1.5f);
    }
}

void Game::DrawEnemy(Enemy const& e) {
    std::string art = e.type;
    auto it = atlases_.find(art);
    if (it == atlases_.end()) {
        // fallbacks for classes without dedicated atlases
        if (art.find("Orc") != std::string::npos) it = atlases_.find("EnemyFatOrc");
        else if (art.find("Wolf") != std::string::npos) it = atlases_.find("EnemyWolf");
        else if (art.find("Spider") != std::string::npos) it = atlases_.find("EnemySpider");
        else it = atlases_.find("EnemyGoblin");
    }
    if (it == atlases_.end()) return;
    XY p = { std::round(e.pos.x), std::round(e.pos.y) };
    float cm = (!e.dead && e.hitFlash > 0.f) ? 1.9f : 1.f;
    RGBA8 tint = { 255, 255, 255, 255 };
    if (!e.dead && e.slowT > 0.f) tint = { 170, 210, 255, 255 };
    if (!e.dead && e.burnT > 0.f) tint = { 255, 200, 160, 255 };
    if (!e.dead && e.poisonT > 0.f) tint = { 180, 235, 140, 255 };   // DebuffPoison overlay stand-in

    // Playhead/flip are advanced in UpdateEnemies (30 Hz ticks); Draw() only submits cached frame.
    // Snap cell top-left to integer pixels: odd cell widths with anchorX=0.5 otherwise land on
    // half pixels and get bilinear-blurred by linear sampling.
    auto const& a = it->second;
    int frame = std::clamp(e.frame_, 0, std::max(0, a.count - 1));
    int cx = frame % a.cols;
    int cy = frame / a.cols;
    int tlX = int(std::floor(p.x - a.anchorX * a.cellW + 0.5f));
    int tlY = int(std::floor(p.y - a.anchorY * a.cellH + 0.5f));
    if (e.scaleX_ < 0.f) {
        Frame fr(a.tex, cx * a.cellW, cy * a.cellH, a.cellW, a.cellH, { 1.f, 0.f });
        Quad().DrawFrame(fr, ToScreen({ float(tlX + a.cellW), float(tlY) }), { -uiScale_, uiScale_ }, 0.f, cm, tint);
    } else {
        Frame fr(a.tex, cx * a.cellW, cy * a.cellH, a.cellW, a.cellH, { 0.f, 0.f });
        Quad().DrawFrame(fr, ToScreen({ float(tlX), float(tlY) }), { uiScale_, uiScale_ }, 0.f, cm, tint);
    }

    // Status overlays (the original enemy clips effect_*/debuff_* stripped from the body atlases).
    // Draw() only submits cached positions/frames; all timers run in UpdateEnemies.
    if (!e.dead) {
        float sizeK = float(std::clamp(e.st.size, 0, 2));
        XY center = p + XY{ 0, -(18.f + 10.f * sizeK) };
        int lf = static_cast<int>(levelTime_ * 30.f);
        if (e.poisonT > 0.f) {
            auto fx = atlases_.find("FxPoison");
            if (fx != atlases_.end()) {
                int n = fx->second.count;
                int f = n > 2 ? 1 + ((lf + e.uid * 3) % (n - 1)) : 0;
                DrawSprite(fx->second, f, center, 1.f, 0.f, 1.f);
            }
        }
        if (e.burnT > 0.f) {
            auto fx = atlases_.find("FxBurn");
            if (fx != atlases_.end()) {
                int n = fx->second.count;
                int f = n > 2 ? 1 + ((lf + e.uid * 5) % (n - 1)) : 0;
                DrawSprite(fx->second, f, p + XY{ 0, -(12.f + 9.f * sizeK) }, 1.f, 0.f, 1.f);
            }
        }
        if (e.slowT > 0.f) {
            auto fx = atlases_.find("FxNet");
            if (fx != atlases_.end()) {
                int f = fx->second.count > 1 ? 1 : 0;   // frame 0 = "off", frame 1 = "on"
                DrawSprite(fx->second, f, center, 1.f, 0.f, 1.f);
            }
        }
        if (e.fxFrames > 0 && (e.fxKind == 1 || e.fxKind == 2)) {
            auto fx = atlases_.find(e.fxKind == 1 ? "FxTeslaHit" : "FxHolyStrike");
            if (fx != atlases_.end()) {
                int n = fx->second.count;
                int total = e.fxKind == 1 ? 14 : 11;
                int f = std::clamp(1 + (total - e.fxFrames), 0, n - 1);
                DrawSprite(fx->second, f, center, 1.f, 0.f, 1.f);
            }
        }
    }

    if (!e.dead && e.hp < e.maxHp - 0.01f) {
        float w = 26.f * (1.f + 0.25f * std::min(e.st.size, 2));
        DrawBar(p + XY{ 0, -float(it->second.cellH) - 6.f }, { w, 3.5f }, e.hp / e.maxHp,
            { 120, 220, 90, 255 }, { 20, 20, 20, 200 });
    }
}

void Game::DrawSoldier(Soldier const& s) {
    auto it = atlases_.find(SoldierArt(s.kind));
    if (it == atlases_.end()) it = atlases_.find("SoldierMilitia");
    if (it == atlases_.end()) return;
    if (s.kind == 6) {
        // SoldierHeroGerald labels: idle 0, running 1..4, fighting 6..15, dead 153..160.
        int hf = 0;
        if (s.dead) hf = 153 + std::min(7, int(s.deadT * 10.f));
        else if (s.lvlAnim > 0) hf = 30 + std::clamp(26 - s.lvlAnim, 0, 25);   // lvlUp frames 30..55
        else if (heroBlockCharge_ > 0 && hero_ && hero_.pointer == &s) hf = 76 + std::clamp(heroBlockCharge_ - 1, 0, 22);   // block 76..98
        else if (heroCourageCharge_ > 0 && hero_ && hero_.pointer == &s) hf = 100 + std::clamp(heroCourageCharge_ - 1, 0, 51);   // courage 100..151
        else if (s.target) hf = 6 + (int(s.animT * 18.f) % 10);
        else if (Len(s.pos - s.rally) > 4.f) hf = 1 + (int(s.animT * 10.f) % 4);
        if (!s.dead && s.hp < s.maxHp - 0.5f) {
            DrawBar(s.pos + XY{ 0, -86.f }, { 34, 4.f }, s.hp / s.maxHp, { 110, 220, 90, 255 }, { 20, 20, 20, 190 });
        }
        if (it->second.count > 0) {
            hf = std::clamp(hf, 0, it->second.count - 1);
            DrawSprite(it->second, hf, s.pos, 1.f, 0.f, 1.f);
        }
        if (heroSelected_ && !s.dead && hero_.pointer == &s) {
            Quad().DrawRing(ToScreen(s.pos + XY{ 0, -8.f }), 22.f * uiScale_, 0.9f, { 255, 240, 150, 220 }, 2.f);
        }
        return;
    }
    int frame = 0;
    if (s.dead) {
        frame = 44 + std::min(20, int(s.deadT * 20.f));
    }
    else if (s.target) {
        frame = 6 + (int(s.animT * 18.f) % 18);
    }
    else if (Len(s.pos - s.rally) > 4.f) {
        frame = 1 + (int(s.animT * 10.f) % 4);
    }
    if (s.hp < s.maxHp - 0.5f) {
        DrawBar(s.pos + XY{ 0, -44.f }, { 22, 3.f }, s.hp / s.maxHp, { 110, 220, 90, 255 }, { 20, 20, 20, 180 });
    }
    float scale = 0.9f;
    if (it->second.count > 0) {
        frame = std::clamp(frame, 0, it->second.count - 1);
        DrawSprite(it->second, frame, s.pos, scale, 0.f, 1.f);
    }
    if (s.courageT > 0 && !s.dead) {
        // DebuffSoldierCourage aura stand-in (golden glow under the buffed soldier).
        Quad().DrawGlow(ToScreen(s.pos + XY{ 0, -12.f }), 20.f * uiScale_, { 255, 220, 110, 120 }, 1.6f);
    }
}

void Game::DrawHud() {
    auto& q = Quad();
    if (paused_) {
        q.DrawRoundRect(ToScreen({ 350, 300 }), XY{ 700, 600 } * uiScale_, 0.f, { 0, 0, 0, 120 });
        DrawText("PAUSED", { 350, 260 }, 30, { 245, 235, 205, 255 }, { 0.5f, 0.5f });
        DrawText("SPACE / || TO RESUME", { 350, 310 }, 10, { 220, 210, 185, 220 }, { 0.5f, 0.5f });
    }
    // The HUD plaque is the real library symbol (DefineSprite 10162 "Hud"): metal frame,
    // wooden plate, heart/coin/skull icons. Its baked placeholder numbers were cleared
    // offline, so the live values are drawn on top at the original text-field spots.
    auto hud = atlases_.find("Hud");
    if (hud != atlases_.end()) {
        DrawSprite(hud->second, 0, { 88, 37 }, 1.f, 0.f, 1.f);
    }

    // Text geometry straight from the SWF: inside "Hud" the three dynamic fields are placed at
    //   lives 10158 @ (-4.45, 8.15) scale 0.6776428, bounds.Xmin 1291tw (64.55), font 16 "Soho Gothic Pro"
    //   cash  10156 @ ( 50.10, 8.00) same scale,               font 16, tracking 0.5
    //   waves 10157 @ (  6.75,31.70) same scale,               font 15 "Soho Gothic Pro Medium", tracking 1
    // Pen x = field x + 64.55 * 0.6776428; cap line measured on the real stage frame.
    static float const kFieldX = 64.55f * 0.6776428f;
    FontDef const* fNum = nullptr;
    FontDef const* fWave = nullptr;
    for (auto const& f : kFonts) {
        if (std::strcmp(f.atlas, "FontSGP11") == 0) fNum = &f;
        if (std::strcmp(f.atlas, "FontSGPM10") == 0) fWave = &f;
    }
    RGBA8 const kNumColor{ 243, 236, 207, 255 };
    RGBA8 const kWaveColor{ 200, 186, 157, 255 };

    char buf[64];
    if (fNum) {
        // pen.x is the measured ink left of the first glyph on the real stage frame
        // (field x + bounds.Xmin put it ~13px short of the reference, see COMPARE.md 13).
        std::snprintf(buf, sizeof(buf), "%d", lives_);
        DrawFontText(buf, { 52.f, 23.f - fNum->inkTop }, *fNum, kNumColor, -1.0f);

        std::snprintf(buf, sizeof(buf), "%d", cash_);
        DrawFontText(buf, { 106.f, 23.f - fNum->inkTop }, *fNum, kNumColor, -1.0f);
    }

    // wave
    int total = mode_ ? mode_->nwaves : 0;
    int cur = std::min(waveIndex_, total);
    if (fWave) {
        std::snprintf(buf, sizeof(buf), "WAVE  %d/%d", preBattle_ ? 0 : (cur == 0 ? 1 : cur), total);
        DrawFontText(buf, { 63.2f, 46.f - fWave->inkTop }, *fWave, kWaveColor, 0.25f);
    }

    // Top-right buttons: encyclopedia book / pause / options, straight from the SWF.
    // Centres measured on the real stage frame (35x31 ink each, 45px apart, centre row y=27.5).
    struct TB { char const* art; XY pos; };
    TB tbs[3] = {
        { "ButtonEncyclopedia", { 579.5f, 27.5f } },
        { "ButPause", { 624.5f, 27.5f } },
        { "ButOptions", { 669.5f, 27.5f } },
    };
    for (auto const& tb : tbs) {
        auto it = atlases_.find(tb.art);
        if (it == atlases_.end()) continue;
        bool hover = Len(mouse_ - tb.pos) < 19.f;
        DrawSprite(it->second, hover ? 1 : 0, tb.pos, 1.f, 0.f, 1.f);
    }

    if (preBattle_ && tutPage_ < 0) {
        // "START BATTLE!" is the library symbol FirstWaveSign (10154): Level.as builds it at
        // Point(652,543) and leaves it invisible for its first 12 frames. The exported cell sits
        // 91,50 up-left of that anchor (measured on the real stage frame).
        auto fw = atlases_.find("FirstWaveSign");
        int lf = static_cast<int>(levelTime_ * 30.f);
        if (fw != atlases_.end() && lf >= 12) {
            DrawSprite(fw->second, lf % 9, { 561.f, 493.f }, 1.f, 0.f, 1.f);
        }
    }
    // Level 1 tutorial hint, SignBuildHere (389) at Point(253,280); cell top-left = 180,230.
    // Spawned by TutorialIntro.destroyThis() (stays into battle until the first tower is built).
    if (buildSignActive_ && levelIndex_ == 0) {
        int lf = static_cast<int>(levelTime_ * 30.f);
        auto bh = atlases_.find("SignBuildHere");
        if (bh != atlases_.end()) {
            DrawSprite(bh->second, lf % 9, { 180.f, 230.f }, 1.f, 0.f, 1.f);
        }
    }

    // Wave button: the WaveFlag_ico skull medallion (art points right, so -90 deg) with the
    // orange countdown arc on its rim. Ref frame 08: ring outer 32px, medallion centre 326,43.
    bool canCall = !preBattle_ && !allWavesStarted_ && waveIndex_ < total;
    {
        XY c{ 326.f, 37.f };
        auto flagIt = atlases_.find(canCall ? "WaveFlagReady" : "WaveFlag");
        if (flagIt != atlases_.end()) {
            auto med = atlases_.find("WaveMedallion");
            if (canCall && med != atlases_.end())
                DrawSprite(med->second, 0, XY{ 326.f, 37.f }, 1.f, 0.f, 1.f);
            else
                DrawSprite(flagIt->second, 0, c, 1.12f, -1.5707963f, 0.85f);
        }
        float prog = 1.f;
        if (canCall && waveIndex_ < mode_->nwaves) {
            int interval = mode_->waves[waveIndex_].interval;
            if (interval > 0) prog = 1.f - std::clamp(waveCountdown_ / float(interval), 0.f, 1.f);
        }
    }

    // NotificationSecondLevel card at (23, 5 + 65*count) with the SignNewNotification(378)
    // "CLICK HERE!" bubble at Point(85,100); both stay until the player closes them.
    if (notifActive_) {
        float s = 1.f;
        if (notifStatus_ == 0 && notifOpenTick_ < 11) {
            // 7377 "open" frames 0..10 child 7376 scale factors (SWF matrices).
            static float const kOpenScale[11] = { 0.8f, 0.9f, 1.f, 1.1f, 1.125f, 1.15f, 1.0667f, 0.9833f, 0.9f, 0.95f, 1.f };
            s = kOpenScale[std::clamp(notifOpenTick_, 0, 10)];
        } else if (notifStatus_ == 2) {
            // 7377 "close" frames 14..21 child 7376 scale factors (8th frame index 21 has no 7376 child -> 0).
            static float const kCloseScale[8] = { 1.f, 1.05f, 1.1f, 1.025f, 0.95f, 0.875f, 0.8f, 0.f };
            s = kCloseScale[std::clamp(notifCloseTick_, 0, 7)];
        }
        if (s > 0.01f) {
            bool useOver = (notifStatus_ == 0 && notifHover_ && notifOpenTick_ >= 11);
            auto card = atlases_.find(useOver ? "NotificationCardOverBaked" : "NotificationCardBaked");
            if (card != atlases_.end()) {
                if (s == 1.f) {
                    DrawSprite(card->second, 0, { -7.f, 51.f }, 1.f, 0.f, 1.f);
                } else {
                    // Scale around measured stage badge pivot (51.5, 97).
                    XY tl = { 51.5f + (-7.f - 51.5f) * s, 97.f + (51.f - 97.f) * s };
                    DrawSprite(card->second, 0, tl, s, 0.f, 1.f);
                }
            }
        }
    }
    if (notifBubble_) {
        auto sign = atlases_.find("SignNewNotification");
        if (sign != atlases_.end()) {
            int lf = static_cast<int>(levelTime_ * 30.f);
            DrawSprite(sign->second, lf % 9, { 80.f, 79.f }, 1.f, 0.f, 1.f);
        }
    }

    // SignCallNextWave (386): Level1.as spawns it at Point(345,41) once indexWaves == 1;
    // the exported 218x56 cell sits 1,21 up-left of that anchor (matte on ref frame 08).
    if (canCall) {
        auto nw = atlases_.find("SignCallNextWave");
        if (nw != atlases_.end()) {
            int lf = static_cast<int>(levelTime_ * 30.f);
            DrawSprite(nw->second, lf % 9, { 344.f, 20.f }, 1.f, 0.f, 1.f);
        }
    }

    DrawHeroPortrait();
}

// Hero portrait HUD (§_-2n§, symbol 10189 -> HeroPortrait atlas, frame 0 = portrait "0001" Gerald).
// Drawn at its authored stage position (35,60); bars and level number are dynamic children in the original.
void Game::DrawHeroPortrait() {
    if (!hero_ || hero_->removed) return;
    auto it = atlases_.find("HeroPortrait");
    if (it == atlases_.end()) return;
    XY tl{ 35.f, 60.f };
    DrawSprite(it->second, 0, tl, 1.f, 0.f, 1.f);
    auto& q = Quad();
    auto fill = [&](float x, float y, float w, float h, RGBA8 c) {
        if (w <= 0.f) return;
        q.DrawRoundRect(ToScreen({ tl.x + x + w * 0.5f, tl.y + y + h * 0.5f }), XY{ w, h } * uiScale_, 0.f, c);
    };
    // health bar: portrait local rows 49..51, x 2..50 (updateHealth: healthbar.scaleX = health / initHealth)
    fill(2.f, 49.f, 48.f, 3.f, { 30, 24, 19, 240 });
    float hr = std::clamp(hero_->hp / std::max(1.f, hero_->maxHp), 0.f, 1.f);
    fill(2.f, 49.f, 48.f * hr, 3.f, { 118, 232, 40, 255 });
    // xp bar: rows 54..56 (updateXp: fraction between masterXp[level-1] and masterXp[level]; full at level 10)
    fill(2.f, 54.f, 48.f, 3.f, { 30, 24, 19, 240 });
    float xr = 1.f;
    if (heroLevel_ < 10) {
        int cur = kHeroMasterXp[heroLevel_ - 1], nxt = kHeroMasterXp[heroLevel_];
        xr = std::clamp(float(heroXp_ - cur) / float(std::max(1, nxt - cur)), 0.f, 1.f);
    }
    fill(2.f, 54.f, 48.f * xr, 3.f, { 238, 236, 226, 255 });
    // level number (TextField §_-2N§): mask the baked "1" and draw the live level
    fill(39.f, 34.f, 12.f, 12.f, { 42, 30, 26, 255 });
    char lbuf[8];
    std::snprintf(lbuf, sizeof(lbuf), "%d", heroLevel_);
    FontDef const* f = nullptr;
    for (auto const& ff : kFonts) {
        if (std::strcmp(ff.atlas, "FontSGPM10") == 0) f = &ff;
    }
    if (f) DrawFontText(lbuf, { tl.x + 40.f, tl.y + 34.f - f->inkTop + 1.f }, *f, { 245, 240, 230, 255 }, 0.f);
    // selected / hover frame states (portrait.selected & rollOver GlowFilter 0xFFFFC4)
    if (heroSelected_) {
        q.DrawRoundRect(ToScreen({ tl.x + 26.f, tl.y + 27.f }), XY{ 54.f, 62.f } * uiScale_, 4.f * uiScale_, { 0, 0, 0, 0 }, 2.f * uiScale_, { 255, 232, 130, 230 });
    } else if (HitBox(mouse_, tl.x, tl.y, tl.x + 52.f, tl.y + 60.f)) {
        q.DrawRoundRect(ToScreen({ tl.x + 26.f, tl.y + 27.f }), XY{ 54.f, 62.f } * uiScale_, 4.f * uiScale_, { 0, 0, 0, 0 }, 2.f * uiScale_, { 255, 255, 196, 170 });
    }
    // dead / respawning: dark overlay + respawn progress bar (loadingMask stand-in)
    if (hero_->dead) {
        float left = std::clamp(hero_->respawnT / float(std::max(30, hero_->respawnTicks)), 0.f, 1.f);
        fill(3.f, 3.f, 46.f, 45.f, { 18, 14, 12, 165 });
        fill(3.f, 44.f, 46.f, 4.f, { 32, 26, 20, 235 });
        fill(3.f, 44.f, 46.f * (1.f - left), 4.f, { 118, 232, 40, 255 });
    }
}

void Game::DrawBuildMenu() {
    if (!menuOpen_ || selSpot_ < 0) return;
    auto& spot = spots_[selSpot_];
    XY c = { spot.def->x, spot.def->y - 6 };
    auto& q = Quad();

    auto ring = atlases_.find("TowerMenu");
    if (ring != atlases_.end()) {
        DrawSprite(ring->second, 0, c, 1.12f);
    }
    else {
        q.DrawGlow(ToScreen(c), 70.f * uiScale_, { 0, 0, 0, 170 }, 1.6f);
    }

    if (!menuIsTower_) {
        for (int i = 0; i < 4; ++i) {
            XY bp = c + XY{ 0, -66 };
            if (i == 1) bp = c + XY{ 66, 0 };
            if (i == 2) bp = c + XY{ 0, 66 };
            if (i == 3) bp = c + XY{ -66, 0 };
            TowerStatDef const* st = FindTowerStat(kTowerClasses[i].group, "level1");
            int cost = st ? st->cost : kTowerClasses[i].cost;
            int unlock = 3;
            if (i == 0) unlock = mode_->unlockA;
            else if (i == 1) unlock = mode_->unlockM;
            else if (i == 2) unlock = mode_->unlockE;
            else unlock = mode_->unlockB;
            bool ok = unlock > 0 && cash_ >= cost;
            ButtonCircle(bp, 26, kTowerClasses[i].icon,
                ok ? RGBA8{ 48, 62, 46, 240 } : RGBA8{ 30, 30, 30, 220 }, ok);
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%d", cost);
            DrawText(buf, bp + XY{ 0, 38 }, 12, ok ? RGBA8{ 255, 225, 150, 255 } : RGBA8{ 130, 130, 130, 255 });
            DrawText(kTowerClasses[i].name, bp + XY{ 0, -40 }, 9, { 220, 210, 180, 180 });
        }
        return;
    }

    auto& t = *spot.tower;
    if (t.tier < 3) {
        char const* key = t.tier == 1 ? "level2" : "level3";
        TowerStatDef const* st = FindTowerStat(kTowerClasses[t.type].group, key);
        bool ok = st && cash_ >= st->cost;
        ButtonCircle(c + XY{ 0, -66 }, 26, "^", ok ? RGBA8{ 40, 70, 40, 240 } : RGBA8{ 30, 30, 30, 220 }, ok);
        if (st) {
            char buf[32]; std::snprintf(buf, sizeof(buf), "%d", st->cost);
            DrawText(buf, c + XY{ 0, -28 }, 12, ok ? RGBA8{ 255, 225, 150, 255 } : RGBA8{ 130, 130, 130, 255 });
        }
        DrawText("UPGRADE", c + XY{ 0, -104 }, 9, { 220, 210, 180, 180 });
    }
    else if (t.spec == 0) {
        for (int i = 0; i < 2; ++i) {
            XY bp = c + XY{ 0, i == 0 ? -66.f : 66.f };
            TowerStatDef const* st = FindTowerStat(kTowerClasses[t.type].group, kSpecKey[t.type][i]);
            bool ok = st && cash_ >= st->cost;
            ButtonCircle(bp, 26, i == 0 ? "1" : "2", ok ? RGBA8{ 50, 55, 80, 240 } : RGBA8{ 30, 30, 30, 220 }, ok);
            DrawText(kSpecName[t.type][i], bp + XY{ i == 0 ? 0.f : 0.f, i == 0 ? -38.f : 38.f }, 8, { 230, 220, 190, 200 });
            if (st) {
                char buf[32]; std::snprintf(buf, sizeof(buf), "%d", st->cost);
                DrawText(buf, bp + XY{ 38, 0 }, 11, ok ? RGBA8{ 255, 225, 150, 255 } : RGBA8{ 130, 130, 130, 255 });
            }
        }
    }
    else {
        TowerSpecSet const* sset = FindTowerSpecSet(t.type, t.spec);
        if (sset) {
            for (int j = 0; j < sset->count && j < 3; ++j) {
                auto const& d = sset->items[j];
                if (!SpecialReady(d.key)) continue;
                XY bp = SpecButtonPos(c, t.type, j);
                int lv = t.specLv_[j];
                bool maxed = lv >= d.maxLevel;
                int cost = lv == 0 ? d.cost1 : d.costNext;
                bool ok = !maxed && cash_ >= cost;
                ButtonCircle(bp, 24, d.label,
                    ok ? RGBA8{ 46, 66, 84, 240 } : (maxed ? RGBA8{ 40, 80, 50, 240 } : RGBA8{ 30, 30, 30, 220 }), ok, 0.5f);
                char lbuf[32];
                std::snprintf(lbuf, sizeof(lbuf), "%d/%d", lv, d.maxLevel);
                DrawText(lbuf, bp + XY{ 0, j == 0 ? -36.f : 36.f }, 9, { 230, 220, 190, 220 });
                if (!maxed) {
                    std::snprintf(lbuf, sizeof(lbuf), "%d", cost);
                    float cx = (j == 1 || (j == 2 && t.type == 3)) ? -38.f : 38.f;
                    DrawText(lbuf, bp + XY{ cx, 0 }, 11, ok ? RGBA8{ 255, 225, 150, 255 } : RGBA8{ 130, 130, 130, 255 });
                }
            }
        }
    }
    // sell
    ButtonCircle(c + XY{ 66, 0 }, 26, "$", RGBA8{ 70, 55, 30, 240 }, true);
    char sbuf[32]; std::snprintf(sbuf, sizeof(sbuf), "%d", int(t.spent * 0.6f));
    DrawText(sbuf, c + XY{ 66, 38 }, 11, { 255, 215, 130, 255 });
    if (t.type == 3) {
        ButtonCircle(c + XY{ -66, 0 }, 26, "F", RGBA8{ 40, 60, 70, 240 }, true);
        DrawText("RALLY", c + XY{ -66, 38 }, 8, { 200, 220, 230, 200 });
        // rally point marker
        Quad().DrawRing(ToScreen(t.rally), 6.f * uiScale_, 0.6f, { 120, 220, 255, 200 }, 1.2f);
    }
}

void Game::DrawPowers() {
    auto& q = Quad();
    // SignNewPower(382) lives in level.decals (below gui / MenuBottom): draw before the bottom chrome.
    // Fitted on original live captures: anchor (140,527) -> top-left (113,477), anchor (75,527) -> (48,477).
    if (powerSignActive_) {
        auto it = atlases_.find("SignNewPower");
        if (it != atlases_.end()) {
            int lf = static_cast<int>(levelTime_ * 30.f);
            DrawSprite(it->second, lf % 9, { float(powerSignLeft_), 477.f }, 1.f, 0.f, 1.f);
        }
    }
    // Bottom chrome: the authored MenuBottom strip (wood panel + metal rail + skull button).
    auto bottom = atlases_.find("MenuBottom");
    if (bottom != atlases_.end()) {
        // MenuBottom symbol 10126 sits at stage (0,543); atlas anchor is (0.5,0.5) on 700x57.
        DrawSprite(bottom->second, 0, { 350, 571.5f }, 1.f, 0.f, 1.f);
    }

    // Campaign (no pcLightning) places PowerFireball at local (75,18) and PowerReinforcement at
    // (140,18) inside MenuBottom -> measured integer top-lefts (47,529) and (112,529).
    struct P { XY tl; char const* art; };
    P ps[2] = {
        { { 47.f, 529.f }, "PowerFireball" },
        { { 112.f, 529.f }, "PowerReinforcement" },
    };
    for (int i = 0; i < 2; ++i) {
        auto const& s = powers_[i];
        bool hover = HitBox(mouse_, ps[i].tl.x, ps[i].tl.y, ps[i].tl.x + 55.f, ps[i].tl.y + 63.f);
        int frame = 20;
        switch (s.phase) {
            case PowerPhase::Locked:
            case PowerPhase::UnlockDelay:
                frame = 20; break;
            case PowerPhase::Opening:
                frame = 20 + std::min(s.animTick, 15); break;
            case PowerPhase::Refresh:
                frame = 1 + std::min(s.animTick, 16); break;
            case PowerPhase::Cooling:
                frame = 0; break;
            case PowerPhase::Ready:
                if (pendingPower_ == i) frame = 19;          // selected (red X)
                else if (hover) frame = 18;                  // over
                else frame = s.rest17 ? 17 : 0;              // idle / post-refresh stop frame
                break;
        }
        auto it = atlases_.find(ps[i].art);
        if (it != atlases_.end()) {
            DrawSprite(it->second, frame, ps[i].tl, 1.f, 0.f, 1.f);
        }
        if (s.phase == PowerPhase::Cooling) {
            // §_-B5§ overlays two symbol-6842 (31.25x37.25 black, fill alpha 127) instances at button
            // local (0,14) with bottom-centre registration: notLoadedMask (alpha 0.9 -> eff. alpha
            // 114) and §_-48§ bar (alpha 1 -> 127) with scaleY = reloadTimeCounter / reloadTime.
            float barLeft = ps[i].tl.x + 12.5f;
            float barBottom = ps[i].tl.y + 46.f;
            float hFull = 37.25f;
            q.DrawRoundRect(ToScreen({ barLeft + 15.625f, barBottom - 0.5f * hFull }),
                { 31.25f * uiScale_, hFull * uiScale_ }, 0.f, { 0, 0, 0, 114 });
            float r = std::clamp(s.cd / s.cdMax, 0.f, 1.f);
            float h = hFull * r;
            if (h > 0.f) {
                q.DrawRoundRect(ToScreen({ barLeft + 15.625f, barBottom - 0.5f * h }),
                    { 31.25f * uiScale_, h * uiScale_ }, 0.f, { 0, 0, 0, 127 });
            }
        }
    }
    if (pendingPower_ >= 0) {
        q.DrawRing(ToScreen(mouse_), (pendingPower_ == 0 ? 78.f : 60.f) * uiScale_, 0.97f, { 255, 240, 180, 160 }, 1.5f);
    }
}

void Game::DrawVictory() {
    auto& q = Quad();
    q.DrawRoundRect(ToScreen({ 350, 300 }), XY{ 700, 600 } * uiScale_, 0.f, { 0, 0, 0, 150 });
    q.DrawRoundRect(ToScreen({ 350, 320 }), XY{ 400, 260 } * uiScale_, 14.f * uiScale_, { 32, 30, 26, 245 },
        2.f * uiScale_, { 200, 170, 110, 255 });
    bool win = phase_ == Phase::Victory;
    DrawText(win ? "VICTORY" : "DEFEAT", { 350, 250 }, 38, win ? RGBA8{ 255, 220, 120, 255 } : RGBA8{ 230, 90, 80, 255 });
    if (win) {
        int s = stars_[levelIndex_][modeIndex_];
        for (int i = 0; i < 3; ++i) {
            q.DrawGlow(ToScreen({ 300.f + i * 50.f, 305 }), 22.f * uiScale_,
                i < s ? RGBA8{ 255, 210, 60, 160 } : RGBA8{ 60, 60, 60, 120 }, 2.f);
            q.DrawRoundRect(ToScreen({ 300.f + i * 50.f, 305 }), XY{ 28, 28 } * uiScale_, 14.f * uiScale_,
                i < s ? RGBA8{ 255, 210, 70, 255 } : RGBA8{ 55, 55, 55, 255 });
        }
    }
    ButtonCircle({ 280, 420 }, 40, "RETRY", RGBA8{ 50, 70, 46, 240 }, true, 0.42f);
    ButtonCircle({ 420, 420 }, 40, "MAP", RGBA8{ 60, 55, 40, 240 }, true, 0.5f);
}

// ---------------------------------------------------------------------------
// world map

bool Game::LevelUnlocked(int i) const {
    if (i <= 0) return true;
    int prev = (i >= 12) ? 11 : i - 1;              // Map.as: the last 7 need level 12 cleared
    for (int m = 0; m < 3; ++m) if (stars_[prev][m] > 0) return true;
    return false;
}

void Game::DrawSpriteAt(char const* name, int frame, XY topleft, float scale) {
    auto it = atlases_.find(name);
    if (it == atlases_.end()) return;
    DrawSprite(it->second, frame, topleft, scale);
}

void Game::DrawWorldMap() {
    auto& q = Quad();
    if (mapTex_) {
        Frame f(mapTex_, 0, 0, 700, 600, { 0.f, 0.f });
        q.DrawFrame(f, ToScreen({ 0, 0 }), { uiScale_, uiScale_ });
    }
    else {
        q.DrawRoundRect(ToScreen({ 350, 300 }), XY{ 700, 600 } * uiScale_, 0.f, { 148, 118, 74, 255 });
    }

    // music / sound toggles, top-left (Map.as: §_-0r§ @60,18 · §_-6O§ @96,18)
    DrawSpriteAt("MapBtnMusic", InCircle(mouse_, { 72, 29 }, 16.f) ? 1 : 0, { 56, 13 });
    DrawSpriteAt("MapBtnSound", InCircle(mouse_, { 108, 29 }, 16.f) ? 1 : 0, { 92, 13 });

    // top-centre metal clamp: the map sheet hangs from this rail (Map.as: §_-5t§, a
    // dynamic class with no linked symbol id and no exported shape). Art is matted off a
    // live 1:1 frame by tools/build_map_top_clamp.py, so it is drawn 1:1 at its true origin.
    DrawSpriteAt("MapTopClamp", 0, { 244, 0 });

    // star plate: MapStarProgress @525,32 -- the art hangs above its origin; a
    // least-squares fit of the board pixels against a live frame gives scale 1.0 at (498,-68).
    if (auto it = atlases_.find("MapStarProgress"); it != atlases_.end()) {
        Frame f(it->second.tex, 0, 0, it->second.cellW, it->second.cellH, { 0.f, 0.f });
        q.DrawFrame(f, ToScreen({ 498.f, -68.f }), { uiScale_, uiScale_ });
    }
    int stars = 0;
    for (int i = 0; i < 19; ++i) for (int m = 0; m < 3; ++m) stars += stars_[i][m];
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%d/%d", stars, kMaxStars);
    DrawText(buf, { 571, 55 }, 21, { 245, 226, 168, 255 });

    // level flags
    for (int i = 0; i < 19; ++i) {
        if (!LevelUnlocked(i)) continue;
        XY p = kMapFlagPos[i];
        bool over = FlagHit(mouse_, p);
        DrawSpriteAt("MapFlag", over ? 1 : 0, p);
    }

    // "START HERE!" sign pointing at level 1 (SignStart @106,436, 9-frame idle)
    if (!panelOpen_) {
        int f = int(mapT_ * 8.f) % 9;
        DrawSpriteAt("SignStart", f, { 46, 385 });
    }

    // bottom bar (Map.as: §_-Fz§ 52,518 · §_-MB§ 163,499 · §_-E2§ 260,492
    //                     ButUpgrades 351,500 · ButEncyclopedia 436,499 · ButAchievements 536,499)
    struct { char const* name; XY pos; XY hit; } buttons[] = {
        { "MapBtnMenu",         { 52, 518 },  { 30, 30 } },
        { "MapBtnPremium",      { 163, 499 }, { 63, 45 } },
        { "MapBtnHero",         { 260, 492 }, { 57, 46 } },
        { "MapBtnUpgrade",      { 351, 500 }, { 54, 45 } },
        { "MapBtnEncyclopedia", { 436, 499 }, { 63, 45 } },
        { "MapBtnAchievements", { 536, 499 }, { 63, 45 } },
    };
    for (auto const& b : buttons) {
        XY c = b.pos + b.hit;
        bool over = InCircle(mouse_, c, std::max(b.hit.x, b.hit.y));
        DrawSpriteAt(b.name, over ? 1 : 0, b.pos);
    }
}

void Game::DrawLevelPanel() {
    auto& q = Quad();
    float t = panelT_;
    float ease = 1.f - (1.f - t) * (1.f - t);
    float dy = (1.f - ease) * -50.f;                       // SWF: tween from y-50
    float a = 255.f * ease;

    q.DrawRoundRect(ToScreen({ 350, 300 }), XY{ 700, 600 } * uiScale_, 0.f, { 0, 0, 0, (uint8_t)(90 * ease) });

    XY o = { kPanelX0, kPanelY0 + dy };
    auto P = [&](float x, float y) { return XY{ o.x + x, o.y + y }; };
    auto S = [&](char const* n, int frame, XY p, float sx, float sy) {
        auto it = atlases_.find(n);
        if (it == atlases_.end()) return;
        auto& at = it->second;
        int f = std::clamp(frame, 0, at.count - 1);
        int cx = f % at.cols, cy = f / at.cols;
        Frame fr(at.tex, cx * at.cellW, cy * at.cellH, at.cellW, at.cellH, { at.anchorX, at.anchorY });
        q.DrawFrame(fr, ToScreen(p), XY{ sx, sy } * uiScale_, 0.f, a / 255.f);
    };
    auto One = [&](char const* n, XY p) {
        auto it = atlases_.find(n);
        if (it == atlases_.end()) return;
        S(n, 0, p, 1.f, 1.f);
    };

    // real plate: metal frame + wooden board + the thumbnail socket (child 3529)
    One("LevelPanelPlate", o);

    // gold ribbon (child 3473) drawn at the scale the SWF gives it, with the level's
    // own title plaque (child 3576, one frame per level) centred on it
    S("LevelBanner", 0, P(114.f, -32.f), 0.9653f, 0.9203f);
    S("LevelTitle", menuLevel_, P(170.f, -14.f), 1.f, 1.f);

    // stars + medal strip (child 3540): frames 1..4 are 0..3 earned stars
    int st = stars_[menuLevel_][std::clamp(menuMode_, 0, 2)];
    S("LevelStars", std::clamp(st, 0, 3), P(46.f, 58.f), 1.f, 1.f);

    // close (child 3450)
    bool overClose = InCircle(mouse_, P(518.f, 28.f), 14.f);
    S("LevelClose", overClose ? 1 : 0, P(506.f, 16.f), 1.f, 1.f);

    // per-level thumbnail with its own frame (child 3621)
    S("LevelThumb", menuLevel_, P(34.f, 82.f), 1.f, 1.f);

    auto const* lv = kLevels[menuLevel_];
    char const* modeNames[3] = { "CAMPAIGN", "HEROIC CHALLENGE", "IRON CHALLENGE" };
    XY txt = P(210.f, 62.f);
    DrawText(modeNames[std::clamp(menuMode_, 0, 2)], txt, 13, { 246, 232, 196, (uint8_t)a }, { 0.f, 0.f });

    // mission brief: Locale LEVEL_n_HISTORY for campaign, LEVEL_MODE_*_DESCRIPTION otherwise
    {
        float const w = 312.f, size = 10.4f, lh = 11.9f;
        int const maxChars = std::max(8, int(w / (size * 0.78f)));
        static char const* const kModeBrief[3] = {
            nullptr,
            "Test your tactical skills against an elite enemy force in this challenge meant for the most heroic defenders!",
            "A test for the ultimate defender, the iron challenge will take your tactical skills to the limit.",
        };
        int mi = std::clamp(menuMode_, 0, 2);
        char const* s = mi == 0 ? kLevelHistory[std::clamp(menuLevel_, 0, kLevelTextCount - 1)] : kModeBrief[mi];
        XY p = { txt.x, txt.y + 27.f };
        char buf[128];
        int n = 0;
        auto flush = [&](int upto) {
            buf[std::min(upto, 127)] = 0;
            DrawText(buf, p, size, { 232, 220, 196, (uint8_t)a }, { 0.f, 0.f });
            p.y += lh;
            n = 0;
        };
        for (char const* c = s; *c; ) {
            if (*c == '\n') { flush(n); ++c; continue; }
            char const* e = c;
            while (*e && *e != ' ' && *e != '\n') ++e;
            int len = int(e - c);
            if (n + (n ? 1 : 0) + len > maxChars && n) { flush(n); continue; }
            if (n && n < 124) buf[n++] = ' ';
            for (int k = 0; k < len && n < 126; ++k) buf[n++] = c[k];
            c = e;
            if (*c == ' ') ++c;
        }
        flush(n);
    }

    // CHALLENGE RULES block (children 3634 heroic / 3659 iron): only in the challenge modes,
    // as LevelSelect.as sets heroicRules/ironRules visible only there.  Local origin from the
    // symbol matrix (-70,199) -> plate-local (205.5,162.85).
    if (menuMode_ == 1) S("LevelRulesHeroic", menuLevel_, P(205.5f, 162.85f), 1.f, 1.f);
    else if (menuMode_ == 2) S("LevelRulesIron", menuLevel_, P(205.5f, 162.85f), 1.f, 1.f);

    // DIFFICULTY label + the real closed dropdown (child 4202, "NORMAL" baked in)
    DrawText("DIFFICULTY", P(38.f, 228.f), 11, { 240, 220, 160, (uint8_t)a }, { 0.f, 0.5f });
    S("LevelDiffBox", 0, P(20.f, 236.f), 1.f, 1.f);

    DrawText("GAME MODE", P(38.f, 289.f), 13, { 214, 190, 140, (uint8_t)a }, { 0.f, 0.5f });

    // mode buttons (real LevelSelectMode* art)
    char const* modeArt[3] = { "LevelSelectModeCampaign", "LevelSelectModeHeroic", "LevelSelectModeIron" };
    for (int m = 0; m < 3; ++m) {
        XY c = P(75.f + m * 58.f, 341.f);
        // LevelSelect.as: heroic needs the campaign cleared, iron needs heroic cleared;
        // a locked mode shows the padlock frames (4 locked / 5 locked-over) of its own symbol.
        bool unlocked = (m == 0) || (m == 1 ? stars_[menuLevel_][0] > 0 : stars_[menuLevel_][1] > 0);
        bool avail = m < lv->nmodes && unlocked;
        bool sel = m == menuMode_ && avail;
        bool over = avail && InCircle(mouse_, c, 22.f);
        auto it = atlases_.find(modeArt[m]);
        if (it == atlases_.end()) continue;
        int frame = sel ? 3 : (over ? 1 : 0);
        if (!avail && it->second.count > 4) frame = InCircle(mouse_, c, 22.f) ? 5 : 4;
        DrawSprite(it->second, std::min(frame, it->second.count - 1), c, 0.9f, 0.f, avail ? a / 255.f : 0.85f * a / 255.f);
    }

    // TO BATTLE plaque (child 3556): its 3 frames are campaign / heroic / iron art
    XY bb = P(469.f, 314.f);
    bool overBattle = InCircle(mouse_, bb, 40.f);
    if (overBattle) {
        q.DrawGlow(ToScreen(bb), 46.f * uiScale_, RGBA8{ 255, 220, 120, 120 }, 2.f);
    }
    S("LevelBattle", std::clamp(menuMode_, 0, 2), P(410.f, 288.f), 1.f, 1.f);

    (void)a;
}

void Game::DrawMenu() {
    DrawWorldMap();
    if (panelOpen_) DrawLevelPanel();
}

void Game::DrawScene() {
    auto& q = Quad();
    q.Draw(whiteTex.tex.pointer, whiteTex.uvRect, { 0, 0 }, { 0, 0 }, { windowSize.x, windowSize.y },
        0.f, 1.f, clearColor);


    if (screen_ == 0) {
        DrawMenu();
        return;
    }

    DrawTerrain();

    // tower holders
    auto holder = atlases_.find("TowerHolder");
    if (holder != atlases_.end()) {
        for (auto& s : spots_) {
            if (s.tower) continue;
            int f = std::clamp(modeIndex_, 0, 2);
            DrawSprite(holder->second, f, { s.def->x, s.def->y }, 1.f);
        }
    }

    // towers behind enemies
    for (auto& t : towers_) DrawTower(*t);

    // soldiers + enemies sorted by y
    struct Drawable { float y; int kind; void* p; };
    std::vector<Drawable> list;
    list.reserve(soldiers_.size() + enemies_.size());
    for (auto& s : soldiers_) if (!s->removed) list.push_back({ s->pos.y, 0, s.pointer });
    for (auto& e : enemies_) if (!e->dead || e->showCorpse_) list.push_back({ e->pos.y, 1, e.pointer });
    std::sort(list.begin(), list.end(), [](Drawable const& a, Drawable const& b) { return a.y < b.y; });
    for (auto& d : list) {
        if (d.kind == 0) DrawSoldier(*static_cast<Soldier*>(d.p));
        else DrawEnemy(*static_cast<Enemy*>(d.p));
    }

    // Sniper crosshair (effect_Sniper) on the target while the musketeer is aiming (specAux 1..23).
    if (auto fx = atlases_.find("FxSniper"); fx != atlases_.end()) {
        for (auto& tp : towers_) {
            auto& t = *tp;
            TowerSpecSet const* ss = (t.tier >= 4 && t.spec > 0) ? FindTowerSpecSet(t.type, t.spec) : nullptr;
            if (!ss) continue;
            for (int i = 0; i < ss->count && i < 3; ++i) {
                if (std::strcmp(ss->items[i].key, "sniper") != 0 || t.specLv_[i] <= 0 || t.specAux_[i] <= 0) continue;
                Enemy* tg = EnemyByUid(t.specUid_[i]);
                if (!tg || tg->dead) continue;
                int n = fx->second.count;
                int f = 1 + ((23 - t.specAux_[i]) % std::max(1, n - 1));
                f = std::clamp(f, 0, n - 1);
                DrawSprite(fx->second, f, tg->pos + XY{ 0, -(18.f + 10.f * float(std::clamp(tg->st.size, 0, 2))) }, 1.f, 0.f, 1.f);
            }
        }
    }

    // Tesla RayTesla arcs (14 atlas frames, stretched between the hits)
    if (auto ray = atlases_.find("RayTesla"); ray != atlases_.end()) {
        for (auto& a : arcs_) {
            XY d = a.to - a.from;
            float len = Len(d);
            if (len < 1.f) continue;
            float ang = std::atan2(d.y, d.x);
            int f = std::clamp(int((1.f - a.t / a.life) * 14.f), 0, 13);
            Frame fr(ray->second.tex, f * ray->second.cellW, 0, ray->second.cellW, ray->second.cellH, { 0.5f, 0.5f });
            float sx = std::clamp(len / float(ray->second.cellW - 10), 0.25f, 2.4f);
            q.DrawFrame(fr, ToScreen(a.from + d * 0.5f), XY{ sx, 1.f } * uiScale_, ang, 1.f);
        }
    }

    // shots
    auto arrow = atlases_.find("Arrow");
    auto boltSor = atlases_.find("BoltSorcerer");
    auto bombCommon = atlases_.find("BombCommon");
    auto bombBfg = atlases_.find("BombBfg");
    auto bombShrap = atlases_.find("BombShrapnel");
    for (auto& s : shots_) {
        float ang = std::atan2(s.pos.y - s.from.y, s.pos.x - s.from.x);
        if (s.kind == 0 && arrow != atlases_.end()) {
            DrawSprite(arrow->second, 0, s.pos, 1.f, ang);
        }
        else if (s.kind == 1 && boltSor != atlases_.end()) {
            DrawSprite(boltSor->second, 0, s.pos, 0.8f, ang);
        }
        else if (s.kind == 1) {
            q.DrawGlow(ToScreen(s.pos), 9.f * uiScale_, { 120, 160, 255, 220 }, 2.f);
            q.DrawRoundRect(ToScreen(s.pos), XY{ 10, 10 } * uiScale_, 5.f * uiScale_, { 180, 210, 255, 255 });
        }
        else if (s.kind == 2 && bombCommon != atlases_.end()) {
            DrawSprite(bombCommon->second, 0, s.pos, 0.5f, ang + s.t * 3.f);
        }
        else if (s.kind == 2) {
            q.DrawGlow(ToScreen(s.pos), 12.f * uiScale_, { 255, 160, 70, 180 }, 2.f);
            q.DrawRoundRect(ToScreen(s.pos), XY{ 10, 10 } * uiScale_, 5.f * uiScale_, { 40, 30, 25, 255 });
        }
        else if (s.kind == 3 && bombShrap != atlases_.end()) {
            DrawSprite(bombShrap->second, 0, s.pos, 0.7f, ang + s.t * 4.f);
        }
        else if ((s.kind == 4 || s.kind == 5) && bombBfg != atlases_.end()) {
            DrawSprite(bombBfg->second, 0, s.pos, 0.42f, s.kind == 5 ? ang : ang + 1.5708f);
        }
        else if (s.kind == 3 || s.kind == 4 || s.kind == 5) {
            q.DrawGlow(ToScreen(s.pos), 10.f * uiScale_, { 255, 180, 90, 200 }, 2.f);
            q.DrawRoundRect(ToScreen(s.pos), XY{ 8, 8 } * uiScale_, 4.f * uiScale_, { 50, 40, 30, 255 });
        }
    }

    // Tesla overcharge field: expanding charge ring while the StaticField is charging.
    for (auto& r : shockRings_) {
        float rad = std::min(260.f, 15.f * r.tick) * 0.35f;
        q.DrawRing(ToScreen({ r.pos.x, r.pos.y - 10.f }), rad * uiScale_, 0.5f, { 150, 210, 255, 200 }, 2.f);
    }

    // effects
    for (auto& fx : effects_) {
        float k = std::clamp(fx.t / std::max(0.001f, fx.life), 0.f, 1.f);
        if (fx.kind == 0) {
            q.DrawGlow(ToScreen(fx.pos), fx.radius * uiScale_ * (1.4f - k * 0.4f), Alpha(fx.color, k * 0.8f), 2.f);
        }
        else if (fx.kind == 1) {
            q.DrawGlow(ToScreen(fx.pos), fx.radius * uiScale_ * (1.6f - k * 0.6f), Alpha(fx.color, k * 0.9f), 1.8f);
            q.DrawRoundRect(ToScreen(fx.pos), XY{ fx.radius * 1.6f, fx.radius * 1.6f } * uiScale_,
                fx.radius * 0.8f * uiScale_, Alpha(fx.color, k * 0.25f));
        }
        else if (fx.kind == 4) {
            q.DrawRing(ToScreen(fx.pos), fx.radius * uiScale_ * (0.6f + (1.f - k) * 0.8f), 0.7f, Alpha(fx.color, k * 0.9f), 2.f);
        }
        else if (fx.kind == 5) {
            q.DrawGlow(ToScreen(fx.pos), fx.radius * uiScale_ * (1.f + (1.f - k)), Alpha(fx.color, k * 0.5f), 2.4f);
        }
    }

    // popups
    for (auto& p : popups_) {
        DrawText(p.text.c_str(), p.pos, 13, Alpha(p.color, std::clamp(p.t, 0.f, 1.f)));
    }

    // range preview for selected build spot
    if (menuOpen_ && selSpot_ >= 0) {
        auto& s = spots_[selSpot_];
        if (!s.tower) {
            q.DrawRing(ToScreen({ s.def->x, s.def->y }), 26.f * uiScale_, 0.9f, { 255, 240, 170, 150 }, 1.5f);
        }
    }

    DrawHud();
    DrawPowers();
    DrawTutorial();
    if (menuOpen_) DrawBuildMenu();
    DrawPauseModal();
    if (phase_ != Phase::Playing) DrawVictory();
}

void Game::Draw() {
    DrawScene();
}

} // namespace kr
