#include "scene_map_editor.h"

#include "scene_map_manager.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace terra_star {
namespace {

constexpr float optionsHeight = 28.f;
constexpr float panelWidth = 452.f, panelHeight = 430.f;
constexpr float panelMargin = 12.f;
constexpr float mmMapSize = 260.f, mmPad = 12.f, mmTitle = 34.f;
constexpr float mmPanelW = mmMapSize + mmPad * 2;
constexpr float mmPanelH = mmTitle + mmMapSize + 12.f;
constexpr float maxBrushRadius = 20.f;
constexpr int mmSize = 256;

xx::RGBA8 MaterialColor(Cell cell, float light = 1.f) {
    if (cell == vacuum) return {};
    auto& m = terra::materials[cell];
    float mix = HasTreasure(cell) ? .85f : .28f;
    auto channel = [&](int shift) {
        float v = std::lerp(float((m.base >> shift) & 255), float((m.accent >> shift) & 255), mix);
        return uint8_t(std::clamp(v * light, 0.f, 255.f));
    };
    return {channel(16), channel(8), channel(0), 255};
}

std::string Describe(uint8_t id) {
    if (id == vacuum) return "真空";
    if (id < terra::materialCount) return std::format("{}   {} HP", terra::materials[id].name, Universe::MaxHealth(Cell(id)));
    return "未知";
}

} // namespace

struct SceneMapEditor::Swatch final : xx::ButtonBase {
    uint8_t material{};
    xx::RGBA8 tint{};
    xx::XY center{}, chip{};
    void TransUpdate() override {
        xx::ButtonBase::TransUpdate();
        center = worldMinXY + worldSize * .5f;
        chip = worldSize - 5.f * worldScale;
    }
    void Draw() override {
        auto& q = xx::GameBase::instance->Quad();
        float s = worldScale.x;
        if (selected || focused)
            q.DrawRoundRect(center, worldSize, 5 * s, {}, 2 * s, selected ? Theme::gold : Theme::text);
        q.DrawRoundRect(center, chip, 3 * s, tint);
        if (material == vacuum) q.DrawRoundRect(center, {15 * s, 2 * s}, s, Theme::text, 0, {}, .5f, -.785f);
    }
};

struct SceneMapEditor::Canvas final : xx::MouseEventHandlerNode {
    SceneMapEditor* editor{};
    int32_t OnMouseDown(int32_t button) override {
        editor->Press(button);
        return 1;
    }
    int32_t OnMouseMove() override {
        if (editor->activeButton >= 0) editor->Move();
        return 1;
    }
    int32_t OnMouseUp(int32_t button) override {
        if (editor->activeButton == button) editor->Release();
        return 1;
    }
};

SceneMapEditor::~SceneMapEditor() {
    try {
        if (editSession.ready) {
            if (dirty) editSession.Save(true);
            editSession.Discard();
        } else if (editSession.Loading()) {
            editSession.Discard();
        }
    } catch (...) {
    }
}

void SceneMapEditor::Init() {
    editSession.repository = &game.planetRepository;
    auto entry = game.mapRepository.Find(game.mapId);
    if (!entry) entry = game.mapRepository.Find(game.mapRepository.ActiveId());
    if (!entry) {
        loadFailed = true;
        dialog.Show(game.theme, "打开失败", "找不到要修改的地图。", "返回",
                    [this] { SwitchTo<SceneMapManager>(); });
        return;
    }
    mapEntry = *entry;
    editSession.directory = mapEntry.directory;
    editSession.seed = mapEntry.seed;
    try {
        // The main session may already have this map open; release its LMDB
        // environment before the editor opens its own.
        if (game.session.directory == editSession.directory) game.session.Unload();
        editSession.Start(false);
    } catch (std::exception const& e) {
        game.CoutN(e.what());
        loadFailed = true;
        dialog.Show(game.theme, "打开失败", "无法打开地图存档，请检查磁盘和目录权限。", "返回",
                    [this] { SwitchTo<SceneMapManager>(); });
        return;
    }
    ui.Emplace()->InitRoot();
    loadingBar.Layout(game);
    ResetClock();
}

float SceneMapEditor::MinCellPixels() const {
    return std::min(game.windowSize.x / float(world.size.x), game.windowSize.y / float(world.size.y));
}

float SceneMapEditor::MaxCellPixels() const {
    return 64.f;
}

void SceneMapEditor::ClampView() {
    double halfW = game.windowSize.x * .5 / std::max(cellPixels, 0.001f);
    double halfH = game.windowSize.y * .5 / std::max(cellPixels, 0.001f);
    double w = double(world.size.x), h = double(world.size.y);
    double minX = halfW < w * .5 ? halfW : w * .5;
    double maxX = halfW < w * .5 ? w - halfW : w * .5;
    double minY = halfH < h * .5 ? halfH : h * .5;
    double maxY = halfH < h * .5 ? h - halfH : h * .5;
    viewX = std::clamp(viewX, minX, maxX);
    viewY = std::clamp(viewY, minY, maxY);
}

xx::XY SceneMapEditor::ScreenOfCell(float wx, float wy) const {
    return {float((wx - viewX) * cellPixels + game.windowSize.x * .5),
            float((wy - viewY) * cellPixels + game.windowSize.y * .5)};
}

void SceneMapEditor::CellAtScreen(xx::XY screen, int& cx, int& cy, bool& valid) const {
    double wx = viewX + (screen.x - game.windowSize.x * .5) / cellPixels;
    double wy = viewY + (screen.y - game.windowSize.y * .5) / cellPixels;
    cx = int(std::floor(wx));
    cy = int(std::floor(wy));
    valid = cx >= 0 && cy >= 0 && cx < world.size.x && cy < world.size.y;
}

void SceneMapEditor::CellUnderMouse(int& cx, int& cy, bool& valid) const {
    CellAtScreen(game.mousePos, cx, cy, valid);
}

void SceneMapEditor::ResetView() {
    viewX = double(world.size.x) * .5;
    viewY = double(world.size.y) * .5;
    cellPixels = 2.f;
    ClampView();
    canvasDirty = true;
}

void SceneMapEditor::OnMapReady() {
    if (mapReady) return;
    mapReady = true;
    scale = Theme::Scale(game.windowSize);
    pageW = game.windowSize.x / scale;
    pageH = game.windowSize.y / scale;
    ResetView();
    BuildUI();
    Layout();
    RebuildCanvas();
    RebuildMinimap();
    minimapBuilt = game.time;
    dirty = false;
    hoverX = hoverY = -1;
    hoverValid = false;
}

void SceneMapEditor::BuildUI() {
    BuildOptionsBar();
    BuildPanel();
    auto& mm = game.theme.Panel(*ui, {}, {mmPanelW, mmPanelH});
    minimapPanel = &mm;
    Theme::Label(mm, {mmPad, 18}, "地图全览", 15, Theme::cyan);
    canvas = &ui->Make<Canvas>()->InitDerived<Canvas>(0, {}, .5f, 1, {pageW, pageH});
    canvas->editor = this;
}

void SceneMapEditor::BuildOptionsBar() {
    optionsBar = &ui->Make<xx::Node>()->Init(5, {}, 0, 1, {});
    optionsModeButtons[0] = &game.theme.Button(*optionsBar, {38, 14}, {70, 22}, "B 绘制", false, 14);
    optionsModeButtons[0]->onClicked = [this] { erasing = false; optionsShownMode = -1; SelectMaterial(material); };
    optionsModeButtons[1] = &game.theme.Button(*optionsBar, {110, 14}, {70, 22}, "E 擦除", false, 14);
    optionsModeButtons[1]->onClicked = [this] { erasing = true; optionsShownMode = -1; };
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
        if (brushRadius == next) return;
        brushRadius = next;
        brushRow.Sync();
        optionsShownRadius = -1.f;
    };
    optionsRadiusLabel = Theme::Label(*optionsBar, {324, 14}, "3 格", 14, Theme::text);
    optionsStateLabel = Theme::Label(*optionsBar, {374, 14}, "", 13, Theme::cyan);
    optionsHint = Theme::Label(*optionsBar, {700, 14}, "滚轮缩放  右键 / 空格+左键 拖动  B/E 切换", 12, Theme::muted, {1, .5f});
    optionsShownMode = -1;
    optionsShownMaterial = -1;
    optionsShownRadius = -1.f;
}

void SceneMapEditor::BuildPanel() {
    auto& theme = game.theme;
    auto& panelNode = theme.Panel(*ui, {}, {panelWidth, panelHeight});
    panel = &panelNode;
    auto& form = panelNode.Make<xx::Node>()->Init(2, {28, 0});
    nameLabel = Theme::Label(form, {0, 34}, mapEntry.name, 26);
    statusLabel = Theme::Label(form, {396, 34}, "", 16, Theme::muted, {1, .5f});
    seedLabel = Theme::Label(form, {0, 74}, std::format("种子 {}  ·  {}×{}", mapEntry.seed, Universe::width, Universe::width),
                             14, Theme::muted);
    theme.Button(form, {351, 74}, {90, 30}, "初始视图", false, 15).onClicked = [this] {
        ResetView();
    };
    Theme::Label(form, {0, 114}, "编辑材质", 19, Theme::gold);
    brushLabel = Theme::Label(form, {396, 114}, "", 16, Theme::text, {1, .5f});
    for (int i = 0; i < int(palette.size()); ++i) {
        auto& swatch = *form.Make<Swatch>();
        swatch.material = uint8_t(i);
        swatch.tint = i < terra::Surface ? xx::RGBA8{37, 62, 85, 255} : MaterialColor(Cell(i));
        swatch.Init(4, {10.5f + 25 * (i % 16), 154.f + 25 * (i / 16)}, .5f, {25, 25});
        swatch.onClicked = [this, id = uint8_t(i)] {
            erasing = false;
            SelectMaterial(id);
        };
        palette[i] = &swatch;
    }
    brushRow.Init(form, 276, "画笔半径", brushRadius, {0, maxBrushRadius, 1}, theme.drill,
                  [this] { optionsShownRadius = -1.f; }, " 格");
    infoLabel = Theme::Label(form, {198, 318}, "", 15, Theme::cyan, {.5f, .5f});
    Theme::Label(form, {198, 342}, "B 绘制  E 擦除  滚轮缩放  右键 / 空格+左键 拖动", 13, Theme::muted, {.5f, .5f});
    theme.Button(form, {112, 390}, {168, 44}, "保存地图", true).onClicked = [this] { SaveMap(); };
    theme.Button(form, {288, 390}, {168, 44}, "返回地图管理").onClicked = [this] { OnEscape(); };
    UpdateStatus();
    SelectMaterial(material);
}

void SceneMapEditor::UpdateStatus() {
    if (!statusLabel) return;
    statusLabel->SetColor(dirty ? Theme::gold : Theme::muted)
               .SetText(dirty ? "未保存" : "已保存");
}

void SceneMapEditor::SelectMaterial(uint8_t id) {
    material = id < terra::materialCount ? id : uint8_t(terra::Dirt);
    for (int i = 0; i < int(palette.size()); ++i)
        if (palette[i]) palette[i]->selected = uint8_t(i) == material;
    optionsShownMaterial = -1;
    if (brushLabel)
        brushLabel->SetText(erasing ? "擦除  真空" : std::format("当前  {}", Describe(material)));
}

void SceneMapEditor::SyncOptionsBar() {
    if (!optionsBar || !optionsSlider) return;
    int mode = erasing ? 1 : 0;
    if (mode != optionsShownMode) {
        for (int i = 0; i < 2; ++i) {
            auto& b = *optionsModeButtons[i];
            bool sel = i == mode;
            if (b.selected == sel) continue;
            b.selected = sel;
            b.SetDefaults(sel ? game.theme.primary : game.uiDefaults.labelButton).Commit();
        }
        optionsShownMode = mode;
        if (brushLabel) brushLabel->SetText(erasing ? "擦除  真空" : std::format("当前  {}", Describe(material)));
    }
    int shownMaterial = erasing ? -1 : int(material);
    if (shownMaterial != optionsShownMaterial) {
        optionsShownMaterial = shownMaterial;
        optionsStateLabel->SetText(erasing ? "擦除 · 真空" : std::format("绘制 · {}", Describe(material)));
    }
    float r = std::clamp(brushRadius, 0.f, maxBrushRadius);
    if (r != optionsShownRadius) {
        optionsSlider->SetValue(double(r) / maxBrushRadius);
        optionsShownRadius = r;
        optionsRadiusLabel->SetText(std::format("{} 格", int(r)));
    }
}

void SceneMapEditor::AdjustBrushRadius(int delta) {
    float next = std::clamp(brushRadius + float(delta), 0.f, maxBrushRadius);
    if (next == brushRadius) return;
    brushRadius = next;
    brushRow.Sync();
    optionsShownRadius = -1.f;
}

void SceneMapEditor::TogglePanel() {
    panelVisible = !panelVisible;
    if (panel) panel->visible = panelVisible;
}

void SceneMapEditor::Layout() {
    scale = Theme::Scale(game.windowSize);
    pageW = game.windowSize.x / scale;
    pageH = game.windowSize.y / scale;
    if (!ui) return;
    if (optionsBar) {
        optionsBar->position = {0, 0};
        optionsBar->size = {pageW, optionsHeight};
        if (optionsHint) optionsHint->position = {pageW - 10, optionsHeight * .5f};
    }
    if (panel) {
        panel->position = {panelMargin + panelWidth * .5f,
                           optionsHeight + 12 + panelHeight * .5f};
        panel->visible = panelVisible;
    }
    if (minimapPanel) {
        minimapPanel->position = {pageW - panelMargin - mmPanelW * .5f,
                                  optionsHeight + 12 + mmPanelH * .5f};
    }
    if (canvas) {
        canvas->position = {pageW * .5f, pageH * .5f};
        canvas->size = {pageW, pageH};
    }
    ui->Resize({}, scale);
    cellPixels = std::clamp(cellPixels, MinCellPixels(), MaxCellPixels());
    ClampView();
    canvasDirty = true;
}

bool SceneMapEditor::OverUI() const {
    if (optionsBar && optionsBar->PosInArea(game.mousePos)) return true;
    if (panelVisible && panel && panel->PosInArea(game.mousePos)) return true;
    if (minimapPanel && minimapPanel->PosInArea(game.mousePos)) return true;
    return false;
}

void SceneMapEditor::RebuildCanvas() {
    if (!mapReady) return;
    canvasDirty = false;
    float halfW = game.windowSize.x * .5f, halfH = game.windowSize.y * .5f;
    int w{}, h{};
    if (cellPixels >= 1.f) {
        int x0 = std::clamp(int(std::floor(viewX - halfW / cellPixels)), 0, world.size.x - 1);
        int x1 = std::clamp(int(std::ceil(viewX + halfW / cellPixels)) + 1, 0, world.size.x);
        int y0 = std::clamp(int(std::floor(viewY - halfH / cellPixels)), 0, world.size.y - 1);
        int y1 = std::clamp(int(std::ceil(viewY + halfH / cellPixels)) + 1, 0, world.size.y);
        w = std::max(1, x1 - x0);
        h = std::max(1, y1 - y0);
        canvasPixels.resize(size_t(w) * h);
        for (int y = 0; y < h; ++y) {
            int gy = y0 + y;
            for (int x = 0; x < w; ++x) {
                Cell cell = world.Get(x0 + x, gy);
                canvasPixels[size_t(y) * w + x] = cell == vacuum ? xx::RGBA8{} : MaterialColor(cell);
            }
        }
        canvasOrigin = {(float(x0) - float(viewX)) * cellPixels + halfW,
                        (float(y0) - float(viewY)) * cellPixels + halfH};
        canvasScale = cellPixels;
    } else {
        w = std::max(1, int(std::ceil(game.windowSize.x)));
        h = std::max(1, int(std::ceil(game.windowSize.y)));
        canvasPixels.resize(size_t(w) * h);
        for (int y = 0; y < h; ++y) {
            double wy = viewY + (y + .5 - halfH) / cellPixels;
            int gy = int(std::floor(wy));
            for (int x = 0; x < w; ++x) {
                double wx = viewX + (x + .5 - halfW) / cellPixels;
                int gx = int(std::floor(wx));
                Cell cell = gx >= 0 && gy >= 0 && gx < world.size.x && gy < world.size.y
                    ? world.Get(gx, gy) : vacuum;
                canvasPixels[size_t(y) * w + x] = cell == vacuum ? xx::RGBA8{} : MaterialColor(cell);
            }
        }
        canvasOrigin = {0.f, 0.f};
        canvasScale = 1.f;
    }
    if (!canvasTexture.texture || canvasTexW != w || canvasTexH != h) {
        canvasTexture = xx::LoadTexture(canvasPixels.data(), w, h, xx::TextureFormat::RGBA8);
        canvasTexture.SetParm(xx::TextureFilter::Nearest, xx::TextureWrap::Clamp);
        canvasTexW = w;
        canvasTexH = h;
    } else {
        canvasTexture.texture.Upload(canvasPixels.data(), w * sizeof(xx::RGBA8));
    }
}

void SceneMapEditor::PaintAt(int cx, int cy) {
    Cell target = erasing ? vacuum : Cell(material);
    if (world.PaintDisk(cx, cy, int(std::lround(brushRadius)), target)) {
        dirty = true;
        minimapDirty = true;
        canvasDirty = true;
        UpdateStatus();
    }
}

void SceneMapEditor::PaintLine(int x0, int y0, int x1, int y1) {
    int steps = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
    if (steps == 0) {
        PaintAt(x1, y1);
        return;
    }
    for (int i = 1; i <= steps; ++i)
        PaintAt(int(std::lround(x0 + double(x1 - x0) * i / steps)),
                int(std::lround(y0 + double(y1 - y0) * i / steps)));
}

void SceneMapEditor::RebuildMinimap() {
    if (!mapReady) return;
    if (minimapPixels.size() != size_t(mmSize) * mmSize) minimapPixels.resize(size_t(mmSize) * mmSize);
    int step = Universe::width / mmSize;
    for (int y = 0; y < mmSize; ++y) {
        for (int x = 0; x < mmSize; ++x) {
            int gx = x * step + step / 2, gy = y * step + step / 2;
            Cell cell = world.Get(gx, gy);
            if (cell == vacuum) minimapPixels[size_t(y) * mmSize + x] = {5, 13, 28, 255};
            else {
                auto c = MaterialColor(cell, 1.f);
                c.a = 255;
                minimapPixels[size_t(y) * mmSize + x] = c;
            }
        }
    }
    if (!minimapTexture.texture) {
        minimapTexture = xx::LoadTexture(minimapPixels.data(), mmSize, mmSize, xx::TextureFormat::RGBA8);
        minimapTexture.SetParm(xx::TextureFilter::Linear, xx::TextureWrap::Clamp);
    } else {
        minimapTexture.texture.Upload(minimapPixels.data(), mmSize * sizeof(xx::RGBA8));
    }
    minimapDirty = false;
    minimapBuilt = game.time;
}

void SceneMapEditor::JumpMinimap(xx::XY mouse) {
    if (!minimapPanel) return;
    float s = minimapPanel->worldScale.x;
    auto origin = minimapPanel->worldMinXY + xx::XY{mmPad * s, mmTitle * s};
    float size = mmMapSize * s;
    float nx = std::clamp((mouse.x - origin.x) / size, 0.f, 1.f);
    float ny = std::clamp((mouse.y - origin.y) / size, 0.f, 1.f);
    viewX = double(nx) * world.size.x;
    viewY = double(ny) * world.size.y;
    ClampView();
    canvasDirty = true;
}

void SceneMapEditor::Press(int button) {
    if (activeButton >= 0 || !mapReady || loadFailed || (game.console && game.console->visible)) return;
    if (minimapPanel && minimapPanel->PosInArea(game.mousePos)) {
        activeButton = button;
        draggingMinimap = true;
        canvas->SetToUIHandler(true);
        JumpMinimap(game.mousePos);
        return;
    }
    if (OverUI()) return;
    bool pan = button == GLFW_MOUSE_BUTTON_RIGHT
        || (button == GLFW_MOUSE_BUTTON_LEFT && game.keyboard[GLFW_KEY_SPACE]);
    if (pan) {
        activeButton = button;
        draggingMap = true;
        lastMouse = game.mousePos;
        canvas->SetToUIHandler(true);
        return;
    }
    if (button == GLFW_MOUSE_BUTTON_LEFT) {
        int cx, cy; bool valid;
        CellUnderMouse(cx, cy, valid);
        if (game.keyboard[GLFW_KEY_LEFT_ALT] || game.keyboard[GLFW_KEY_RIGHT_ALT]) {
            if (valid) {
                Cell sampled = world.Get(cx, cy);
                if (sampled < terra::materialCount) {
                    erasing = false;
                    SelectMaterial(sampled);
                }
            }
            return;
        }
        activeButton = button;
        painting = true;
        lastMouse = game.mousePos;
        lastPaintCell.reset();
        if (valid) {
            PaintAt(cx, cy);
            lastPaintCell = {cx, cy};
        }
        canvas->SetToUIHandler(true);
    }
}

void SceneMapEditor::Move() {
    if (draggingMinimap) {
        JumpMinimap(game.mousePos);
        return;
    }
    if (draggingMap) {
        auto delta = game.mousePos - lastMouse;
        viewX -= double(delta.x) / cellPixels;
        viewY -= double(delta.y) / cellPixels;
        ClampView();
        lastMouse = game.mousePos;
        canvasDirty = true;
        return;
    }
    if (painting) {
        int cx, cy; bool valid;
        CellUnderMouse(cx, cy, valid);
        if (!valid) {
            lastPaintCell.reset();
            return;
        }
        if (lastPaintCell && lastPaintCell->first == cx && lastPaintCell->second == cy) return;
        if (lastPaintCell) PaintLine(lastPaintCell->first, lastPaintCell->second, cx, cy);
        else PaintAt(cx, cy);
        lastPaintCell = {cx, cy};
    }
}

void SceneMapEditor::Release() {
    if (canvas) canvas->SetToUIHandler(false);
    activeButton = -1;
    draggingMap = draggingMinimap = painting = false;
    lastPaintCell.reset();
    if (minimapDirty && game.time - minimapBuilt >= .1f) RebuildMinimap();
}

void SceneMapEditor::OnFocus(bool focused) {
    if (!focused && canvas && activeButton >= 0) Release();
}

void SceneMapEditor::OnMouseWheel(double, double steps) {
    if (!mapReady || loadFailed || dialog || activeButton >= 0) return;
    if (OverUI()) return;
    float next = std::clamp(cellPixels * std::pow(1.25f, float(steps)), MinCellPixels(), MaxCellPixels());
    if (next == cellPixels) return;
    auto mouse = game.mousePos;
    double wx = viewX + (mouse.x - game.windowSize.x * .5) / cellPixels;
    double wy = viewY + (mouse.y - game.windowSize.y * .5) / cellPixels;
    cellPixels = next;
    viewX = wx - (mouse.x - game.windowSize.x * .5) / cellPixels;
    viewY = wy - (mouse.y - game.windowSize.y * .5) / cellPixels;
    ClampView();
    canvasDirty = true;
}

bool SceneMapEditor::BeginFrame() {
    if (!mapReady || loadFailed) return true;
    if (activeButton >= 0) {
        if (!game.mouse[activeButton] || (game.console && game.console->visible)) Release();
        else Move();
    }
    if (activeButton < 0 && !game.mouse[GLFW_MOUSE_BUTTON_LEFT]) {
        auto& keys = game.keyboard;
        bool ctrl = keys[GLFW_KEY_LEFT_CONTROL] || keys[GLFW_KEY_RIGHT_CONTROL];
        if (ctrl && keys[GLFW_KEY_S].Once()) SaveMap();
        if (keys[GLFW_KEY_TAB].Once()) TogglePanel();
        if (keys[GLFW_KEY_B].Once()) { erasing = false; optionsShownMode = -1; SelectMaterial(material); }
        if (keys[GLFW_KEY_E].Once()) { erasing = true; optionsShownMode = -1; }
        if (keys[GLFW_KEY_EQUAL].Once() || keys[GLFW_KEY_KP_ADD].Once() || keys[GLFW_KEY_RIGHT_BRACKET].Once())
            AdjustBrushRadius(1);
        if (keys[GLFW_KEY_MINUS].Once() || keys[GLFW_KEY_KP_SUBTRACT].Once() || keys[GLFW_KEY_LEFT_BRACKET].Once())
            AdjustBrushRadius(-1);
    }
    return true;
}

void SceneMapEditor::PrepareFrame(double) {
    if (!mapReady) {
        if (editSession.ready) {
            OnMapReady();
        } else if (editSession.Loading()) {
            bool done = false;
            try { done = editSession.Finish(false); }
            catch (std::exception const& e) {
                game.CoutN(e.what());
                loadFailed = true;
                dialog.Show(game.theme, "读取失败", "无法读取地图存档，请检查磁盘和目录权限。", "返回",
                            [this] { SwitchTo<SceneMapManager>(); });
                return;
            }
            if (!done) {
                loadingBar.Update(editSession);
                return;
            }
            OnMapReady();
        }
        if (!mapReady) return;
    }
    bool panHeld = game.keyboard[GLFW_KEY_SPACE];
    if (panHeld || draggingMap || draggingMinimap) game.uiCursor = game.uiCursor_hand;
    if (minimapDirty && game.time - minimapBuilt >= .15) RebuildMinimap();
    if (canvasDirty) RebuildCanvas();
    SyncOptionsBar();
    int cx = -1, cy = -1; bool valid = false;
    CellUnderMouse(cx, cy, valid);
    hoverValid = valid && !OverUI() && !draggingMap && !draggingMinimap;
    if (hoverValid) {
        hoverX = cx;
        hoverY = cy;
        Cell cell = world.Get(cx, cy);
        infoLabel->SetText(std::format("X {}   Y {}    ·    {}", cx, cy, Describe(cell)));
    } else {
        infoLabel->SetText(std::format("居中 X {:.0f}   Y {:.0f}", viewX, viewY));
    }
}

void SceneMapEditor::DrawContent() {
    if (!mapReady) {
        if (game.session.view.stars.texture) loadingBar.Draw(game.Quad(), game.session.view.stars);
        return;
    }
    game.session.view.DrawBackdrop();
    auto& q = game.Quad();
    if (canvasTexture.texture)
        q.Draw(&canvasTexture, canvasTexture.Rect(), canvasOrigin, xx::XY{0, 0}, xx::XY{canvasScale, canvasScale});
    if (cellPixels >= 8.f) {
        float halfW = game.windowSize.x * .5f, halfH = game.windowSize.y * .5f;
        int x0 = std::max(0, int(std::floor(viewX - halfW / cellPixels)));
        int x1 = std::min(world.size.x, int(std::ceil(viewX + halfW / cellPixels)) + 1);
        int y0 = std::max(0, int(std::floor(viewY - halfH / cellPixels)));
        int y1 = std::min(world.size.y, int(std::ceil(viewY + halfH / cellPixels)) + 1);
        float line = std::max(1.f, scale);
        xx::RGBA8 grid{0, 0, 0, 55};
        for (int x = x0; x <= x1; ++x) {
            auto p = ScreenOfCell(float(x), 0.f);
            q.DrawRoundRect({p.x, game.windowSize.y * .5f}, {line, game.windowSize.y}, 0, grid);
        }
        for (int y = y0; y <= y1; ++y) {
            auto p = ScreenOfCell(0.f, float(y));
            q.DrawRoundRect({game.windowSize.x * .5f, p.y}, {game.windowSize.x, line}, 0, grid);
        }
    }
    if (hoverValid && hoverX >= 0 && hoverY >= 0) {
        int r = std::clamp(int(std::lround(brushRadius)), 0, 20);
        xx::RGBA8 tint = erasing ? xx::RGBA8{255, 199, 100, 65} : MaterialColor(Cell(material), 1.1f);
        if (!erasing) tint.a = 110;
        int w = 2 * r + 1;
        std::vector<uint8_t> mask(size_t(w) * w, 0);
        std::vector<std::array<int, 2>> cells;
        for (int dy = -r; dy <= r; ++dy) {
            int y = hoverY + dy;
            if (y < 0 || y >= world.size.y) continue;
            int half = int(std::sqrt(double(r * r - dy * dy)));
            for (int dx = -half; dx <= half; ++dx) {
                int x = hoverX + dx;
                if (x < 0 || x >= world.size.x) continue;
                mask[size_t(dy + r) * w + dx + r] = 1;
                cells.push_back({x, y});
            }
        }
        auto inside = [&](int dx, int dy) {
            int mx = dx + r, my = dy + r;
            return mx >= 0 && my >= 0 && mx < w && my < w && mask[size_t(my) * w + mx];
        };
        float shown = std::max(1.f, cellPixels);
        auto border = erasing ? Theme::gold : Theme::text;
        border.a = 210;
        float th = std::max(1.f, 1.25f * scale);
        auto edge = [&](float ax, float ay, float bx, float by) {
            auto sa = ScreenOfCell(ax, ay);
            auto sb = ScreenOfCell(bx, by);
            auto mid = (sa + sb) * .5f;
            bool horizontal = std::abs(sb.y - sa.y) < .001f;
            if (horizontal) q.DrawRoundRect(mid, {std::abs(sb.x - sa.x) + th, th}, 0, border);
            else q.DrawRoundRect(mid, {th, std::abs(sb.y - sa.y) + th}, 0, border);
        };
        for (auto const& c : cells) {
            auto topLeft = ScreenOfCell(float(c[0]), float(c[1]));
            if (!erasing)
                q.DrawRoundRect(topLeft + xx::XY{cellPixels * .5f, cellPixels * .5f},
                                {std::max(1.f, cellPixels - .08f * cellPixels), std::max(1.f, cellPixels - .08f * cellPixels)},
                                0, tint);
            int lx = c[0] - hoverX, ly = c[1] - hoverY;
            float x0 = float(c[0]), y0 = float(c[1]), x1 = x0 + 1.f, y1 = y0 + 1.f;
            if (!inside(lx, ly - 1)) edge(x0, y0, x1, y0);
            if (!inside(lx + 1, ly)) edge(x1, y0, x1, y1);
            if (!inside(lx, ly + 1)) edge(x0, y1, x1, y1);
            if (!inside(lx - 1, ly)) edge(x0, y0, x0, y1);
        }
        (void)shown;
    }
    if (optionsBar) {
        auto min = optionsBar->worldMinXY;
        auto size = optionsBar->worldSize;
        q.DrawRoundRect(min, size, 0, {12, 23, 36, 242}, 0, {}, 0);
        float line = std::max(1.f, scale);
        q.DrawRoundRect({min.x, min.y + size.y - line}, {size.x, line}, 0, {56, 88, 112, 225}, 0, {}, 0);
    }
}

void SceneMapEditor::DrawOverlay() {
    if (!mapReady || !minimapPanel || !minimapTexture.texture) return;
    auto& q = game.Quad();
    float s = minimapPanel->worldScale.x;
    auto origin = minimapPanel->worldMinXY + xx::XY{mmPad * s, mmTitle * s};
    float size = mmMapSize * s;
    auto center = origin + xx::XY{size * .5f, size * .5f};
    q.Draw(&minimapTexture, minimapTexture.Rect(), center, .5f, size / float(mmSize));
    float worldW = float(world.size.x), worldH = float(world.size.y);
    float halfW = game.windowSize.x * .5f / cellPixels;
    float halfH = game.windowSize.y * .5f / cellPixels;
    float x0 = std::clamp(float(viewX - halfW) / worldW, 0.f, 1.f);
    float y0 = std::clamp(float(viewY - halfH) / worldH, 0.f, 1.f);
    float x1 = std::clamp(float(viewX + halfW) / worldW, 0.f, 1.f);
    float y1 = std::clamp(float(viewY + halfH) / worldH, 0.f, 1.f);
    xx::XY boxMin{origin.x + x0 * size, origin.y + y0 * size};
    xx::XY boxMax{origin.x + x1 * size, origin.y + y1 * size};
    xx::XY boxSize{std::max(6.f * s, boxMax.x - boxMin.x), std::max(4.f * s, boxMax.y - boxMin.y)};
    if (boxMin.x + boxSize.x > origin.x + size) boxMin.x = origin.x + size - boxSize.x;
    if (boxMin.y + boxSize.y > origin.y + size) boxMin.y = origin.y + size - boxSize.y;
    boxMin.x = std::max(origin.x, boxMin.x);
    boxMin.y = std::max(origin.y, boxMin.y);
    q.DrawRoundRect(boxMin + boxSize * .5f, boxSize, 0, {}, 1.5f * s, Theme::cyan);
}

bool SceneMapEditor::SaveMap() {
    if (!mapReady || !editSession.ready) return false;
    try {
        editSession.Save(true);
        dirty = false;
        UpdateStatus();
        return true;
    } catch (std::exception const& e) {
        game.CoutN(e.what());
        dialog.Show(game.theme, "保存失败", "请检查磁盘和目录权限，修改内容已保留。");
        return false;
    }
}

void SceneMapEditor::OnEscape() {
    if (!mapReady) {
        if (loadFailed) SwitchTo<SceneMapManager>();
        return;
    }
    auto leave = [this] {
        try { editSession.Discard(); } catch (std::exception const& e) { game.CoutN(e.what()); }
        dirty = false;
        SwitchTo<SceneMapManager>();
    };
    if (!dirty) {
        leave();
        return;
    }
    dialog.ShowChoices(game.theme, "未保存的修改", "这张地图有未保存的修改，是否保存？",
                       "保存", [this, leave] {
                           if (SaveMap()) leave();
                       },
                       "放弃修改", leave,
                       "取消");
}

} // namespace terra_star
