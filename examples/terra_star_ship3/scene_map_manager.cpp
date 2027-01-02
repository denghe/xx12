#include "scene_map_manager.h"

#include "map_thumbnail.h"
#include "scene_map_editor.h"
#include "scene_menu.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <format>
#include <mutex>
#include <thread>

namespace terra_star {
namespace {

xx::Shared<xx::Label> AddText(xx::Node& parent, int64_t z, xx::XY pos, std::string_view text,
                              float size, xx::RGBA8 color, xx::XY anchor = {0, .5f}) {
    auto label = parent.Make<xx::Label>();
    label->Init(z, pos, anchor, size, color, 1.55f).SetText(text);
    return label;
}

constexpr float contentPad = 16.f;
constexpr float scrollGap = 28.f;
constexpr float cardGapX = 16.f, cardGapY = 18.f;
constexpr float cardLabelH = 62.f;
constexpr float minCardW = 260.f;

float CardHeight(float tileW) {
    return tileW + cardLabelH;
}

} // namespace

struct RenameInput final : xx::TextInput {
    std::function<void()> onEscape;
    int32_t OnKey(int32_t key, int32_t action, int32_t mods) override {
        if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) {
            if (onEscape) onEscape();
            return 1;
        }
        return xx::TextInput::OnKey(key, action, mods);
    }
};

struct SceneMapManager::ThumbnailLoader {
    struct Job {
        int id{};
        uint64_t generation{};
        std::filesystem::path path;
    };
    struct Result {
        int id{};
        uint64_t generation{};
        int size{};
        std::vector<uint8_t> pixels;
        bool hasContent{};
    };

    std::mutex mutex;
    std::condition_variable cv;
    std::deque<Job> jobs;
    std::deque<Result> results;
    std::atomic<bool> cancel{};
    bool stop{};
    std::thread worker;

    ThumbnailLoader() : worker([this] { Run(); }) {}
    ~ThumbnailLoader() { Stop(); }

    void Stop() {
        {
            std::lock_guard lock(mutex);
            stop = true;
            cancel = true;
            jobs.clear();
        }
        cv.notify_all();
        if (worker.joinable()) worker.join();
    }

    void Reset(std::vector<Job> next) {
        {
            std::lock_guard lock(mutex);
            jobs.assign(std::make_move_iterator(next.begin()), std::make_move_iterator(next.end()));
            results.clear();
        }
        cv.notify_all();
    }

    std::deque<Result> TakeResults() {
        std::lock_guard lock(mutex);
        return std::move(results);
    }

    void Run() {
        for (;;) {
            Job job;
            {
                std::unique_lock lock(mutex);
                cv.wait(lock, [this] { return stop || !jobs.empty(); });
                if (stop) return;
                job = std::move(jobs.front());
                jobs.pop_front();
            }
            Result result;
            result.id = job.id;
            result.generation = job.generation;
            try {
                auto thumb = LoadMapThumbnail(job.path, &cancel);
                result.size = thumb.size;
                result.hasContent = thumb.hasContent;
                result.pixels = std::move(thumb.pixels);
            } catch (...) {
                result.size = 0;
                result.hasContent = false;
            }
            {
                std::lock_guard lock(mutex);
                if (!stop) results.push_back(std::move(result));
            }
        }
    }
};

struct SceneMapManager::Tile final : xx::ButtonBase {
    int id{};
    uint64_t seed{};
    bool active{};
    bool thumbnailLoaded{};
    xx::Shared<xx::Label> statusLabel;
    xx::Shared<xx::Texture> thumbnail;

    void Draw() override {
        auto& q = xx::GameBase::instance->Quad();
        float s = worldScale.x;
        float tileW = worldSize.x / s;
        auto previewMin = worldMinXY;
        xx::XY previewSize{tileW * s, tileW * s};
        xx::RGBA8 border{};
        float borderPx{};
        if (selected) {
            border = Theme::gold;
            borderPx = 2.4f * s;
        } else if (active) {
            border = {91, 222, 250, 205};
            borderPx = 2.2f * s;
        } else if (focused) {
            border = {79, 140, 178, 195};
            borderPx = 1.5f * s;
        }
        q.DrawRoundRect(previewMin, previewSize, 0, {5, 14, 29, 255}, 0, {}, {0, 0});
        if (thumbnailLoaded) {
            if (thumbnail && thumbnail->texture) {
                auto* tex = thumbnail.pointer;
                auto center = previewMin + previewSize * .5f;
                q.Draw(tex, tex->Rect(), center, .5f, previewSize.x / float(tex->size.x));
            }
        } else {
            uint32_t h = uint32_t(seed) ^ uint32_t(seed >> 32) ^ uint32_t(id * 2654435761u);
            for (int i = 0; i < 40; ++i) {
                h = h * 1664525u + 1013904223u;
                float x = float(h & 0xFFFFu) / 65535.f;
                float y = float((h >> 16) & 0xFFFFu) / 65535.f;
                auto p = previewMin + xx::XY{(x * .94f + .03f) * previewSize.x, (y * .9f + .05f) * previewSize.y};
                float dot = (i % 5 == 0 ? 2.0f : 1.4f) * s;
                q.DrawRoundRect(p, {dot, dot}, 0, {175, 205, 235, uint8_t(90 + (h & 93u))});
            }
            for (int i = 0; i < 6; ++i) {
                h = h * 1664525u + 1013904223u;
                float fx = float((h >> 8) & 0xFFFFu) / 65535.f;
                float fy = float((h >> 24) & 0xFFu) / 255.f;
                float fr = float(h & 0xFFFFu) / 65535.f;
                float radius = (i == 0 ? .18f : .05f + .075f * fr) * previewSize.y;
                float margin = (i == 0 ? radius * 1.45f : radius) + 8.f * s;
                auto center = previewMin + xx::XY{
                    margin + fx * std::max(0.f, previewSize.x - margin * 2.f),
                    margin + fy * std::max(0.f, previewSize.y - margin * 2.f)};
                xx::RGBA8 planet{uint8_t(60 + (h & 95u)), uint8_t(120 + ((h >> 8) & 95u)),
                                 uint8_t(160 + ((h >> 16) & 80u)), 255};
                q.DrawRoundRect(center, {radius * 2, radius * 2}, radius, planet, 1.5f * s, {220, 236, 248, 185});
                q.DrawRoundRect(center, {radius * 1.25f, radius * .32f}, radius * .16f, {18, 38, 62, 160}, 0, {}, 0);
                if (i == 0)
                    q.DrawRing(center, radius * 1.34f, .86f, {190, 226, 246, 150}, 0, 0, .5f);
            }
        }
        if (borderPx > 0.f)
            q.DrawRoundRect(previewMin, previewSize, 0, {}, borderPx, border, {0, 0});
    }
};

void SceneMapManager::Init() {
    ReloadEntries();
    Layout();
    ResetClock();
}

void SceneMapManager::ReloadEntries() {
    entries = game.mapRepository.List();
    selectedId = game.mapRepository.ActiveId();
}

void SceneMapManager::CloseOverlay() {
    xx::GameBase::instance->SetUIKeyboardHandler({});
    if (overlay) xx::GameBase::instance->RemoveUIModal(overlay.pointer);
    overlay.Reset();
    overlayPanel = nullptr;
    renameInput = nullptr;
}

void SceneMapManager::OnEscape() {
    if (overlay) {
        CloseOverlay();
        return;
    }
    thumbnailLoader.reset();
    SwitchTo<SceneMenu>();
}

void SceneMapManager::OnMouseWheel(double, double steps) {
    if (overlay || !scroll || scroll->children.Empty()) return;
    scroll->UpdateContentPosition(scroll->children[0]->position + xx::XY{0, float(steps) * 96.f});
}

void SceneMapManager::Layout() {
    scale = Theme::Scale(game.windowSize);
    pageW = game.windowSize.x / scale;
    pageH = game.windowSize.y / scale;
    if (overlay) CloseOverlay();
    game.session.view.PrepareBackdrop(game.windowSize);
    BuildPage();
}

void SceneMapManager::UpdateCount() {
    if (!countLabel) return;
    auto active = game.mapRepository.Find(game.mapRepository.ActiveId());
    auto name = active ? active->name : MapRepository::Name(game.mapRepository.ActiveId());
    countLabel->SetText(std::format("共 {} 张地图  ·  默认进入：{}", entries.size(), name));
}

void SceneMapManager::BuildPage() {
    tiles.clear();
    scroll = nullptr;
    ui.Emplace()->InitRoot(scale);
    auto& root = *ui;

    constexpr float margin = 20, barTop = 20, barH = 72;
    float barW = pageW - margin * 2;
    auto& bar = game.theme.Panel(root, {pageW * .5f, barTop + barH * .5f}, {barW, barH});
    AddText(bar, 3, {28, 37}, "地图管理", 27, Theme::cyan);
    countLabel = AddText(bar, 3, {158, 39}, "", 15, Theme::muted);
    game.theme.Button(bar, {barW - 76, 36}, {112, 40}, "新建", true, 18).onClicked = [this] { pendingNew = true; };

    float scrollTop = barTop + barH + 14;
    float viewW = pageW - margin * 2;
    viewH = pageH - scrollTop - margin - 26;
    float usableW = std::max(1.f, viewW - contentPad * 2 - scrollGap);
    int columns = std::max(1, int((usableW + cardGapX) / (minCardW + cardGapX)));
    float tileW = (usableW - (columns - 1) * cardGapX) / columns;
    float tileH = CardHeight(tileW);
    float previewH = tileW;
    int rows = entries.empty() ? 0 : (int(entries.size()) + columns - 1) / columns;
    contentH = std::max(viewH, contentPad + rows * tileH
                               + std::max(0, rows - 1) * cardGapY + contentPad);

    auto& sv = *root.Make<xx::ScrollView>();
    scroll = &sv;
    sv.Init(10, {margin, scrollTop}, 0, 1, {viewW, viewH}, {viewW, contentH}, game.uiDefaults.scrollView);
    sv.SetMouseWheelSpeed(0);
    sv.SetHorizontalScrollBarEnabled(false);
    sv.SetVerticalScrollBarEnabled(true);
    auto& content = *sv.MakeContent<xx::Node>();
    content.Init(12, {}, 0, 1, {viewW, contentH});

    if (entries.empty()) {
        AddText(content, 12, {viewW * .5f, 72}, "暂无地图，点击右上角「新建」", 18, Theme::muted, {.5f, .5f});
    } else {
        int activeId = game.mapRepository.ActiveId();
        for (size_t i = 0; i < entries.size(); ++i) {
            int col = int(i) % columns;
            int row = int(i) / columns;
            float left = contentPad + col * (tileW + cardGapX);
            float top = contentPad + row * (tileH + cardGapY);
            auto const& entry = entries[i];
            auto& tile = *content.Make<Tile>();
            tile.id = entry.id;
            tile.seed = entry.seed;
            tile.active = entry.id == activeId;
            tile.selected = entry.id == selectedId;
            tile.Init(13, {left + tileW * .5f, top + tileH * .5f}, .5f, {tileW, tileH});
            tile.onClicked = [this, id = entry.id] { SelectTile(id); };
            tiles[entry.id] = &tile;
            tile.Make<xx::Label>()->Init(14, {tileW * .5f, previewH + 22}, {.5f, .5f}, 17, Theme::text, 1.45f)
                .SetText(entry.name);
            auto status = tile.Make<xx::Label>();
            auto text = tile.active ? std::string("默认地图") : std::string();
            status->Init(14, {tileW * .5f, previewH + 46}, {.5f, .5f}, 13, tile.active ? Theme::gold : Theme::muted, 1.4f)
                .SetText(text);
            tile.statusLabel = status;
        }
    }
    if (!entries.empty() && scroll && !scroll->children.Empty()) {
        auto it = std::find_if(entries.begin(), entries.end(),
                               [this](MapEntry const& entry) { return entry.id == selectedId; });
        if (it != entries.end()) {
            int row = int(it - entries.begin()) / columns;
            float bottom = contentPad + row * (tileH + cardGapY) + tileH;
            float y = bottom > viewH ? -(bottom - viewH + contentPad) : 0.f;
            y = std::clamp(y, -std::max(0.f, contentH - viewH), 0.f);
            if (y < 0.f) scroll->UpdateContentPosition({0, y});
        }
    }
    RequestThumbnails();
    UpdateCount();
    AddText(root, 12, {pageW * .5f, pageH - 18}, "单击地图打开操作菜单    Esc 返回", 14, Theme::muted, {.5f, .5f});
}

void SceneMapManager::RequestThumbnails() {
    if (!thumbnailLoader) thumbnailLoader = std::make_shared<ThumbnailLoader>();
    ++thumbnailGeneration;
    sessionThumbnailId = 0;
    std::vector<ThumbnailLoader::Job> jobs;
    if (!entries.empty()) {
        int activeId = game.mapRepository.ActiveId();
        auto add = [&](MapEntry const& entry) {
            if (entry.path == game.session.mapPath && (game.session.ready || game.session.Loading())) {
                sessionThumbnailId = entry.id;
                return;
            }
            jobs.push_back({entry.id, thumbnailGeneration, entry.path});
        };
        for (auto const& entry : entries)
            if (entry.id == activeId) add(entry);
        for (auto const& entry : entries)
            if (entry.id != activeId) add(entry);
    }
    thumbnailLoader->Reset(std::move(jobs));
}

void SceneMapManager::PollThumbnails() {
    if (!thumbnailLoader) return;
    auto results = thumbnailLoader->TakeResults();
    if (sessionThumbnailId) {
        try {
            if (game.session.Finish(false)) {
                auto thumb = MakeMapThumbnail(game.session.world);
                results.push_back({sessionThumbnailId, thumbnailGeneration, thumb.size,
                                   std::move(thumb.pixels), thumb.hasContent});
                sessionThumbnailId = 0;
            }
        } catch (std::exception const& e) {
            game.CoutN(e.what());
            results.push_back({std::exchange(sessionThumbnailId, 0), thumbnailGeneration});
        }
    }
    for (auto& result : results) {
        if (result.generation != thumbnailGeneration) continue;
        auto it = tiles.find(result.id);
        if (it == tiles.end() || !it->second) continue;
        auto& tile = *it->second;
        tile.thumbnailLoaded = true;
        tile.thumbnail.Reset();
        if (result.hasContent && result.size > 0
            && result.pixels.size() == size_t(result.size) * result.size * 4) {
            auto texture = xx::MakeShared<xx::Texture>();
            *texture = xx::LoadTexture(result.pixels.data(), result.size, result.size, xx::TextureFormat::RGBA8);
            texture->SetParm(xx::TextureFilter::Linear, xx::TextureWrap::Clamp);
            tile.thumbnail = std::move(texture);
        }
    }
}

void SceneMapManager::PrepareFrame(double) {
    PollThumbnails();
}

void SceneMapManager::RefreshTiles() {
    int activeId = game.mapRepository.ActiveId();
    for (auto& [tileId, tile] : tiles) {
        if (!tile) continue;
        tile->active = tileId == activeId;
        tile->selected = tileId == selectedId;
        if (tile->statusLabel) {
            tile->statusLabel->SetText(tile->active ? "默认地图" : "")
                              .SetColor(tile->active ? Theme::gold : Theme::muted);
        }
    }
    UpdateCount();
}

void SceneMapManager::SelectTile(int id) {
    selectedId = id;
    menuMouse = game.mousePos;
    pendingMenuId = id;
    for (auto& [tileId, tile] : tiles)
        if (tile) tile->selected = tileId == id;
}

void SceneMapManager::OpenTileMenu(int id) {
    auto entry = game.mapRepository.Find(id);
    if (!entry) return;
    CloseOverlay();
    overlay.Emplace()->InitRoot(scale);
    overlay->Resize(game.windowSize * .5f, scale);
    auto& backdrop = *overlay->Make<xx::ButtonBase>();
    backdrop.Init(1, {}, .5f, {pageW, pageH});
    backdrop.onClicked = [this] {
        if (!overlayPanel || !overlayPanel->PosInArea(game.mousePos)) pendingCloseOverlay = true;
    };
    constexpr float menuW = 176, menuH = 202, margin = 8, gap = 6;
    auto centerPx = game.windowSize * .5f;
    auto toLocal = [&](xx::XY p) { return (p - centerPx) / scale; };
    auto mouse = toLocal(menuMouse);
    float minLeft = -pageW * .5f + margin, maxLeft = pageW * .5f - margin - menuW;
    float minTop = -pageH * .5f + margin, maxTop = pageH * .5f - margin - menuH;
    float left = mouse.x + gap;
    if (left > maxLeft) left = mouse.x - gap - menuW;
    float top = mouse.y + gap;
    if (top > maxTop) top = mouse.y - gap - menuH;
    left = std::clamp(left, minLeft, maxLeft);
    top = std::clamp(top, minTop, maxTop);
    auto& panel = game.theme.Panel(*overlay, {left + menuW * .5f, top + menuH * .5f}, {menuW, menuH});
    overlayPanel = &panel;
    AddText(panel, 3, {16, 22}, entry->name, 15, Theme::muted);
    game.theme.Button(panel, {menuW * .5f, 60}, {144, 34}, "修改", false, 17).onClicked = [this, id] {
        pendingEditId = id;
    };
    game.theme.Button(panel, {menuW * .5f, 98}, {144, 34}, "改名", false, 17).onClicked = [this, id] {
        pendingRenameId = id;
    };
    game.theme.Button(panel, {menuW * .5f, 136}, {144, 34}, "设为默认", true, 17).onClicked = [this, id] {
        pendingDefaultId = id;
    };
    game.theme.Button(panel, {menuW * .5f, 174}, {144, 34}, "删除", false, 17).onClicked = [this, id] {
        pendingDeleteId = id;
    };
    xx::GameBase::instance->PushUIModal(overlay);
}

void SceneMapManager::OpenRenameDialog(int id) {
    auto entry = game.mapRepository.Find(id);
    if (!entry) return;
    CloseOverlay();
    renameText = entry->name;
    overlay.Emplace()->InitRoot(scale);
    overlay->Resize(game.windowSize * .5f, scale);
    auto& backdrop = *overlay->Make<xx::ButtonBase>();
    backdrop.Init(1, {}, .5f, {pageW, pageH});
    backdrop.onClicked = [this] {
        if (!overlayPanel || !overlayPanel->PosInArea(game.mousePos)) pendingCloseOverlay = true;
    };
    auto& panel = game.theme.Panel(*overlay, {}, {480, 246});
    overlayPanel = &panel;
    AddText(panel, 3, {30, 34}, "改名", 24, Theme::cyan);
    AddText(panel, 3, {450, 36}, MapRepository::Name(id), 15, Theme::muted, {1, .5f});
    auto input = panel.Make<RenameInput>();
    renameInput = input.pointer;
    input->Init(4, {30, 82}, 0, {420, 42}, 18, game.uiDefaults.textInput);
    input->SetMaxLength(24);
    input->SetPlaceholder("输入地图名称");
    input->SetText(renameText);
    input->onChanged = [this](std::string const& value) { renameText = value; };
    input->onSubmit = [this](std::string const&) { pendingRenameConfirm = true; };
    input->onEscape = [this] { pendingCloseOverlay = true; };
    AddText(panel, 3, {30, 140}, "留空则恢复默认名称（地图 #编号），最长 24 个字", 14, Theme::muted);
    game.theme.Button(panel, {148, 198}, {164, 44}, "取消", false, 18).onClicked = [this] {
        pendingCloseOverlay = true;
    };
    game.theme.Button(panel, {332, 198}, {164, 44}, "确认", true, 18).onClicked = [this] {
        pendingRenameConfirm = true;
    };
    xx::GameBase::instance->PushUIModal(overlay);
    if (renameInput) {
        renameInput->SetFocus();
        renameInput->SelectAll();
    }
}

void SceneMapManager::CreateNewMap() {
    try {
        auto entry = game.mapRepository.Create();
        ReloadEntries();
        selectedId = entry.id;
        BuildPage();
        if (scroll && !scroll->children.Empty())
            scroll->UpdateContentPosition({0, -std::max(0.f, contentH - viewH)});
    } catch (std::exception const& e) {
        game.CoutN(e.what());
        dialog.Show(game.theme, "新建失败", "无法写入地图索引，请检查磁盘和目录权限");
    }
}

void SceneMapManager::DeleteMap(int id) {
    auto entry = game.mapRepository.Find(id);
    if (!entry) {
        dialog.Show(game.theme, "删除失败", "找不到要删除的地图。");
        return;
    }
    if (game.mapRepository.List().size() <= 1) {
        dialog.Show(game.theme, "无法删除", "至少需要保留一张地图。");
        return;
    }
    thumbnailLoader.reset();
    try {
        if (game.session.mapPath == entry->path) game.session.Unload();
        if (!game.mapRepository.Remove(id)) {
            RequestThumbnails();
            dialog.Show(game.theme, "删除失败", "无法更新地图列表。");
            return;
        }
    } catch (std::exception const& e) {
        game.CoutN(e.what());
        RequestThumbnails();
        dialog.Show(game.theme, "删除失败", "请检查存档是否被占用、磁盘空间和目录权限。");
        return;
    }
    ReloadEntries();
    if (!game.mapRepository.Find(selectedId)) selectedId = game.mapRepository.ActiveId();
    BuildPage();
}

bool SceneMapManager::BeginFrame() {
    if (pendingCloseOverlay) {
        pendingCloseOverlay = false;
        CloseOverlay();
    }
    if (pendingNew) {
        pendingNew = false;
        CreateNewMap();
    }
    if (pendingMenuId) {
        int id = pendingMenuId;
        pendingMenuId = 0;
        OpenTileMenu(id);
    }
    if (pendingDefaultId) {
        int id = pendingDefaultId;
        pendingDefaultId = 0;
        try {
            if (game.mapRepository.SetActive(id)) {
                CloseOverlay();
                ReloadEntries();
                selectedId = id;
                RefreshTiles();
            }
        } catch (std::exception const& e) {
            game.CoutN(e.what());
            CloseOverlay();
            dialog.Show(game.theme, "切换失败", "无法写入地图索引，请检查磁盘和目录权限");
        }
    }
    if (pendingEditId) {
        int id = pendingEditId;
        pendingEditId = 0;
        CloseOverlay();
        game.mapId = id;
        thumbnailLoader.reset();
        SwitchTo<SceneMapEditor>();
        return false;
    }
    if (pendingRenameId) {
        int id = pendingRenameId;
        pendingRenameId = 0;
        CloseOverlay();
        OpenRenameDialog(id);
    }
    if (pendingDeleteId) {
        int id = pendingDeleteId;
        pendingDeleteId = 0;
        CloseOverlay();
        auto entry = game.mapRepository.Find(id);
        if (!entry) return true;
        if (game.mapRepository.List().size() <= 1) {
            dialog.Show(game.theme, "无法删除", "至少需要保留一张地图。");
            return true;
        }
        dialog.Show(game.theme, "删除地图？",
                    std::format("将删除 {} 及其存档，此操作不可撤销", entry->name), "删除",
                    [this, id] { DeleteMap(id); });
    }
    if (pendingRenameConfirm) {
        pendingRenameConfirm = false;
        int id = selectedId;
        auto name = renameText;
        CloseOverlay();
        try {
            game.mapRepository.Rename(id, name);
            ReloadEntries();
            selectedId = id;
            BuildPage();
        } catch (std::exception const& e) {
            game.CoutN(e.what());
            dialog.Show(game.theme, "改名失败", "无法写入地图索引，请检查磁盘和目录权限");
        }
    }
    return true;
}

void SceneMapManager::DrawContent() {
    game.session.view.DrawBackdrop();
}

void SceneMapManager::DrawOverlay() {
    if (!overlay) return;
    auto& g = *xx::GameBase::instance;
    g.Quad().DrawRoundRect({}, g.windowSize, 0, {0, 0, 0, uint8_t(120)}, 0, {}, 0);
    g.DrawNode(overlay);
}

} // namespace terra_star
