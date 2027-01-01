#include "scene_planet_editor.h"

#include "scene_mining.h"
#include "scene_planet_repository.h"
#include "xx_time.h"

namespace terra_star {
namespace {

constexpr int side = PlanetDesign::side;
constexpr float panelWidth = 452;
constexpr float rulerThickness = 20.f;
constexpr float optionsHeight = 28.f;
constexpr float maxBrushRadius = 20.f;
constexpr uint8_t natural = PlanetDesign::natural;

// Reuse the palette from the mineral catalogue, with stronger highlights
// for collectible seams than for the surrounding host rock.
xx::RGBA8 Color(Cell cell, float light = 1) {
    if (cell == vacuum) return {};
    auto& m = terra::materials[cell];
    float mix = HasTreasure(cell) ? .85f : .28f;
    auto channel = [&](int shift) {
        float v = std::lerp(float((m.base >> shift) & 255), float((m.accent >> shift) & 255), mix);
        return uint8_t(std::clamp(v * light, 0.f, 255.f));
    };
    return {channel(16), channel(8), channel(0), 255};
}

std::string Describe(uint8_t material) {
    if (material == natural) return "还原地形";
    if (material == vacuum) return "真空橡皮";
    return std::format("{}   {} HP", terra::materials[material].name, Universe::MaxHealth(Cell(material)));
}

struct RulerSteps { int major, minor; };

RulerSteps PickRulerSteps(float pitch, float scale) {
    static constexpr RulerSteps options[]{
        {1, 1}, {2, 1}, {5, 1}, {10, 2}, {20, 5}, {50, 10}, {100, 20}, {200, 50}
    };
    for (auto const& option : options)
        if (float(option.major) * pitch >= 72.f * scale) return option;
    return {200, 50};
}

bool PickKey(Game const& game) {
    return game.keyboard[GLFW_KEY_LEFT_ALT] || game.keyboard[GLFW_KEY_RIGHT_ALT];
}

// The slider shows the measured tier radius band (34/63/94/115/126 and the
// previous tier's maximum + 1) while PlanetRecipe keeps its generation radius.
struct RadiusBand {
    int recipeMin, recipeMax, displayMin, displayMax;
};

RadiusBand MakeRadiusBand(int tier) {
    tier = std::clamp(tier, 0, PlanetRepository::tierCount - 1);
    RadiusBand band{};
    band.recipeMin = tier == 0 ? PlanetRecipe::minRadius : PlanetRepository::tierRadii[tier - 1] + 1;
    band.recipeMax = PlanetRepository::tierRadii[tier];
    band.displayMin = tier == 0 ? PlanetRecipe::minRadius : PlanetRepository::TierRadiusMax(tier - 1) + 1;
    band.displayMax = PlanetRepository::TierRadiusMax(tier);
    return band;
}

float DisplayRadiusForRecipe(int recipeRadius, RadiusBand const& band) {
    recipeRadius = std::clamp(recipeRadius, band.recipeMin, band.recipeMax);
    float span = float(band.recipeMax - band.recipeMin);
    float t = span > 0.f ? float(recipeRadius - band.recipeMin) / span : 0.f;
    return std::round(float(band.displayMin) + t * float(band.displayMax - band.displayMin));
}

int RecipeRadiusForDisplay(int displayRadius, RadiusBand const& band) {
    displayRadius = std::clamp(displayRadius, band.displayMin, band.displayMax);
    float span = float(band.displayMax - band.displayMin);
    float t = span > 0.f ? float(displayRadius - band.displayMin) / span : 0.f;
    return std::clamp(int(std::lround(float(band.recipeMin) + t * float(band.recipeMax - band.recipeMin))),
                      band.recipeMin, band.recipeMax);
}

} // namespace

struct ScenePlanetEditor::Canvas final : xx::MouseEventHandlerNode {
    ScenePlanetEditor* editor{};
    int32_t OnMouseDown(int button) override {
        editor->Press(button);
        return 1;
    }
    int32_t OnMouseMove() override {
        if (editor->activeButton < 0) return 0;
        editor->Move();
        return 1;
    }
    int32_t OnMouseUp(int button) override {
        if (editor->activeButton == button) editor->Release();
        return 1;
    }
};

struct ScenePlanetEditor::Swatch final : xx::ButtonBase {
    uint8_t material{};
    xx::RGBA8 tint{};
    xx::XY center{}, chip{};
    void TransUpdate() override {
        xx::ButtonBase::TransUpdate();
        center = worldMinXY + worldSize*.5f;
        chip = worldSize - 5.f*worldScale;
    }
    void Draw() override {
        auto& q = xx::GameBase::instance->Quad();
        float s = worldScale.x;
        if (selected || focused)
            q.DrawRoundRect(center, worldSize, 5*s, {}, 2*s, selected ? Theme::gold : Theme::text);
        q.DrawRoundRect(center, chip, 3*s, tint);
        if (material == vacuum) q.DrawRoundRect(center, {15*s,2*s}, s, Theme::text, 0, {}, .5f, -.785f);
        if (material == natural) q.DrawRing(center, 6*s, .7f, Theme::cyan, 0, 4, .75f);
    }
};

void ScenePlanetEditor::Init() {
    bool first = !game.planetEditor;
    if (first) game.planetEditor.emplace();
    ui.Emplace()->InitRoot();
    BuildPanel();
    BuildOptionsBar();
    canvas = &ui->Make<Canvas>()->InitDerived<Canvas>(2, {}, .5f, 1, {500, 500});
    canvas->editor = this;
    Layout();
    if (first) {
        try {
            game.planetRepository.Open(game.session.directory);
        } catch (std::exception const& e) {
            game.CoutN(e.what());
        }
        if (game.planetId <= 0) {
            auto entries = game.planetRepository.List();
            game.planetId = entries.empty() ? 1 : entries.front().id;
        }
        Open(game.planetId);
    }
    Sync();
    ResetClock();
}

void ScenePlanetEditor::Open(int id) {
    try {
        bool hasMemo{};
        PlanetEditorMemo memo;
        if (id > 0 && game.planetRepository.Contains(id)) {
            Document().LoadDesign(game.planetRepository.Load(id));
            State().hasFile = true;
            hasMemo = game.planetRepository.LoadEditorMemo(id, memo);
        } else {
            Document().LoadDesign(PlanetDesign{});
            State().hasFile = false;
        }
        game.planetId = id > 0 ? id : 1;
        auto const& recipe = Document().Current().recipe;
        int tier = -1;
        if (hasMemo && memo.maxRadius > 0) {
            for (int i = 0; i < PlanetRepository::tierCount; ++i)
                if (int(memo.maxRadius) == PlanetRepository::TierRadiusMax(i)
                    || int(memo.maxRadius) == PlanetRepository::tierRadii[i]) tier = i;
        }
        if (tier < 0) tier = PlanetRepository::TierForRadius(recipe.radius);
        auto band = MakeRadiusBand(tier);
        if (recipe.radius < band.recipeMin || recipe.radius > band.recipeMax) {
            tier = PlanetRepository::TierForRadius(recipe.radius);
            band = MakeRadiusBand(tier);
        }
        State().sizeTier = tier;
        rows[0].SetRange({float(band.displayMin), float(band.displayMax), 1});
        if (hasMemo) {
            State().zoom = memo.zoom;
            State().center = {memo.centerX, memo.centerY};
            State().brushRadius = memo.brushRadius;
            State().material = memo.material;
            erasing = memo.erasing;
            Sync();
            PlaceView();
        } else {
            State().zoom = 1;
            State().center = {side*.5f, side*.5f};
            State().brushRadius = 3;
            State().material = terra::Gold;
            erasing = false;
            Sync();
            ResetView();
        }
    } catch (std::exception const& e) {
        game.CoutN(e.what());
        dialog.Show(game.theme, "读取失败", "星球数据损坏或无法读取。当前编辑内容已保留。");
    }
}

PlanetEditorMemo ScenePlanetEditor::CurrentMemo() const {
    auto const& state = *game.planetEditor;
    PlanetEditorMemo memo;
    memo.zoom = state.zoom;
    memo.centerX = state.center.x;
    memo.centerY = state.center.y;
    memo.brushRadius = state.brushRadius;
    memo.material = state.material;
    memo.erasing = erasing;
    memo.maxRadius = uint8_t(PlanetRepository::TierRadiusMax(state.sizeTier));
    return memo;
}

void ScenePlanetEditor::RememberEditorMemo() {
    if (game.planetId <= 0) return;
    try {
        PlanetEditorMemo existing;
        if (game.planetRepository.LoadEditorMemo(game.planetId, existing))
            game.planetRepository.SaveEditorMemo(game.planetId, CurrentMemo());
    } catch (std::exception const& e) {
        game.CoutN(e.what());
    }
}

bool ScenePlanetEditor::Save() {
    Release();
    auto memo = CurrentMemo();
    try {
        Document().SaveWith([this, &memo](PlanetDesign const& design) {
            game.planetRepository.Save(game.planetId, design, memo);
        });
        State().hasFile = true;
        Sync();
        return true;
    } catch (std::exception const& e) {
        game.CoutN(e.what());
        dialog.Show(game.theme, "保存失败", "请检查磁盘和目录权限，编辑内容已保留。");
        return false;
    }
}

void ScenePlanetEditor::OnEscape() {
    Release();
    auto back = [this] {
        RememberEditorMemo();
        SwitchTo<ScenePlanetRepository>();
        game.planetEditor.reset();
    };
    if (!Document().Dirty()) {
        back();
        return;
    }
    dialog.ShowChoices(game.theme, "未保存的修改", "这颗星球有未保存的修改，是否存盘？",
                       "存盘", [this, back] {
                           if (Save()) back();
                       },
                       "放弃存盘", back,
                       "取消退出");
}

void ScenePlanetEditor::BuildPanel() {
    auto& theme = game.theme;
    auto& panelNode = theme.Panel(*ui, {12 + panelWidth*.5f, 360}, {panelWidth, 696});
    panel = &panelNode;
    auto& form = panelNode.Make<xx::Node>()->Init(2, {28, 0});
    nameLabel = Theme::Label(form, {0,34}, "", 26);
    status = Theme::Label(form, {396,34}, "", 16, Theme::muted, {1,.5f});
    theme.Button(form, {351,76}, {90,30}, "全览", false, 15).onClicked = [this] { ResetView(); };
    title = Theme::Label(form, {0,114}, "", 24);
    stats = Theme::Label(form, {396,116}, "", 15, Theme::muted, {1,.5f});
    Theme::Label(form, {0,154}, "基础地形", 19, Theme::cyan);
    theme.Button(form, {338,154}, {116,32}, "随机种子", false, 16).onClicked = [this] {
        auto recipe = Document().Current().recipe;
        recipe.seed = 1 + int((recipe.seed + uint64_t(xx::NowEpoch10m()) % (PlanetRecipe::maxSeed-1)) % PlanetRecipe::maxSeed);
        Document().SetRecipe(recipe);
        Document().EndGesture();
        Sync();
    };
    for (int i = 0; i < types.size(); ++i) {
        types[i] = &theme.Button(form, {30.5f+67*i,194}, {61,35}, Body::names[i], false, 15);
        types[i]->onClicked = [this,i] {
            auto recipe = Document().Current().recipe;
            recipe.type = i;
            Document().SetRecipe(recipe);
            Document().EndGesture();
            Sync();
        };
    }
    auto changed = [this] {
        auto type = Document().Current().recipe.type;
        auto band = MakeRadiusBand(State().sizeTier);
        int recipeRadius = RecipeRadiusForDisplay(int(std::lround(radius)), band);
        Document().SetRecipe({type, recipeRadius, int(seed), int(veins), int(caves)});
        float shown = DisplayRadiusForRecipe(Document().Current().recipe.radius, band);
        if (radius != shown) {
            radius = shown;
            rows[0].Sync();
        }
        refresh = true;
    };
    auto& slider = game.uiDefaults.slider;
    auto initialBand = MakeRadiusBand(State().sizeTier);
    rows[0].Init(form, 238, "星球半径", radius, {float(initialBand.displayMin), float(initialBand.displayMax), 1},
                 slider, changed, " 格");
    rows[1].Init(form, 272, "地形种子", seed, {1,PlanetRecipe::maxSeed,1}, slider, changed);
    rows[2].Init(form, 306, "矿脉丰度", veins, {0,200,1}, slider, changed, "%");
    rows[3].Init(form, 340, "洞穴密度", caves, {0,200,1}, slider, changed, "%");

    Theme::Label(form, {0,378}, "手绘材质", 19, Theme::gold);
    brushLabel = Theme::Label(form, {396,378}, "", 16, Theme::text, {1,.5f});
    static_assert(terra::materialCount == 64);
    for (int i = 0; i < palette.size(); ++i) {
        auto& swatch = *form.Make<Swatch>();
        // Cave is a giant-planet floor. Its slot restores the generated layer.
        uint8_t id = i == terra::Cave ? natural : uint8_t(i);
        swatch.material = id;
        swatch.tint = i < terra::Surface ? xx::RGBA8{37,62,85,255} : Color(Cell(i));
        swatch.Init(4, {10.5f+25*(i%16),414.f+25*(i/16)}, .5f, {25,25});
        swatch.onClicked = [this,id] { erasing = false; SelectMaterial(id); };
        palette[i] = &swatch;
    }
    rows[4].Init(form, 530, "画笔半径", State().brushRadius, {0,20,1}, theme.drill, {}, " 格");
    undo = &theme.Button(form, {41,570}, {82,36}, "撤销", false, 16);
    undo->onClicked = [this] { Document().Undo(); Sync(); };
    redo = &theme.Button(form, {133,570}, {82,36}, "重做", false, 16);
    redo->onClicked = [this] { Document().Redo(); Sync(); };
    theme.Button(form, {242,570}, {116,36}, "还原地形", false, 16).onClicked = [this] {
        Document().ClearPaint(false);
        Sync();
    };
    theme.Button(form, {353,570}, {86,36}, "清空", false, 16).onClicked = [this] {
        Document().ClearPaint(true);
        Sync();
    };
    info = Theme::Label(form, {198,606}, "", 15, Theme::cyan, {.5f,.5f});
    Theme::Label(form, {198,630}, "B 绘制  E 擦除  Alt+左键取样  滚轮缩放  右键 / 空格+左键 拖拽",
                 13, Theme::muted, {.5f,.5f});
    theme.Button(form, {62,664}, {124,44}, "保存图纸", true).onClicked = [this] { Save(); };
    theme.Button(form, {198,664}, {124,44}, "进入试采").onClicked = [this] {
        Release();
        SwitchTo<ScenePlanetTrial>();
    };
    theme.Button(form, {334,664}, {124,44}, "返回总览").onClicked = [this] { OnEscape(); };
}

void ScenePlanetEditor::BuildOptionsBar() {
    auto& theme = game.theme;
    optionsBar = &ui->Make<xx::Node>()->Init(5, {}, 0, 1, {});
    optionsModeButtons[0] = &theme.Button(*optionsBar, {38, 14}, {70, 22}, "B 绘制", false, 14);
    optionsModeButtons[0]->onClicked = [this] { erasing = false; shownMaterial = -1; };
    optionsModeButtons[1] = &theme.Button(*optionsBar, {110, 14}, {70, 22}, "E 擦除", false, 14);
    optionsModeButtons[1]->onClicked = [this] { erasing = true; shownMaterial = -1; };
    Theme::Label(*optionsBar, {158, 14}, "半径", 14, Theme::muted);
    auto& slider = *optionsBar->Make<xx::Slider>();
    optionsSlider = &slider;
    slider.BeginInit(3, {198, 14}, {0, .5f}, {118, 22}, 0.0).SetDefaults(game.uiDefaults.slider);
    slider.insetLeft = slider.insetRight = 8;
    slider.RefThumb().size = {12, 18};
    slider.Commit();
    slider.callbackWhenBlockMoving = true;
    slider.onChanged = [this](double t) {
        float next = float(std::round(std::clamp(t, 0.0, 1.0) * maxBrushRadius));
        if (State().brushRadius == next) return;
        State().brushRadius = next;
        rows[4].Sync();
        optionsShownRadius = -1.f;
    };
    optionsRadiusLabel = Theme::Label(*optionsBar, {324, 14}, "3 格", 14, Theme::text);
    optionsStateLabel = Theme::Label(*optionsBar, {374, 14}, "", 13, Theme::cyan);
    optionsHint = Theme::Label(*optionsBar, {700, 14}, "Alt+右键拖拽  +/-  [ ]", 12, Theme::muted, {1, .5f});
    optionsShownMode = -1;
    optionsShownMaterial = -1;
    optionsShownRadius = -1.f;
}

void ScenePlanetEditor::SyncOptionsBar() {
    if (!optionsBar || !optionsSlider) return;
    float r = std::clamp(State().brushRadius, 0.f, maxBrushRadius);
    double t = std::clamp(double(r) / maxBrushRadius, 0.0, 1.0);
    if (optionsSlider->value != t) optionsSlider->SetValue(t).FillTrans();
    if (r != optionsShownRadius) {
        optionsShownRadius = r;
        optionsRadiusLabel->SetText(std::format("{} 格", int(std::round(r))));
    }
    int mode = erasing ? 1 : 0;
    if (mode != optionsShownMode) {
        optionsShownMode = mode;
        for (int i = 0; i < int(optionsModeButtons.size()); ++i) {
            auto& button = *optionsModeButtons[i];
            bool selected = i == mode;
            button.selected = selected;
            button.SetDefaults(selected ? game.theme.primary : game.uiDefaults.labelButton).Commit();
        }
        optionsShownMaterial = -1;
    }
    int material = State().material;
    if (material != optionsShownMaterial) {
        optionsShownMaterial = material;
        optionsStateLabel->SetText(erasing ? "擦除 · 真空橡皮"
                                           : std::format("绘制 · {}", Describe(uint8_t(material))));
    }
}

void ScenePlanetEditor::AdjustBrushRadius(int delta) {
    float next = std::clamp(State().brushRadius + float(delta), 0.f, maxBrushRadius);
    if (next == State().brushRadius) return;
    State().brushRadius = next;
    rows[4].Sync();
    optionsShownRadius = -1.f;
}

void ScenePlanetEditor::SelectMaterial(uint8_t id) {
    State().material = id;
    for (auto swatch : palette) swatch->selected = swatch->material == id;
    shownMaterial = -1;
}

void ScenePlanetEditor::UpdateLimitRing() {
    auto recipe = Document().Current().recipe;
    if (float(recipe.radius) == limitRadius) return;
    limitRadius = float(recipe.radius);
    limitEdges.clear();
    std::vector<uint8_t> mask(size_t(side) * side, 0);
    auto inside = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < side && y < side && mask[size_t(y) * side + x];
    };
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x)
            if (recipe.ContainsCell(x, y)) mask[size_t(y) * side + x] = 1;
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x) {
            if (!mask[size_t(y) * side + x]) continue;
            if (!inside(x, y - 1)) limitEdges.push_back({float(x), float(y), float(x + 1), float(y)});
            if (!inside(x + 1, y)) limitEdges.push_back({float(x + 1), float(y), float(x + 1), float(y + 1)});
            if (!inside(x, y + 1)) limitEdges.push_back({float(x), float(y + 1), float(x + 1), float(y + 1)});
            if (!inside(x - 1, y)) limitEdges.push_back({float(x), float(y), float(x), float(y + 1)});
        }
}

void ScenePlanetEditor::UpdateRulerLabels() {
    rulerDirty = false;
    rulerLabels.clear();
    if (!canvas || pitch <= 0.f) return;
    auto font = xx::GameBase::instance->uiDefaults.font;
    if (!font) return;
    float thickness = rulerThickness * scale;
    auto cmin = canvas->worldMinXY;
    auto cmax = cmin + canvas->worldSize;
    auto steps = PickRulerSteps(pitch, scale);
    float fontSize = 9.5f * scale;
    xx::RGBA8 color{205, 212, 222, 255};
    rulerLabels.reserve(64);
    auto addLabel = [&](std::string_view text, xx::XY pos, float radians) {
        rulerLabels.emplace_back();
        auto& label = rulerLabels.back();
        label.bmf = font;
        label.fontSize = fontSize;
        label.color = color;
        label.pos = pos;
        label.anchor = {.5f, .5f};
        label.scale = {1.f, 1.f};
        label.radians = radians;
        label.AssignText(text);
        label.Update();
        label.SyncDraw();
    };
    float center = float(side) * .5f;
    float firstCell = (cmin.x - origin.x) / pitch - center;
    float lastCell = (cmax.x - origin.x) / pitch - center;
    int first = int(std::floor(firstCell / steps.minor));
    int last = int(std::ceil(lastCell / steps.minor));
    for (int i = first; i <= last; ++i) {
        int cell = i * steps.minor;
        if (cell % steps.major != 0) continue;
        float x = origin.x + (float(cell) + center) * pitch;
        if (x < cmin.x + 14.f * scale || x > cmax.x - 14.f * scale) continue;
        addLabel(std::format("{}", cell), {x, cmin.y - thickness + 5.5f * scale}, 0.f);
    }
    firstCell = (cmin.y - origin.y) / pitch - center;
    lastCell = (cmax.y - origin.y) / pitch - center;
    first = int(std::floor(firstCell / steps.minor));
    last = int(std::ceil(lastCell / steps.minor));
    for (int i = first; i <= last; ++i) {
        int cell = i * steps.minor;
        if (cell % steps.major != 0) continue;
        float y = origin.y + (float(cell) + center) * pitch;
        if (y < cmin.y + 18.f * scale || y > cmax.y - 18.f * scale) continue;
        addLabel(std::format("{}", cell), {cmin.x - thickness + 5.5f * scale, y}, -1.5707963f);
    }
}

void ScenePlanetEditor::DrawRulers() {
    if (!canvas) return;
    auto& q = xx::GameBase::instance->Quad();
    float thickness = rulerThickness * scale;
    auto cmin = canvas->worldMinXY;
    auto size = canvas->worldSize;
    auto cmax = cmin + size;
    float line = std::max(1.f, scale);
    xx::RGBA8 background{28, 32, 38, 238};
    xx::RGBA8 outer{10, 13, 18, 255};
    xx::RGBA8 separator{55, 70, 86, 225};
    xx::RGBA8 tickColor{188, 196, 208, 205};
    // Corner and bands around the viewport's top and left edges.
    q.DrawRoundRect({cmin.x - thickness, cmin.y - thickness}, {thickness, thickness}, 0, background, 0, {}, 0);
    q.DrawRoundRect({cmin.x, cmin.y - thickness}, {size.x, thickness}, 0, background, 0, {}, 0);
    q.DrawRoundRect({cmin.x - thickness, cmin.y}, {thickness, size.y}, 0, background, 0, {}, 0);
    q.DrawRoundRect({cmin.x - thickness, cmin.y - thickness}, {size.x + thickness, line}, 0, outer, 0, {}, 0);
    q.DrawRoundRect({cmin.x - thickness, cmin.y - thickness}, {line, size.y + thickness}, 0, outer, 0, {}, 0);
    q.DrawRoundRect({cmin.x, cmin.y - line}, {size.x, line}, 0, separator, 0, {}, 0);
    q.DrawRoundRect({cmin.x - line, cmin.y}, {line, size.y}, 0, separator, 0, {}, 0);
    auto steps = PickRulerSteps(pitch, scale);
    float majorLength = thickness * 0.45f;
    float minorLength = thickness * 0.28f;
    float center = float(side) * .5f;
    float firstCell = (cmin.x - origin.x) / pitch - center;
    float lastCell = (cmax.x - origin.x) / pitch - center;
    int first = int(std::floor(firstCell / steps.minor));
    int last = int(std::ceil(lastCell / steps.minor));
    for (int i = first; i <= last; ++i) {
        int cell = i * steps.minor;
        float x = origin.x + (float(cell) + center) * pitch;
        if (x < cmin.x - line || x > cmax.x + line) continue;
        float length = cell % steps.major == 0 ? majorLength : minorLength;
        q.DrawRoundRect({x - line * .5f, cmin.y - length}, {line, length}, 0, tickColor, 0, {}, 0);
    }
    firstCell = (cmin.y - origin.y) / pitch - center;
    lastCell = (cmax.y - origin.y) / pitch - center;
    first = int(std::floor(firstCell / steps.minor));
    last = int(std::ceil(lastCell / steps.minor));
    for (int i = first; i <= last; ++i) {
        int cell = i * steps.minor;
        float y = origin.y + (float(cell) + center) * pitch;
        if (y < cmin.y - line || y > cmax.y + line) continue;
        float length = cell % steps.major == 0 ? majorLength : minorLength;
        q.DrawRoundRect({cmin.x - length, y - line * .5f}, {length, line}, 0, tickColor, 0, {}, 0);
    }
    for (auto& label : rulerLabels) label.DrawCached();
    if (canvas->PosInArea(game.mousePos) && !dialog) {
        xx::RGBA8 marker{255, 221, 130, 235};
        float width = std::max(1.5f * scale, 1.5f);
        q.DrawRoundRect({game.mousePos.x - width * .5f, cmin.y - thickness}, {width, thickness},
                        0, marker, 0, {}, 0);
        q.DrawRoundRect({cmin.x - thickness, game.mousePos.y - width * .5f}, {thickness, width},
                        0, marker, 0, {}, 0);
    }
}

void ScenePlanetEditor::Sync() {
    auto& p = Document().Current().recipe;
    radius = DisplayRadiusForRecipe(p.radius, MakeRadiusBand(State().sizeTier));
    seed = float(p.seed);
    veins = float(p.veins);
    caves = float(p.caves);
    for (auto& row : rows) row.Sync();
    auto mark = [this](auto& buttons, int selected) {
        for (int i = 0; i < buttons.size(); ++i) {
            auto& button = *buttons[i];
            if (button.selected == (i == selected)) continue;
            button.selected = i == selected;
            button.SetDefaults(button.selected ? game.theme.primary : game.uiDefaults.labelButton).Commit();
        }
    };
    mark(types,p.type);
    SelectMaterial(State().material);
    nameLabel->SetText(game.planetRepository.DisplayName(game.planetId, Document().Current().recipe));
    refresh = true;
}

void ScenePlanetEditor::Rebuild() {
    refresh = false;
    auto& doc = Document();
    auto& plan = doc.Current();
    plan.Render(cells);
    pixels.resize(cells.size());
    int solid = 0, treasure = 0;
    for (int y = 0, i = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x, ++i) {
            auto id = cells[i];
            if (id == vacuum) {
                pixels[i] = {};
                continue;
            }
            ++solid;
            treasure += HasTreasure(id);
            // Broad directional shading plus a fine, stable grain. Illuminate
            // the cut edges so even narrow tunnels remain legible at 1x.
            unsigned hash = unsigned(i) * 2654435761u;
            float light = 1.14f - .00094f*(x+y) + ((hash >> 24) / 255.f - .5f)*.17f;
            if (!y || !x || cells[i-side] == vacuum || cells[i-1] == vacuum) light += .29f;
            else if (y+1 == side || x+1 == side || cells[i+side] == vacuum || cells[i+1] == vacuum) light *= .74f;
            pixels[i] = Color(id, light);
        }
    }
    if (!texture.texture) {
        texture = xx::LoadTexture(pixels.data(),side,side,xx::TextureFormat::RGBA8);
        texture.SetParm(xx::TextureFilter::Nearest,xx::TextureWrap::Clamp);
    } else texture.texture.Upload(pixels.data(),side*sizeof(xx::RGBA8));
    UpdateLimitRing();
    nameLabel->SetText(game.planetRepository.DisplayName(game.planetId, plan.recipe));
    title->SetText(Body::names[plan.recipe.type]);
    stats->SetText(std::format("{} 格    /    珍宝 {} 格",solid,treasure));
    bool dirty = doc.Dirty();
    status->SetColor(dirty ? Theme::gold : Theme::muted)
        .SetText(dirty ? "未保存" : State().hasFile ? "已保存" : "新图纸");
    undo->enabled = doc.CanUndo();
    redo->enabled = doc.CanRedo();
    undo->FillTransRecursive();
    redo->FillTransRecursive();
    shownCell = -2;
}

void ScenePlanetEditor::Layout() {
    scale = Theme::Scale(game.windowSize);
    float pageW = game.windowSize.x / scale;
    float pageH = game.windowSize.y / scale;
    constexpr float margin = 12, gap = 12;
    if (panel) {
        panel->position = {margin + panelWidth * .5f, pageH * .5f};
        panel->visible = panelVisible;
    }
    float left{}, width{};
    if (panelVisible) {
        left = margin + panelWidth + gap + rulerThickness;
        width = std::max(64.f, pageW - left);
    } else {
        left = rulerThickness;
        width = std::max(64.f, pageW - left);
    }
    float top = optionsHeight + rulerThickness;
    float height = std::max(64.f, pageH - top);
    canvas->position = {left + width * .5f, top + height * .5f};
    canvas->size = {width, height};
    if (optionsBar) {
        float barLeft = left - rulerThickness;
        float barWidth = std::max(64.f, left + width - barLeft);
        optionsBar->position = {barLeft, 0.f};
        optionsBar->size = {barWidth, optionsHeight};
        if (optionsHint) optionsHint->position = {barWidth - 10.f, optionsHeight * .5f};
    }
    ui->Resize({}, scale);
    game.session.view.PrepareBackdrop(game.windowSize);
    PlaceView();
}

void ScenePlanetEditor::TogglePanel() {
    panelVisible = !panelVisible;
    Layout();
}

void ScenePlanetEditor::ResetView() {
    State().zoom = 1;
    State().center = xx::XY{side*.5f,side*.5f};
    PlaceView();
}

void ScenePlanetEditor::PlaceView() {
    auto& state = State();
    auto size = canvas->worldSize;
    pitch = (std::min(size.x,size.y) - 6*scale)/side * state.zoom;
    auto limit = [&](float v, float length) {
        float half = std::min(side*.5f, length/(2*pitch));
        return std::clamp(v,half,side-half);
    };
    state.center = {limit(state.center.x,size.x),limit(state.center.y,size.y)};
    origin = canvas->worldMinXY + size*.5f - state.center*pitch;
    extent = xx::XY{side*pitch,side*pitch};
    shownCell = -2;
    rulerDirty = true;
}

int ScenePlanetEditor::CellAt(xx::XY pos) const {
    if (!canvas->PosInArea(pos)) return -1;
    auto p = (pos-origin)/pitch;
    if (p.x < 0 || p.y < 0 || p.x >= side || p.y >= side) return -1;
    return Universe::Index(int(p.x),int(p.y));
}

void ScenePlanetEditor::OnMouseWheel(double, double steps) {
    if (dialog || (game.console && game.console->visible) || activeButton >= 0 || !canvas->MousePosInArea()) return;
    auto& state = State();
    auto next = std::clamp(state.zoom * std::pow(1.25f,float(steps)), 1.f, 24.f);
    if (next == state.zoom) return;
    auto anchor = (game.mousePos-origin)/pitch;
    state.center = anchor + (state.center-anchor) * (state.zoom/next);
    state.zoom = next;
    PlaceView();
}

void ScenePlanetEditor::Press(int button) {
    if (activeButton >= 0 || button > GLFW_MOUSE_BUTTON_RIGHT || (game.console && game.console->visible)) return;
    if (button == GLFW_MOUSE_BUTTON_RIGHT && PickKey(game)) {
        if (!canvas->MousePosInArea()) return;
        Document().EndGesture();
        activeButton = button;
        draggingView = false;
        resizingBrush = true;
        brushResizeStartRadius = State().brushRadius;
        brushResizeStartX = game.mousePos.x;
        lastPoint.reset();
        lastMouse = game.mousePos;
        canvas->SetToUIHandler(true);
        return;
    }
    bool pan = button == GLFW_MOUSE_BUTTON_RIGHT
        || (button == GLFW_MOUSE_BUTTON_LEFT && game.keyboard[GLFW_KEY_SPACE]);
    if (pan) {
        if (!canvas->MousePosInArea()) return;
    } else {
        if (button == GLFW_MOUSE_BUTTON_LEFT && PickKey(game)) {
            int i = CellAt(game.mousePos);
            if (i < 0) return;
            if (refresh) Rebuild();
            erasing = false;
            SelectMaterial(cells[i]);
            return;
        }
        if (CellAt(game.mousePos) < 0) return;
    }
    Document().EndGesture();
    activeButton = button;
    draggingView = pan;
    resizingBrush = false;
    lastPoint.reset();
    lastMouse = game.mousePos;
    canvas->SetToUIHandler(true);
    Move();
}

void ScenePlanetEditor::Move() {
    if (resizingBrush) {
        float stepPixels = 9.f * scale;
        float delta = (game.mousePos.x - brushResizeStartX) / stepPixels;
        float next = std::clamp(brushResizeStartRadius + std::round(delta), 0.f, maxBrushRadius);
        if (next != State().brushRadius) {
            State().brushRadius = next;
            rows[4].Sync();
            optionsShownRadius = -1.f;
        }
        lastMouse = game.mousePos;
        return;
    }
    if (draggingView) {
        State().center -= (game.mousePos-lastMouse)/pitch;
        lastMouse = game.mousePos;
        PlaceView();
        return;
    }
    int i = CellAt(game.mousePos);
    if (i < 0) return lastPoint.reset();
    DigCircle point{i%side,i/side,int(State().brushRadius)};
    if (lastPoint && point.x == lastPoint->x && point.y == lastPoint->y) return;
    auto id = erasing ? uint8_t(vacuum) : State().material;
    Document().Paint(point, id, lastPoint ? &*lastPoint : nullptr);
    lastPoint = point;
    refresh = true;
}

void ScenePlanetEditor::Release() {
    canvas->SetToUIHandler(false);
    activeButton = -1;
    draggingView = false;
    resizingBrush = false;
    lastPoint.reset();
    Document().EndGesture();
}

void ScenePlanetEditor::OnFocus(bool focused) {
    if (!focused && canvas) Release();
}

bool ScenePlanetEditor::BeginFrame() {
    if (activeButton >= 0) {
        if (!game.mouse[activeButton] || (game.console && game.console->visible)) Release();
        else Move();
    }
    if (activeButton < 0 && !game.mouse[GLFW_MOUSE_BUTTON_LEFT]) {
        Document().EndGesture();
        if (game.console && game.console->visible) return true;
        auto& keys = game.keyboard;
        bool ctrl = keys[GLFW_KEY_LEFT_CONTROL] || keys[GLFW_KEY_RIGHT_CONTROL];
        if (ctrl && keys[GLFW_KEY_S].Once()) Save();
        if (ctrl && keys[GLFW_KEY_Z].Once()) { Document().Undo(); Sync(); }
        if (ctrl && keys[GLFW_KEY_Y].Once()) { Document().Redo(); Sync(); }
        if (keys[GLFW_KEY_HOME].Once()) ResetView();
        if (keys[GLFW_KEY_TAB].Once()) TogglePanel();
        if (keys[GLFW_KEY_B].Once()) { erasing = false; shownMaterial = -1; }
        if (keys[GLFW_KEY_E].Once()) { erasing = true; shownMaterial = -1; }
        if (keys[GLFW_KEY_EQUAL].Once() || keys[GLFW_KEY_KP_ADD].Once() || keys[GLFW_KEY_RIGHT_BRACKET].Once())
            AdjustBrushRadius(1);
        if (keys[GLFW_KEY_MINUS].Once() || keys[GLFW_KEY_KP_SUBTRACT].Once() || keys[GLFW_KEY_LEFT_BRACKET].Once())
            AdjustBrushRadius(-1);
    }
    return true;
}

void ScenePlanetEditor::PrepareFrame(double) {
    if (refresh) Rebuild();
    if (rulerDirty) UpdateRulerLabels();
    SyncOptionsBar();
    int material = State().material;
    if (panelVisible) for (auto swatch : palette) if (swatch->MousePosInArea()) {
        material = swatch->material;
        break;
    }
    if (material != shownMaterial || erasing != shownErasing) {
        shownMaterial = material;
        shownErasing = erasing;
        if (erasing) brushLabel->SetText("擦除  真空橡皮   ·   B 切换绘制");
        else brushLabel->SetText(std::format("{}   {}", material == State().material ? "当前" : "选取", Describe(uint8_t(material))));
    }
    int i = CellAt(game.mousePos);
    bool inSphere{}, brushTouches{};
    if (i >= 0) {
        auto recipe = Document().Current().recipe;
        int x = i % side, y = i / side;
        inSphere = recipe.ContainsCell(x, y);
        float dx = float(x) - side * .5f + .5f;
        float dy = float(y) - side * .5f + .5f;
        float limit = float(recipe.radius) * PlanetRecipe::sphereLimit + State().brushRadius + .5f;
        brushTouches = dx * dx + dy * dy <= limit * limit;
    }
    bool panHeld = game.keyboard[GLFW_KEY_SPACE];
    if (panHeld || draggingView) game.uiCursor = game.uiCursor_hand;
    showBrush = i >= 0 && brushTouches && !draggingView && !panHeld && !dialog;
    brushCells.clear();
    brushEdges.clear();
    if (showBrush && i >= 0) {
        auto recipe = Document().Current().recipe;
        int cx = i % side, cy = i / side;
        int r = int(State().brushRadius);
        auto halfWidth = [](int radius, int offset) {
            return int(std::sqrt(radius * radius - offset * offset));
        };
        int minX = side, minY = side, maxX = -1, maxY = -1;
        for (int y = cy - r; y <= cy + r; ++y) {
            if (y < 0 || y >= side) continue;
            int half = halfWidth(r, y - cy);
            for (int x = cx - half; x <= cx + half; ++x) {
                if (x < 0 || x >= side) continue;
                if (!recipe.ContainsCell(x, y)) continue;
                brushCells.push_back({x, y});
                minX = std::min(minX, x); maxX = std::max(maxX, x);
                minY = std::min(minY, y); maxY = std::max(maxY, y);
            }
        }
        if (!brushCells.empty()) {
            int w = maxX - minX + 1, h = maxY - minY + 1;
            std::vector<uint8_t> mask(size_t(w) * h, 0);
            for (auto const& c : brushCells) mask[size_t(c[1] - minY) * w + (c[0] - minX)] = 1;
            auto inside = [&](int x, int y) {
                return x >= minX && y >= minY && x <= maxX && y <= maxY
                    && mask[size_t(y - minY) * w + (x - minX)];
            };
            for (auto const& c : brushCells) {
                int x = c[0], y = c[1];
                if (!inside(x, y - 1)) brushEdges.push_back({float(x), float(y), float(x + 1), float(y)});
                if (!inside(x + 1, y)) brushEdges.push_back({float(x + 1), float(y), float(x + 1), float(y + 1)});
                if (!inside(x, y + 1)) brushEdges.push_back({float(x), float(y + 1), float(x + 1), float(y + 1)});
                if (!inside(x - 1, y)) brushEdges.push_back({float(x), float(y), float(x), float(y + 1)});
            }
        } else showBrush = false;
    }
    if (shownCell != i) {
        shownCell = i;
        std::string caption = std::format("{:.0f}%    /    ",State().zoom*100);
        if (i < 0) caption += "256 × 256 格";
        else {
            caption += std::format("X {}   Y {}    ·    {}", i%side, i/side,
                                   !inSphere ? "球体外（不可绘制）"
                                   : cells[i] == vacuum ? "真空" : Describe(cells[i]));
        }
        info->SetText(caption);
    }
    if (resizingBrush) {
        auto pos = game.mousePos + xx::XY{18.f * scale, -26.f * scale};
        brushHud.SetEx(xx::GameBase::instance->uiDefaults.font,
                       std::format("半径 {} 格", int(State().brushRadius)),
                       pos, 15.f * scale, Theme::text, {0.f, .5f});
    }
}

void ScenePlanetEditor::DrawContent() {
    game.session.view.DrawBackdrop();
    if (optionsBar) {
        auto& q = game.Quad();
        auto min = optionsBar->worldMinXY;
        auto size = optionsBar->worldSize;
        q.DrawRoundRect(min, size, 0, {12, 23, 36, 242}, 0, {}, 0);
        float line = std::max(1.f, scale);
        q.DrawRoundRect({min.x, min.y + size.y - line}, {size.x, line}, 0, {56, 88, 112, 225}, 0, {}, 0);
    }
    DrawRulers();
    if (!texture.texture) return;
    clip.DirectDrawTo(canvas->worldMinXY, canvas->worldSize, [&] {
        auto& q = game.Quad();
        q.Draw(&texture,texture.Rect(),origin,0,pitch);
        if (pitch >= 10*scale) {
            for (int i = 1; i < side; ++i) {
                q.DrawRoundRect(origin.AddX(i*pitch),{scale,extent.y},0,{0,0,0,55},0,{},0);
                q.DrawRoundRect(origin.AddY(i*pitch),{extent.x,scale},0,{0,0,0,55},0,{},0);
            }
        }
        if (pitch >= 0 && !limitEdges.empty()) {
            float edge = std::clamp(pitch * .25f, 1.5f * scale, 3.f * scale);
            for (auto const& e : limitEdges) {
                xx::XY a = origin + xx::XY{e[0], e[1]} * pitch;
                xx::XY b = origin + xx::XY{e[2], e[3]} * pitch;
                auto mid = (a + b) * .5f;
                bool horizontal = e[1] == e[3];
                if (horizontal)
                    q.DrawRoundRect(mid, {std::abs(b.x - a.x) + edge, edge}, 0, {91, 222, 250, 160});
                else
                    q.DrawRoundRect(mid, {edge, std::abs(b.y - a.y) + edge}, 0, {91, 222, 250, 160});
            }
        }
        if (!erasing && !brushCells.empty()) {
            uint8_t mat = State().material;
            xx::RGBA8 tint{91, 222, 250, 100};
            if (mat == vacuum) tint = {215, 232, 248, 90};
            else if (mat < terra::materialCount && mat != terra::Cave) {
                tint = Color(Cell(mat), 1.15f);
                tint.a = 125;
            }
            float inset = pitch * 0.06f;
            float cellSize = std::max(1.f, pitch - inset * 2.f);
            for (auto const& cell : brushCells) {
                auto pos = origin + xx::XY{float(cell[0]), float(cell[1])} * pitch + inset;
                q.DrawRoundRect(pos, {cellSize, cellSize}, 0, tint, 0, {}, 0);
            }
        }
        if (showBrush && !dialog && !brushEdges.empty()) {
            auto color = erasing ? Theme::gold : Theme::text;
            color.a = 215;
            float edge = std::clamp(pitch * .12f, 1.f * scale, 1.75f * scale);
            float halo = edge + .75f * scale;
            auto drawEdges = [&](float thickness, xx::RGBA8 tint) {
                for (auto const& e : brushEdges) {
                    xx::XY a = origin + xx::XY{e[0], e[1]} * pitch;
                    xx::XY b = origin + xx::XY{e[2], e[3]} * pitch;
                    auto mid = (a + b) * .5f;
                    bool horizontal = e[1] == e[3];
                    if (horizontal)
                        q.DrawRoundRect(mid, {std::abs(b.x - a.x) + thickness, thickness}, 0, tint);
                    else
                        q.DrawRoundRect(mid, {thickness, std::abs(b.y - a.y) + thickness}, 0, tint);
                }
            };
            drawEdges(halo, {4, 12, 22, 140});
            drawEdges(edge, color);
        }
    });
    if (resizingBrush) {
        auto& q = game.Quad();
        auto center = game.mousePos + xx::XY{58.f * scale, -26.f * scale};
        q.DrawRoundRect(center, {104.f * scale, 26.f * scale}, 5.f * scale,
                        {8, 18, 30, 225}, 1.2f * scale, Theme::cyan, .5f);
        brushHud.DrawCached();
    }
}

} // namespace terra_star
