#include "xx_ui_taskbar.h"
#include "xx_ui_window.h"

namespace xx {
    namespace {
        void UITaskBarAppendRect(std::vector<Shader_QuadData>& out, XY position, XY size, RGBA8 color, float alpha, float angle = 0.f) {
            auto& frame = GameBase::instance->whiteTex;
            if (!frame.tex || size.x <= 0.f || size.y <= 0.f) return;
            color.a = uint8_t(color.a * std::clamp(alpha, 0.f, 1.f));
            // The default UI blend uses premultiplied alpha.
            color.r = uint8_t(uint32_t(color.r) * color.a / 255);
            color.g = uint8_t(uint32_t(color.g) * color.a / 255);
            color.b = uint8_t(uint32_t(color.b) * color.a / 255);
            Shader_QuadData d;
            d.Fill(frame.uvRect, position, size / XY{ float(frame.uvRect.w), float(frame.uvRect.h) }, angle, color);
            out.push_back(d);
        }
        void UITaskBarAppendRound(std::vector<Shader_QuadData>& out, Node const& node, XY pos, XY size, RGBA8 color, float opacity, float radius = 4.f) {
            radius = std::min(radius, std::min(size.x, size.y) * .5f);
            auto rect = [&](XY p, XY s) { UITaskBarAppendRect(out, node.trans()(p), s * node.worldScale, color, opacity); };
            if (radius <= 0.f) { rect(pos, size); return; }
            rect(pos + XY{ 0, radius }, { size.x, size.y - radius * 2 });
            constexpr int32_t steps = 4;
            for (int32_t i = 0; i < steps; ++i) {
                auto y = radius * (i + .5f) / steps;
                auto inset = radius - std::sqrt(std::max(0.f, radius * radius - (radius - y) * (radius - y)));
                auto strip = XY{ size.x - inset * 2, radius / steps };
                rect(pos + XY{ inset, radius * i / steps }, strip);
                rect(pos + XY{ inset, size.y - radius * (i + 1) / steps }, strip);
            }
        }
        void UITaskBarFlush(std::vector<Shader_QuadData> const& quads, QuadAnchorMode anchorMode = QuadAnchorMode::TopLeft) {
            if (quads.empty()) return;
            auto& g = *GameBase::instance;
            auto whiteTex = g.whiteTex.tex;
            if (!whiteTex) return;
            auto dst = g.Quad().Alloc(whiteTex, int32_t(quads.size()), QuadMode::Normal, anchorMode);
            std::copy_n(quads.data(), quads.size(), dst);
        }
        bool UITaskBarAttached(Node const* node) {
            for (; node; node = node->parent.TryGetPointer()) {
                if (!node->IsShown() || !node->enabled) return false;
                if (node->isUIRoot) return true;
            }
            return false;
        }
    }

    TaskBar::TaskBar() = default;
    TaskBar::TaskButton::TaskButton() = default;
    TaskBar::TaskButton::~TaskButton() = default;
    TaskBar::~TaskBar() { destroying = true; DetachWindows(); }

    TaskBar& TaskBar::Init(int64_t z_, TaskBarDefaults const& defaults_) {
        assert(children.Empty());
        style = defaults_;
        onStateChanged = defaults_.onStateChanged;
        lastState = UIState::Unknown;
        z = z_;
        anchor = {};
        auto start = Make<StartButton>();
        start->Init(z + 1, {}, {}, {});
        start->onClicked = [] {};
        for (int32_t direction : { -1, 1 }) {
            auto button = Make<PageButton>();
            button->direction = direction;
            button->Init(z + 1, {}, {}, {});
            auto weak = WeakFromThis(this);
            button->onClicked = [weak, direction] { if (auto bar = weak.Lock()) bar->ScrollPage(direction); };
        }
        initialized = true;
        // SetTaskBar may be called before this control is initialized.
        auto pending = std::move(entries);
        entries.clear();
        for (auto const& entry : pending) if (auto window = entry.window.Lock()) RegisterWindow(window.pointer);
        RefreshLayout();
        TryRegisterAutoUpdate();
        TryRegisterLayoutUpdate();
        return *this;
    }

    bool TaskBar::IsManaged(Window const* window_) const {
        return window_ && !window_->IsClosed() && window_->parent
            && window_->GetTaskBar().TryGetPointer() == this;
    }

    TaskBar& TaskBar::SetDockEdge(DockEdge edge_) {
        if (dockEdge == edge_) return *this;
        dockEdge = edge_;
        firstVisible = 0;
        if (initialized && parent && !destroying) Update();
        return *this;
    }

    TaskBar& TaskBar::SetDefaults(TaskBarDefaults const& defaults_) {
        style = defaults_;
        onStateChanged = defaults_.onStateChanged;
        lastState = UIState::Unknown;
        RefreshLayout();
        return *this;
    }

    void TaskBar::RegisterWindow(Window* window_) {
        if (destroying || !IsManaged(window_)) return;
        for (auto const& entry : entries) if (entry.window.TryGetPointer() == window_) return;
        Entry entry;
        entry.window = WeakFromThis(window_);
        if (initialized) {
            auto button = Make<TaskButton>();
            button->window = entry.window;
            button->Init(z + 1, {}, {}, {});
            button->visible = false;
            auto weakBar = WeakFromThis(this);
            auto weakWindow = entry.window;
            button->onClicked = [weakBar, weakWindow] {
                auto bar = weakBar.Lock();
                auto window = weakWindow.Lock();
                if (bar && window) bar->ActivateWindow(window.pointer);
            };
            entry.button = button;
        }
        entries.push_back(std::move(entry));
        layoutDirty = true;
    }

    void TaskBar::UnregisterWindow(Window* window_) {
        for (auto it = entries.begin(); it != entries.end();) {
            if (it->window.TryGetPointer() != window_) { ++it; continue; }
            if (auto button = it->button.Lock(); button && button->parent) button->SwapRemove();
            it = entries.erase(it);
            layoutDirty = true;
        }
        // May be called during parent/Window destruction. Defer layout until update.
    }

    void TaskBar::Prune() {
        size_t kept{};
        for (size_t i = 0; i < entries.size(); ++i) {
            if (IsManaged(entries[i].window.TryGetPointer())) {
                if (kept != i) entries[kept] = std::move(entries[i]);
                ++kept;
            }
            else {
                if (auto button = entries[i].button.Lock(); button && button->parent) button->SwapRemove();
                layoutDirty = true;
            }
        }
        entries.resize(kept);
    }

    size_t TaskBar::GetWindowCount() const {
        size_t count{};
        for (auto const& entry : entries) if (IsManaged(entry.window.TryGetPointer())) ++count;
        return count;
    }

    TaskBar::TaskButton* TaskBar::FindButton(Window const* window_) const {
        if (!IsManaged(window_)) return {};
        for (auto const& entry : entries) if (entry.window.TryGetPointer() == window_) return entry.button.TryGetPointer();
        return {};
    }

    Window* TaskBar::GetActiveWindow() const {
        for (auto const& entry : entries) {
            auto window = entry.window.TryGetPointer();
            if (IsManaged(window) && window->IsActive()) return window;
        }
        return {};
    }

    void TaskBar::NotifyWindowChanged(Window* window_) {
        if (destroying || refreshing) return;
        layoutDirty = true;
        if (window_ && window_->IsActive()) revealWindow = WeakFromThis(window_);
    }

    void TaskBar::NotifyWindowRaised(Window* window_, int64_t maxZ_) {
        if (destroying) return;
        // z is read live by both hit testing and draw collection, so raising
        // the bar needs no transform or appearance updates on thousands of task buttons.
        if (maxZ_ < std::numeric_limits<int64_t>::max() - 3 && z <= maxZ_ + 1) {
            z = maxZ_ + 2;
            for (auto& child : children) if (child) child->z = z + 1;
            InvalidateViewDrawList();
        }
        layoutDirty = true;
        if (IsManaged(window_)) revealWindow = WeakFromThis(window_);
    }

    void TaskBar::ActivateWindow(Window* window_) {
        if (!IsManaged(window_) || !GameBase::instance->IsUIInputAllowed(this)
            || !window_->enabled || !UITaskBarAttached(window_->parent.TryGetPointer())) return;
        auto keepAlive = WeakFromThis(window_).Lock();
        if (window_->IsMinimized()) window_->Restore();
        else if (window_->IsActive()) window_->Minimize();
        else window_->BringToFront();
        EnsureLayout();
    }

    TaskBar::LayoutState TaskBar::CaptureLayoutState() const {
        auto& g = *GameBase::instance;
        auto p = parent.TryGetPointer();
        auto const& cfg = style;
        return { p, scissor.TryGetPointer(), g.worldMinXY, g.worldMaxXY,
            p ? p->worldScale : XY{}, p ? p->worldMinXY : XY{},
            scale, position, anchor, size, alpha, cfg.height, cfg.buttonSize,
            cfg.spacing, cfg.padding, z, enabled, visible, GetState(), dockEdge };
    }

    void TaskBar::CheckWindows() {
        Prune();
        // Public Node fields can change without a notification. Observe live
        // trees, but leave appearance, text and transforms alone on unchanged frames.
        auto maxZ = std::numeric_limits<int64_t>::min();
        bool hasWindow{};
        auto scan = [&](auto&& walk, Node const* node) -> void {
            if (!node || node->culled) return;
            hasWindow = true;
            maxZ = std::max(maxZ, node->z);
            for (auto const& child : node->children) if (child) walk(walk, child.pointer);
        };
        auto p = parent.TryGetPointer();
        if (p) for (auto const& child : p->children)
            if (child && child->IsBaseOf<Window>()) scan(scan, child.pointer);
        for (auto const& entry : entries) {
            auto window = entry.window.TryGetPointer();
            if (window->parent.TryGetPointer() != p) scan(scan, window);
            if (auto button = entry.button.TryGetPointer(); button && button->enabled != (enabled && window->enabled))
                layoutDirty = true;
        }
        if (hasWindow && maxZ < std::numeric_limits<int64_t>::max() - 3 && z <= maxZ + 1) {
            z = maxZ + 2;
            layoutDirty = true;
        }
    }

    void TaskBar::EnsureLayout() {
        if (layoutDirty || !hasLayoutState || !(CaptureLayoutState() == lastLayoutState)) RefreshLayout();
    }

    size_t TaskBar::GetFirstVisibleIndex() const {
        const_cast<TaskBar*>(this)->EnsureLayout();
        return firstVisible;
    }

    size_t TaskBar::GetVisibleWindowCount() const {
        const_cast<TaskBar*>(this)->EnsureLayout();
        return visibleCount;
    }

    std::pair<XY, XY> TaskBar::GetWorkAreaWorld() const {
        auto& g = *GameBase::instance;
        auto min = g.worldMinXY, max = g.worldMaxXY;
        if (!initialized || !IsShown() || !parent) return { min, max };
        for (auto p = parent.TryGetPointer(); p; p = p->parent.TryGetPointer()) if (!p->IsShown()) return { min, max };
        // Compute from the parent's current transform: a Window may be resized
        // before this bar is visited by FillTransRecursive.
        auto axisScale = IsVertical() ? std::abs(scale.x * parent->worldScale.x)
            : std::abs(scale.y * parent->worldScale.y);
        auto available = IsVertical() ? max.x - min.x : max.y - min.y;
        auto thickness = std::clamp(style.height * axisScale, 0.f, std::max(0.f, available));
        switch (dockEdge) {
        case DockEdge::Bottom: min.y += thickness; break;
        case DockEdge::Top: max.y -= thickness; break;
        case DockEdge::Left: min.x += thickness; break;
        case DockEdge::Right: max.x -= thickness; break;
        }
        return { min, max };
    }

    void TaskBar::ApplyLayout() {
        if (!initialized || refreshing || destroying) return;
        refreshing = true;
        ApplyUIState(*this, lastState, GetState());
        CheckWindows();
        layoutDirty = false;
        auto& g = *GameBase::instance;
        auto min = parent ? parent->ToLocalPos(g.worldMinXY) : g.worldMinXY;
        auto max = parent ? parent->ToLocalPos(g.worldMaxXY) : g.worldMaxXY;
        auto finish = [&] {
            lastLayoutState = CaptureLayoutState();
            hasLayoutState = true;
            refreshing = false;
        };
        if (scale.x == 0.f || scale.y == 0.f) { finish(); return; }
        auto const& cfg = style;
        auto vertical = IsVertical();
        anchor = {};
        position = min;
        size = { std::max(0.f, (max.x - min.x) / scale.x), std::max(0.f, (max.y - min.y) / scale.y) };
        if (vertical) size.x = std::min(std::max(0.f, cfg.height), size.x);
        else size.y = std::min(std::max(0.f, cfg.height), size.y);
        if (dockEdge == DockEdge::Top) position.y = max.y - size.y * scale.y;
        else if (dockEdge == DockEdge::Right) position.x = max.x - size.x * scale.x;
        auto length = vertical ? size.y : size.x;
        auto breadth = vertical ? size.x : size.y;
        if (length <= 0.f || breadth <= 0.f) {
            for (auto& child : children) if (child) child->visible = false;
            firstVisible = visibleCount = 0;
            finish();
            return;
        }
        auto padding = std::clamp(cfg.padding, 0.f, length * .1f);
        auto spacing = std::clamp(cfg.spacing, 0.f, length * .05f);
        auto extent = std::min({ std::max(1.f, cfg.buttonSize), std::max(1.f, breadth - 4.f),
            breadth, length - padding * 2.f });
        auto initialAvailable = std::max(0.f, length - padding * 2.f - extent - spacing);
        auto initialSlots = size_t(std::max(0.f, std::floor((initialAvailable + spacing) / (extent + spacing))));
        if (entries.size() > initialSlots) {
            // Even a narrow viewport must fit Start, both arrows and one task.
            extent = std::min(extent, (length - padding * 2.f - spacing * 3.f) * .25f);
        }
        auto cross = (breadth - extent) * .5f;
        auto place = [&](ButtonBase& button, float offset, bool shown) {
            button.z = z + 1;
            // Horizontal bars run left to right; vertical bars run top to bottom.
            button.position = vertical ? XY{ cross, length - offset - extent } : XY{ offset, cross };
            button.size = { extent, extent };
            button.visible = shown;
            button.alpha = alpha;
        };
        place(RefStartButton(), padding, size.x > 0 && size.y > 0);
        auto start = padding + extent + spacing;
        auto available = std::max(0.f, length - padding - start);
        auto slots = size_t(std::max(0.f, std::floor((available + spacing) / (extent + spacing))));
        auto overflow = entries.size() > slots;
        auto pageExtent = extent;
        if (overflow) {
            available = std::max(0.f, available - (pageExtent + spacing) * 2.f);
            slots = size_t(std::max(1.f, std::floor((available + spacing) / (extent + spacing))));
        }
        visibleCount = std::min(slots, entries.size());
        if (!overflow) firstVisible = 0;
        if (entries.empty()) firstVisible = 0;
        else if (firstVisible >= entries.size())
            firstVisible = visibleCount ? (entries.size() - 1) / visibleCount * visibleCount : 0;
        if (auto window = revealWindow.Lock(); window && visibleCount && window->IsActive()) {
            for (size_t i = 0; i < entries.size(); ++i) if (entries[i].window.TryGetPointer() == window.pointer) {
                if (i < firstVisible || i >= firstVisible + visibleCount) firstVisible = i / visibleCount * visibleCount;
                break;
            }
        }
        revealWindow.Reset();
        place(RefPreviousButton(), start, overflow);
        RefPreviousButton().enabled = enabled && firstVisible > 0;
        if (overflow) start += pageExtent + spacing;
        for (size_t i = 0; i < entries.size(); ++i) {
            if (auto button = entries[i].button.TryGetPointer()) {
                auto shown = i >= firstVisible && i < firstVisible + visibleCount;
                place(*button, start + (shown ? float(i - firstVisible) : 0.f) * (extent + spacing), shown);
                auto window = entries[i].window.TryGetPointer();
                button->enabled = enabled && window && window->enabled;
            }
        }
        place(RefNextButton(), length - padding - extent, overflow);
        RefNextButton().enabled = enabled && firstVisible + visibleCount < entries.size();
        finish();
    }

    void TaskBar::RefreshLayout() {
        if (!initialized || refreshing || destroying) return;
        FillTransRecursive();
    }

    void TaskBar::ScrollPage(int32_t direction_) {
        EnsureLayout();
        if (!initialized || !visibleCount) return;
        revealWindow.Reset();
        if (direction_ < 0) firstVisible -= std::min(firstVisible, visibleCount);
        else if (firstVisible + visibleCount < entries.size()) firstVisible += visibleCount;
        RefreshLayout();
    }

    void TaskBar::DetachWindows() {
        // Moving the registry also makes reentrant UnregisterWindow harmless.
        auto previous = std::move(entries);
        entries.clear();
        for (auto& entry : previous) {
            if (auto window = entry.window.Lock(); window && window->GetTaskBar().TryGetPointer() == this) {
                if (destroying) window->DetachDestroyedTaskBar(this);
                else window->SetTaskBar({});
            }
            if (auto button = entry.button.Lock(); button && button->parent) button->SwapRemove();
        }
    }

    int32_t TaskBar::Update() {
        if (!parent) { DetachWindows(); return 1; }
        CheckWindows();
        EnsureLayout();
        auto work = GetWorkAreaWorld();
        if (!hasWorkArea || work.first != lastWorkMin || work.second != lastWorkMax) {
            hasWorkArea = true;
            lastWorkMin = work.first;
            lastWorkMax = work.second;
            std::vector<Weak<Window>> windows;
            for (auto const& entry : entries) windows.push_back(entry.window);
            for (auto const& weak : windows)
                if (auto window = weak.Lock(); IsManaged(window.pointer) && window->IsMaximized()) window->RefreshLayout();
        }
        return 0;
    }

    void TaskBar::UpdateLayout() {
        if (!parent || !IsShown()) return;
        auto& g = *GameBase::instance;
        auto allowed = g.IsUIInputAllowed(this);
        auto changed = inputAllowed != allowed;
        if (changed) {
            inputAllowed = allowed;
            RefStartButton().RebuildDrawCache();
            RefPreviousButton().RebuildDrawCache();
            RefNextButton().RebuildDrawCache();
        }
        // Visible tasks usually share one window parent. Resolve the highest
        // eligible z once, including unmanaged siblings and ties.
        std::optional<int64_t> top;
        auto eligible = [&](Window* w) {
            return !w->IsClosed() && !w->IsMinimized() && w->IsShown() && g.IsUIInputAllowed(w);
        };
        auto end = std::min(entries.size(), firstVisible + visibleCount);
        for (auto i = firstVisible; i < end; ++i) {
            auto button = entries[i].button.TryGetPointer();
            if (!button) continue;
            if (changed) button->RebuildDrawCache();
            button->active = false;
            auto w = entries[i].window.TryGetPointer();
            if (!w || !eligible(w)) continue;
            if (w->parent != parent) {
                button->active = w->IsActive();
                continue;
            }
            if (!top) {
                top = w->z;
                for (auto& child : parent->children) {
                    if (child && child->z > *top && child->IsBaseOf<Window>()
                        && eligible(static_cast<Window*>(child.pointer))) top = child->z;
                }
            }
            button->active = w->z == *top;
        }
    }

    void TaskBar::TransUpdate() {
        MouseEventHandlerNode::TransUpdate();
        inputAllowed = GameBase::instance->IsUIInputAllowed(this);
        backgroundQuads.clear();
        auto const& cfg = style;
        UITaskBarAppendRect(backgroundQuads, worldMinXY, worldSize, cfg.backgroundColor, alpha);
        XY borderPosition{}, borderSize{ size.x, std::min(1.f, size.y) };
        switch (dockEdge) {
        case DockEdge::Bottom: borderPosition.y = size.y - borderSize.y; break;
        case DockEdge::Top: break;
        case DockEdge::Left:
            borderSize = { std::min(1.f, size.x), size.y };
            borderPosition.x = size.x - borderSize.x;
            break;
        case DockEdge::Right: borderSize = { std::min(1.f, size.x), size.y }; break;
        }
        UITaskBarAppendRect(backgroundQuads, trans()(borderPosition), borderSize * worldScale, cfg.borderColor, alpha);
    }

    void TaskBar::Draw() {
        UITaskBarFlush(backgroundQuads);
    }

    void TaskBar::StartButton::RebuildDrawCache() {
        hoverQuads.clear();
        iconQuads.clear();
        if (!parent) return;
        auto const& cfg = static_cast<TaskBar*>(parent.GetPointer())->style;
        auto allowed = GameBase::instance->IsUIInputAllowed(this);
        auto opacity = alpha * (allowed && enabled ? 1.f : .45f);
        UITaskBarAppendRound(hoverQuads, *this, {}, size, cfg.hoverColor, opacity);
        auto extent = std::min(cfg.iconSize, std::min(size.x, size.y) - 8.f);
        auto origin = (size - extent) * .5f;
        auto pane = (extent - 2.f) * .5f;
        for (int32_t y = 0; y < 2; ++y) for (int32_t x = 0; x < 2; ++x)
            UITaskBarAppendRect(iconQuads, trans()(origin + XY{ x * (pane + 2), y * (pane + 2) }), XY{ pane, pane } * worldScale, cfg.accentColor, opacity);
    }

    void TaskBar::StartButton::Draw() {
        if (!parent) return;
        auto allowed = static_cast<TaskBar*>(parent.GetPointer())->inputAllowed;
        if (allowed && enabled && (focused || hovered)) UITaskBarFlush(hoverQuads);
        UITaskBarFlush(iconQuads);
    }

    std::string_view TaskBar::TaskButton::GetTitle() const {
        auto w = window.TryGetPointer();
        return w ? w->GetTitle() : std::string_view{};
    }

    void TaskBar::TaskButton::RebuildDrawCache() {
        hoverQuads.clear();
        activeQuads.clear();
        bodyQuads.clear();
        indicatorActiveQuads.clear();
        indicatorInactiveQuads.clear();
        iconTex.Reset();
        auto w = window.TryGetPointer();
        if (!w || w->IsClosed() || !parent) return;
        auto const& cfg = static_cast<TaskBar*>(parent.GetPointer())->style;
        auto& g = *GameBase::instance;
        auto allowed = g.IsUIInputAllowed(this);
        auto opacity = alpha * (allowed && enabled ? 1.f : .45f);
        UITaskBarAppendRound(hoverQuads, *this, {}, size, cfg.hoverColor, opacity);
        UITaskBarAppendRound(activeQuads, *this, {}, size, cfg.activeColor, opacity);
        auto extent = std::max(1.f, std::min(cfg.iconSize, std::min(size.x, size.y) - 10.f));
        auto center = size * .5f + XY{ 0, 1 };
        auto const& icon = w->GetIcon();
        if (icon.tex && icon.uvRect.w > 0 && icon.uvRect.h > 0) {
            auto iconSize = XY{ float(icon.uvRect.w), float(icon.uvRect.h) };
            auto factor = extent / std::max(iconSize.x, iconSize.y);
            auto tint = uint8_t(255 * std::clamp(opacity, 0.f, 1.f));
            iconTex = icon.tex;
            iconTexQuad.Fill(icon.uvRect, trans()(center), XY{ factor, factor } * worldScale, 0.f, RGBA8{ tint, tint, tint, tint });
        }
        else {
            auto origin = center - XY{ extent, extent * .8f } * .5f;
            UITaskBarAppendRound(bodyQuads, *this, origin, { extent, extent * .8f }, cfg.iconColor, opacity, 2);
            UITaskBarAppendRect(bodyQuads, trans()(origin + XY{ 2, 2 }), XY{ extent - 4, extent * .8f - 7 } * worldScale, cfg.backgroundColor, opacity);
            UITaskBarAppendRect(bodyQuads, trans()(origin + XY{ 3, extent * .8f - 4 }), XY{ extent - 6, 2 } * worldScale, cfg.accentColor, opacity);
        }
        auto edge = static_cast<TaskBar*>(parent.TryGetPointer())->GetDockEdge();
        auto indOpacity = opacity * (w->IsMinimized() ? .6f : 1.f);
        auto buildIndicator = [&](std::vector<Shader_QuadData>& dst, float widthFactor, RGBA8 color) {
            auto lineWidth = extent * widthFactor;
            XY linePosition{ (size.x - lineWidth) * .5f, 1 }, lineSize{ lineWidth, 3 };
            if (edge == DockEdge::Top) linePosition.y = size.y - 4;
            else if (edge == DockEdge::Left || edge == DockEdge::Right) {
                linePosition = { edge == DockEdge::Left ? 1.f : size.x - 4, (size.y - lineWidth) * .5f };
                lineSize = { 3, lineWidth };
            }
            UITaskBarAppendRound(dst, *this, linePosition, lineSize, color, indOpacity, 1.5f);
        };
        buildIndicator(indicatorActiveQuads, .7f, cfg.accentColor);
        buildIndicator(indicatorInactiveQuads, .25f, cfg.inactiveIndicatorColor);
    }

    void TaskBar::TaskButton::Draw() {
        auto w = window.TryGetPointer();
        if (!w || w->IsClosed() || !parent) return;
        auto& g = *GameBase::instance;
        auto allowed = static_cast<TaskBar*>(parent.GetPointer())->inputAllowed;
        if (active) UITaskBarFlush(activeQuads);
        else if (allowed && enabled && (focused || hovered)) UITaskBarFlush(hoverQuads);
        if (iconTex) *g.Quad().Alloc(iconTex, 1, QuadMode::Normal, QuadAnchorMode::Center) = iconTexQuad;
        else UITaskBarFlush(bodyQuads);
        UITaskBarFlush(active ? indicatorActiveQuads : indicatorInactiveQuads);
    }

    void TaskBar::PageButton::RebuildDrawCache() {
        hoverQuads.clear();
        iconQuads.clear();
        if (!parent) return;
        auto const& cfg = static_cast<TaskBar*>(parent.GetPointer())->style;
        auto allowed = GameBase::instance->IsUIInputAllowed(this);
        auto opacity = alpha * (allowed && enabled ? 1.f : .35f);
        UITaskBarAppendRound(hoverQuads, *this, {}, size, cfg.hoverColor, opacity);
        auto center = size * .5f;
        auto angle = .785398163f * direction;
        auto vertical = static_cast<TaskBar*>(parent.TryGetPointer())->IsVertical();
        auto rotation = vertical ? -1.570796327f : 0.f;
        auto offset = vertical ? XY{ 3, 0 } : XY{ 0, 3 };
        UITaskBarAppendRect(iconQuads, trans()(center + offset), XY{ 9, 2 } * worldScale, cfg.iconColor, opacity, -angle + rotation);
        UITaskBarAppendRect(iconQuads, trans()(center - offset), XY{ 9, 2 } * worldScale, cfg.iconColor, opacity, angle + rotation);
    }

    void TaskBar::PageButton::Draw() {
        if (!parent) return;
        auto allowed = static_cast<TaskBar*>(parent.GetPointer())->inputAllowed;
        if (allowed && enabled && (focused || hovered)) UITaskBarFlush(hoverQuads);
        UITaskBarFlush(iconQuads, QuadAnchorMode::Center);
    }
}
