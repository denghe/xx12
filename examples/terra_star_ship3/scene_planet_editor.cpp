#include "scene_planet_editor.h"

#include "scene_mining.h"
#include "scene_planet_repository.h"
#include "xx_time.h"

namespace terra_star {
namespace {

constexpr int side = PlanetDesign::side;
constexpr float panelWidth = 452;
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

bool PickKey(Game const& game) {
    return game.keyboard[GLFW_KEY_LEFT_ALT] || game.keyboard[GLFW_KEY_RIGHT_ALT];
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
        if (id > 0 && game.planetRepository.Contains(id)) {
            Document().LoadDesign(game.planetRepository.Load(id));
            State().hasFile = true;
        } else {
            Document().LoadDesign(PlanetDesign{});
            State().hasFile = false;
        }
        game.planetId = id > 0 ? id : 1;
        ResetView();
        Sync();
    } catch (std::exception const& e) {
        game.CoutN(e.what());
        dialog.Show(game.theme, "读取失败", "星球数据损坏或无法读取。当前编辑内容已保留。");
    }
}

bool ScenePlanetEditor::Save() {
    Release();
    try {
        Document().SaveWith([this](PlanetDesign const& design) {
            game.planetRepository.Save(game.planetId, design);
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
    Theme::Label(form, {0,34}, "星球编辑器", 26);
    status = Theme::Label(form, {396,34}, "", 16, Theme::muted, {1,.5f});
    nameLabel = Theme::Label(form, {0,76}, "", 18, Theme::cyan);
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
        Document().SetRecipe({type, int(radius), int(seed), int(veins), int(caves)});
        refresh = true;
    };
    auto& slider = game.uiDefaults.slider;
    rows[0].Init(form, 238, "星球半径", radius, {PlanetRecipe::minRadius,PlanetRecipe::maxRadius,1}, slider, changed, " 格");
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
        swatch.onClicked = [this,id] { SelectMaterial(id); };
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
    Theme::Label(form, {198,630}, "左键绘制  右键擦除  Alt+左键取样  滚轮缩放  中键平移",
                 14, Theme::muted, {.5f,.5f});
    theme.Button(form, {62,664}, {124,44}, "保存图纸", true).onClicked = [this] { Save(); };
    theme.Button(form, {198,664}, {124,44}, "进入试采").onClicked = [this] {
        Release();
        SwitchTo<ScenePlanetTrial>();
    };
    theme.Button(form, {334,664}, {124,44}, "返回总览").onClicked = [this] { OnEscape(); };
}

void ScenePlanetEditor::SelectMaterial(uint8_t id) {
    State().material = id;
    for (auto swatch : palette) swatch->selected = swatch->material == id;
    shownMaterial = -1;
}

void ScenePlanetEditor::UpdateLimitRing() {
    auto recipe = Document().Current().recipe;
    if (recipe.radius == limitRadius) return;
    limitRadius = recipe.radius;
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

void ScenePlanetEditor::Sync() {
    auto& p = Document().Current().recipe;
    radius = float(p.radius);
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
    constexpr float margin = 12, gap = 12, canvasMargin = 24;
    if (panel) {
        panel->position = {margin + panelWidth * .5f, pageH * .5f};
        panel->visible = panelVisible;
    }
    xx::XY center, size;
    if (panelVisible) {
        float left = margin + panelWidth + gap;
        float width = std::max(64.f, pageW - left - canvasMargin);
        float height = std::max(64.f, pageH - canvasMargin * 2);
        center = {left + width * .5f, pageH * .5f};
        size = {width, height};
    } else {
        float width = std::max(64.f, pageW - canvasMargin * 2);
        float height = std::max(64.f, pageH - canvasMargin * 2);
        center = {pageW * .5f, pageH * .5f};
        size = {width, height};
    }
    canvas->position = center;
    canvas->size = size;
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
    launch = origin + extent*.5f;
    shownCell = -2;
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
    if (activeButton >= 0 || button > GLFW_MOUSE_BUTTON_MIDDLE || (game.console && game.console->visible)) return;
    int i = CellAt(game.mousePos);
    if (button != GLFW_MOUSE_BUTTON_MIDDLE && i < 0) return;
    if (button == GLFW_MOUSE_BUTTON_LEFT && PickKey(game)) {
        if (refresh) Rebuild();
        SelectMaterial(cells[i]);
        return;
    }
    Document().EndGesture();
    activeButton = button;
    lastMouse = game.mousePos;
    canvas->SetToUIHandler(true);
    Move();
}

void ScenePlanetEditor::Move() {
    if (activeButton == GLFW_MOUSE_BUTTON_MIDDLE) {
        State().center -= (game.mousePos-lastMouse)/pitch;
        lastMouse = game.mousePos;
        PlaceView();
        return;
    }
    int i = CellAt(game.mousePos);
    if (i < 0) return lastPoint.reset();
    DigCircle point{i%side,i/side,int(State().brushRadius)};
    if (lastPoint && point.x == lastPoint->x && point.y == lastPoint->y) return;
    auto id = activeButton == GLFW_MOUSE_BUTTON_RIGHT ? uint8_t(vacuum) : State().material;
    Document().Paint(point, id, lastPoint ? &*lastPoint : nullptr);
    lastPoint = point;
    refresh = true;
}

void ScenePlanetEditor::Release() {
    canvas->SetToUIHandler(false);
    activeButton = -1;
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
    }
    return true;
}

void ScenePlanetEditor::PrepareFrame(double) {
    if (refresh) Rebuild();
    int material = State().material;
    if (panelVisible) for (auto swatch : palette) if (swatch->MousePosInArea()) {
        material = swatch->material;
        break;
    }
    if (material != shownMaterial) {
        shownMaterial = material;
        brushLabel->SetText(std::format("{}   {}", material == State().material ? "当前" : "选取", Describe(uint8_t(material))));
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
    showBrush = i >= 0 && brushTouches && activeButton != GLFW_MOUSE_BUTTON_MIDDLE && !dialog;
    if (showBrush) {
        brushPos = origin + xx::XY{i%side+.5f,i/side+.5f}*pitch;
        brushPixels = std::max(3*scale,(State().brushRadius+.5f)*pitch);
        inner = std::max(.2f,1-1.6f*scale/brushPixels);
    }
    if (shownCell != i) {
        shownCell = i;
        std::string caption = std::format("{:.0f}%    /    ",State().zoom*100);
        if (i < 0) caption += "256 × 256 格    ·    中央方框为起飞区";
        else {
            bool pad = i%side >= side/2-2 && i%side < side/2+2 && i/side >= side/2-2 && i/side < side/2+2;
            caption += std::format("X {}   Y {}    ·    {}", i%side, i/side,
                                   pad ? "起飞区（保留）" : !inSphere ? "球体外（不可绘制）"
                                   : cells[i] == vacuum ? "真空" : Describe(cells[i]));
        }
        info->SetText(caption);
    }
}

void ScenePlanetEditor::DrawContent() {
    game.session.view.DrawBackdrop();
    if (!texture.texture) return;
    clip.DirectDrawTo(canvas->worldMinXY, canvas->worldSize, [&] {
        auto& q = game.Quad();
        q.DrawRoundRect(origin,extent,2*scale,{3,10,22,105},scale,{45,91,122,185},0);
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
        q.DrawRoundRect(launch,4*pitch,scale,{0,20,29,100},1.5f*scale,Theme::cyan);
        if (showBrush && !dialog) {
            auto color = activeButton == GLFW_MOUSE_BUTTON_RIGHT ? Theme::gold : Theme::text;
            q.DrawRing(brushPos,brushPixels+scale,inner,{4,12,22,245});
            q.DrawRing(brushPos,brushPixels,inner,color,0,0,.5f,0,1,{},.14f);
        }
    });
}

} // namespace terra_star
