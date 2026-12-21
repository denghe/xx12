#include "xx_ui_window.h"
#include <algorithm>
#include <utility>

namespace xx {
    namespace {
        void UIWindowZRange(Node& node, int64_t& min, int64_t& max) {
            min = std::min(min, node.z);
            max = std::max(max, node.z);
            for (auto& c : node.children) UIWindowZRange(*c, min, max);
        }
        void UIWindowShiftZ(Node& node, uint64_t delta) {
            // Unsigned offsets also cover valid shifts larger than INT64_MAX.
            node.z = std::bit_cast<int64_t>(uint64_t(node.z) + delta);
            for (auto& c : node.children) UIWindowShiftZ(*c, delta);
        }
    }

    void Node::RegisterWindowParent() {
        auto& parents = GameBase::instance->uiWindowParents;
        for (auto& p : parents) if (p.TryGetPointer() == this) return;
        parents.Emplace(WeakFromThis(this));
    }

    bool Node::UpdateWindowCulling() {
        auto higher = [](Window const* a, Window const* b) {
            return a->z != b->z ? a->z > b->z : a->indexAtParentChildren > b->indexAtParentChildren;
        };
        auto& modals = GameBase::instance->uiModalStack;
        auto eligible = [&](Window const* w) {
            if (!w->visible || w->closed || w->IsMinimized() || w->modal || w->dragging) return false;
            // Culling a modal's ancestor would silently lift the modal input restriction.
            for (auto& scope : modals) {
                if (auto node = scope.TryGetPointer(); node && node->visible && node->enabled && w->Owns(node)) return false;
            }
            return true;
        };
        // Public z and visible can change without a notification. Check the two
        // sides of the cutoff in one pass, allocating only when it needs repair.
        Window* lowestShown{};
        Window* highestCulled{};
        uint32_t shown{};
        bool hasWindows{};
        for (auto& child : children) {
            if (!child || !child->IsBaseOf<Window>()) continue;
            hasWindows = true;
            auto w = static_cast<Window*>(child.pointer);
            if (!windowLimit || !eligible(w)) {
                if (w->culled) w->InvalidateViewDrawList();
                w->culled = false;
            } else if (w->culled) {
                if (!highestCulled || higher(w, highestCulled)) highestCulled = w;
            } else {
                ++shown;
                if (!lowestShown || higher(lowestShown, w)) lowestShown = w;
            }
        }
        auto needsPromotion = highestCulled && (shown < windowLimit || higher(highestCulled, lowestShown));
        if (shown > windowLimit || needsPromotion) {
            std::vector<Window*> windows;
            windows.reserve(children.len);
            for (auto& child : children) {
                if (!child || !child->IsBaseOf<Window>()) continue;
                auto w = static_cast<Window*>(child.pointer);
                if (eligible(w)) windows.push_back(w);
            }
            if (windows.size() > windowLimit)
                std::nth_element(windows.begin(), windows.begin() + windowLimit, windows.end(), higher);
            for (size_t i = 0; i < windows.size(); ++i) {
                if (windows[i]->culled != (i >= windowLimit)) windows[i]->InvalidateViewDrawList();
                windows[i]->culled = i >= windowLimit;
            }
        }
        return hasWindows;
    }

    Window& Window::Init(int64_t z_, XY position_, XY anchor_, XY size_, std::string_view title_,
        WindowDefaults const& defaults_, ScrollViewDefaults const& scrollDefaults_) {
        assert(children.Empty());
        z = z_;
        position = position_;
        anchor = anchor_;
        size = size_;
        title = title_;
        escHandler = true;
        FillTrans();
        Make<Label>();
        auto content = Make<ScrollView>();
        // The window already draws a background behind this viewport.
        auto contentDefaults = scrollDefaults_;
        contentDefaults.background = {};
        contentDefaults.backgroundPaddings = {};
        contentDefaults.onStateChanged = nullptr;
        content->Init(z + 1, {}, {}, 1, { 1, 1 }, { 1, 1 }, contentDefaults);
        content->SetInertiaEnabled(false);
        for (int32_t i = 0; i < 3; ++i) {
            auto button = Make<ChromeButton>();
            button->action = i;
            button->visible = chromeButtonsVisible[i];
            button->Init(z + 4, {}, {}, { defaults_.buttonWidth, defaults_.titleHeight });
            auto weak = WeakFromThis(this);
            button->onClicked = [weak, i] {
                if (auto w = weak.Lock()) {
                    if (i == 0) w->IsMinimized() ? w->Restore() : w->Minimize();
                    else if (i == 1) w->IsMaximized() ? w->Restore() : w->Maximize();
                    else w->Close();
                }
            };
        }
        initialized = true;
        SaveNormalBounds();
        SetDefaults(defaults_);
        if (auto bar = taskBar.Lock()) bar->RegisterWindow(this);
        return *this;
    }

    Window& Window::SetDefaults(WindowDefaults const& defaults_) {
        assert(initialized);
        chrome = defaults_;
        onStateChanged = defaults_.onStateChanged;
        lastState = UIState::Unknown;
        auto& label = RefTitle();
        label.anchor = { 0, .5f };
        label.txt.bmf = defaults_.font ? defaults_.font : GameBase::instance->uiDefaults.font;
        label.txt.fontSize = std::max(1.f, defaults_.fontSize);
        label.txt.color = defaults_.textColor;
        label.Clear();
        background.Set(defaults_.background.frame, defaults_.background.center, defaults_.background.textureScale, defaults_.background.color, defaults_.colorMult);
        RefreshLayout();
        return *this;
    }

    Window& Window::SetTitle(std::string_view title_) {
        title = title_;
        RefreshLayout();
        if (auto bar = taskBar.Lock()) bar->NotifyWindowChanged(this);
        return *this;
    }

    Window& Window::SetIcon(Frame icon_) {
        icon = std::move(icon_);
        if (auto bar = taskBar.Lock()) bar->NotifyWindowChanged(this);
        return *this;
    }

    Window& Window::SetChromeButtonsVisible(bool minimize_, bool maximize_, bool close_) {
        chromeButtonsVisible = { minimize_, maximize_, close_ };
        if (!initialized) return *this;
        auto& g = *GameBase::instance;
        for (int32_t i = 0; i < 3; ++i) {
            auto& button = At<ChromeButton>(2 + i);
            button.visible = chromeButtonsVisible[i];
            if (!button.visible) {
                button.LostFocus();
                button.SetToUIHandler(false);
                button.hovered = button.pressedInScissor = false;
                if (button.Owns(g.uiKeyboardHandler.TryGetPointer())) g.SetUIKeyboardHandler({});
            }
        }
        RefreshLayout();
        return *this;
    }

    Window& Window::SetTaskBar(Weak<TaskBar> taskBar_) {
        if (closed || taskBar.h == taskBar_.h) return *this;
        auto previous = taskBar.Lock();
        taskBar = std::move(taskBar_);
        if (previous) previous->UnregisterWindow(this);
        if (IsMinimized()) {
            if (taskBar) {
                ReleaseInput();
                visible = false;
                taskBarMinimized = true;
            }
            else if (taskBarMinimized) {
                visible = true;
                taskBarMinimized = false;
            }
        }
        if (initialized) {
            if (auto bar = taskBar.Lock()) bar->RegisterWindow(this);
            RefreshLayout();
        }
        return *this;
    }

    bool Window::IsActive() const {
        if (closed || IsMinimized() || !parent || !GameBase::instance->IsUIInputAllowed(this)) return false;
        for (auto& child : parent->children) {
            if (child && child.pointer != this && child->IsBaseOf<Window>()) {
                auto window = static_cast<Window*>(child.pointer);
                if (!window->closed && !window->IsMinimized() && window->z > z
                    && GameBase::instance->IsUIInputAllowed(window)) return false;
            }
        }
        return true;
    }

    void Window::DetachDestroyedTaskBar(TaskBar* taskBar_) {
        if (taskBar.TryGetPointer() != taskBar_) return;
        taskBar.Reset();
        if (taskBarMinimized) {
            visible = true;
            taskBarMinimized = false;
        }
        // Destruction may be walking the root's children. User resize callbacks
        // must run on the next normal update, after that walk has finished.
        if (initialized && IsMaximized() && !closed) {
            taskBarLayoutPending = true;
            TryRegisterAutoUpdate();
        }
    }

    void Window::SaveNormalBounds() {
        normalPosition = position;
        normalAnchor = anchor;
        normalSize = size;
    }

    void Window::ApplyLayout() {
        if (!initialized) return;
        ApplyUIState(*this, lastState, GetState());
        auto const& cfg = chrome;
        auto height = std::max(24.f, cfg.titleHeight);
        auto width = std::max(24.f, cfg.buttonWidth);
        auto paddings = cfg.contentPaddings;
        paddings.top = std::max(0.f, paddings.top);
        paddings.right = std::max(0.f, paddings.right);
        paddings.bottom = std::max(0.f, paddings.bottom);
        paddings.left = std::max(0.f, paddings.left);
        auto titlePaddings = cfg.titlePaddings;
        titlePaddings.top = std::clamp(titlePaddings.top, 0.f, height - 1.f);
        titlePaddings.right = std::max(0.f, titlePaddings.right);
        titlePaddings.bottom = std::clamp(titlePaddings.bottom, 0.f, height - titlePaddings.top - 1.f);
        titlePaddings.left = std::max(0.f, titlePaddings.left);
        int32_t buttonCount{};
        for (int32_t i = 2; i < 5; ++i) if (children[i]->visible) ++buttonCount;
        if (state == State::Maximized) {
            auto& g = *GameBase::instance;
            auto worldMin = g.worldMinXY, worldMax = g.worldMaxXY;
            if (auto bar = taskBar.Lock()) {
                auto area = bar->GetWorkAreaWorld();
                worldMin = area.first;
                worldMax = area.second;
            }
            auto min = parent ? parent->ToLocalPos(worldMin) : worldMin;
            auto max = parent ? parent->ToLocalPos(worldMax) : worldMax;
            size = (max - min) / scale;
            position = min + size * scale * anchor;
        }
        else {
            size.x = std::max({ size.x, width * buttonCount + std::max(100.f, titlePaddings.LeftRight() + 1.f),
                paddings.LeftRight() + 1.f });
            size.y = state == State::Minimized ? height : std::max(size.y, height + paddings.TopBottom() + 32.f);
        }
        auto& content = RefContent();
        content.visible = state != State::Minimized;
        content.position = { paddings.left, height + paddings.top };
        auto oldViewport = content.size;
        auto fitContent = content.children[0]->size == oldViewport;
        if (state != State::Minimized)
            content.size = { std::max(1.f, size.x - paddings.LeftRight()),
                std::max(1.f, size.y - height - paddings.TopBottom()) };
        content.z = z + 2;
        // Keep user controls and their individual visibility / enabled states intact.
        if (content.size != oldViewport) {
            if (fitContent) content.InitContentSize(content.size);
            else {
                content.CalcDragLimit(content.children[0]->size);
                content.UpdateContentPosition(content.children[0]->position);
            }
        }
        auto& label = RefTitle();
        auto titleTop = titlePaddings.top;
        auto titleInnerHeight = height - titlePaddings.TopBottom();
        label.z = z + 3;
        label.position = { titlePaddings.left, titleTop + titleInnerHeight * .5f };
        auto text = StringU8ToU32(title);
        auto available = std::max(0.f, size.x - width * buttonCount - titlePaddings.LeftRight() - 12.f);
        auto count = text.empty() || available <= 0.f ? 0 : Label::Calc(label.txt.fontSize, available, text, label.txt.bmf).len;
        auto shown = std::u32string_view(text).substr(0, count);
        if (label.txt.text != shown) {
            label.txt.text = shown;
            label.RebuildGlyphs();
        }
        auto right = size.x - titlePaddings.right;
        for (int32_t i = 2; i >= 0; --i) {
            auto& button = At<ChromeButton>(2 + i);
            if (button.visible) {
                right -= width;
                button.position = { right, titleTop };
            }
            button.size = { width, titleInnerHeight };
            button.z = z + 4;
        }
        RefMinimizeButton().enabled = !modal;
    }

    void Window::TransUpdate() {
        MouseEventHandlerNode::TransUpdate();
        background.SyncNode(worldMinXY, size, worldScale, alpha);
        if (modal) {
            auto& g = *GameBase::instance;
            auto color = chrome.modalShadeColor;
            color.a = uint8_t(color.a * std::clamp(alpha, 0.f, 1.f));
            if (g.whiteTex) modalShade.Fill(g.whiteTex, g.worldMinXY, g.windowSize / g.whiteTex.Size(), 0, color);
        }
        if (initialized && lastContentSize != RefContent().size) {
            lastContentSize = RefContent().size;
            onResized();
        }
    }

    void Window::RefreshLayout() { FillTransRecursive(); }

    void Window::BringToFront() {
        if (!parent || closed) return;
        // Only lift this window's culling. Hidden or disabled ancestors and
        // modal input restrictions still apply when activating a task.
        auto wasCulled = std::exchange(culled, false);
        if (!GameBase::instance->IsUIInputAllowed(this)) {
            culled = wasCulled;
            return;
        }
        if (wasCulled) InvalidateViewDrawList();
        auto min = z, max = z;
        UIWindowZRange(*this, min, max);
        int64_t otherMax = std::numeric_limits<int64_t>::min();
        bool found{}, hasOther{};
        for (auto& child : parent->children) {
            if (!child || !child->IsBaseOf<Window>()) continue;
            if (child.pointer == this) { found = true; continue; }
            auto childMin = child->z, childMax = child->z;
            UIWindowZRange(*child, childMin, childMax);
            otherMax = std::max(otherMax, childMax);
            hasOther = true;
        }
        if (!found) return;
        // Reserve room for built-in chrome/layout offsets and the TaskBar,
        // including when this is the only window or is already in front.
        constexpr int64_t upper = std::numeric_limits<int64_t>::max() - 16;
        auto needRaise = hasOther && min <= otherMax;
        auto needsPacking = max > upper || (needRaise && otherMax > upper - 16);
        uint64_t delta{};
        if (needRaise && !needsPacking) {
            delta = uint64_t(otherMax + 16) - uint64_t(min);
            needsPacking = delta > uint64_t(upper) - uint64_t(max);
        }
        if (needRaise || needsPacking) {
            if (!needsPacking) {
                UIWindowShiftZ(*this, delta);
                FillTransRecursive();
                min = max = z;
                UIWindowZRange(*this, min, max);
            }
            else {
                // Rare overflow recovery: preflight every range before changing
                // any window. Keep the existing order, with this window last.
                struct Range {
                    Window* window;
                    int64_t min, max;
                    uint64_t delta{};
                };
                std::vector<Range> windows;
                for (auto& child : parent->children) {
                    if (!child || !child->IsBaseOf<Window>() || child.pointer == this) continue;
                    auto lo = child->z, hi = child->z;
                    UIWindowZRange(*child, lo, hi);
                    windows.push_back({ static_cast<Window*>(child.pointer), lo, hi });
                }
                std::stable_sort(windows.begin(), windows.end(), [](auto const& a, auto const& b) {
                    return a.window->z < b.window->z;
                });
                windows.push_back({ this, min, max });
                constexpr int64_t lower = std::numeric_limits<int64_t>::min();
                constexpr uint64_t capacity = uint64_t(upper) - uint64_t(lower);
                uint64_t span{};
                auto next = z;
                bool first = true;
                for (auto const& range : windows) {
                    next = std::min(next, range.window->z);
                    uint64_t gap = first ? 0 : 16;
                    auto width = uint64_t(range.max) - uint64_t(range.min);
                    if (gap > capacity - span) return;
                    span += gap;
                    if (width > capacity - span) return; // No disjoint representation fits.
                    span += width;
                    first = false;
                }
                next = std::min(next, std::bit_cast<int64_t>(uint64_t(upper) - span));
                for (auto& range : windows) {
                    range.delta = uint64_t(next) - uint64_t(range.min);
                    if (&range != &windows.back())
                        next = std::bit_cast<int64_t>(uint64_t(next)
                            + (uint64_t(range.max) - uint64_t(range.min)) + 16);
                }
                otherMax = lower;
                for (auto const& range : windows) {
                    UIWindowShiftZ(*range.window, range.delta);
                    range.window->FillTransRecursive();
                    auto lo = range.window->z, hi = range.window->z;
                    UIWindowZRange(*range.window, lo, hi);
                    if (range.window == this) { min = lo; max = hi; }
                    else otherMax = std::max(otherMax, hi);
                }
            }
        }
        // Task bars remain usable even when windows and their content raise their z range.
        auto maxZ = std::max(max, otherMax);
        for (auto& child : parent->children) {
            if (child && child->IsBaseOf<TaskBar>()) static_cast<TaskBar*>(child.pointer)->NotifyWindowRaised(this, maxZ);
        }
        if (auto bar = taskBar.Lock(); bar && bar->parent.TryGetPointer() != parent.TryGetPointer())
            bar->NotifyWindowRaised(this, maxZ);
    }

    void Window::ReleaseInput() {
        auto& g = *GameBase::instance;
        if (Owns(g.uiKeyboardHandler.TryGetPointer())) g.SetUIKeyboardHandler({});
        if (auto handler = g.uiHandler.Lock(); Owns(handler.pointer)) {
            if (handler->IsBaseOf<InteractionNode>()) static_cast<InteractionNode*>(handler.pointer)->LostFocus();
            g.uiHandler.Reset();
        }
        dragging = false;
    }

    void Window::Minimize() {
        if (closed || modal || IsMinimized()) return;
        ReleaseInput();
        beforeMinimize = state;
        if (state == State::Normal) SaveNormalBounds();
        // The title bar stays at the same world position.
        position.y -= (size.y - std::max(24.f, chrome.titleHeight)) * scale.y * anchor.y;
        state = State::Minimized;
        if (taskBar) {
            visible = false;
            taskBarMinimized = true;
        }
        RefreshLayout();
        if (auto bar = taskBar.Lock()) bar->NotifyWindowChanged(this);
        else BringToFront();
    }

    void Window::Maximize() {
        if (closed || IsMaximized()) return;
        ReleaseInput();
        if (state == State::Normal) SaveNormalBounds();
        state = State::Maximized;
        if (taskBarMinimized) {
            visible = true;
            taskBarMinimized = false;
        }
        BringToFront();
        RefreshLayout();
        if (auto bar = taskBar.Lock()) bar->NotifyWindowChanged(this);
    }

    void Window::Restore() {
        if (closed || state == State::Normal) return;
        ReleaseInput();
        state = IsMinimized() ? beforeMinimize : State::Normal;
        if (taskBarMinimized) {
            visible = true;
            taskBarMinimized = false;
        }
        if (state == State::Normal) {
            position = normalPosition;
            anchor = normalAnchor;
            size = normalSize;
        }
        RefreshLayout();
        BringToFront();
        if (auto bar = taskBar.Lock()) bar->NotifyWindowChanged(this);
    }

    Window& Window::SetModal(bool modal_) {
        if (closed || modal == modal_) return *this;
        auto& g = *GameBase::instance;
        modal = modal_;
        if (modal) {
            // Raise before installing the input scope, then take keyboard / drag capture.
            BringToFront();
            g.PushUIModal(WeakFromThis((Node*)this));
            Maximize();
            BringToFront();
        }
        else g.RemoveUIModal(this);
        RefreshLayout();
        return *this;
    }

    void Window::Close() {
        if (closed) return;
        closed = true;
        auto keepAlive = WeakFromThis(this).Lock();
        ReleaseInput();
        if (modal) {
            modal = false;
            GameBase::instance->RemoveUIModal(this);
        }
        visible = false;
        escHandler = false;
        if (auto bar = taskBar.Lock()) bar->UnregisterWindow(this);
        taskBar.Reset();
        if (parent) SwapRemove();
        onClosed();
    }

    void Window::OnDescendantMouseDown() { BringToFront(); }

    int32_t Window::OnMouseDown(int32_t btnId_) {
        if (!enabled || !IsShown()) return 0;
        BringToFront();
        if (btnId_ == GLFW_MOUSE_BUTTON_LEFT && state != State::Maximized && !modal) {
            auto& g = *GameBase::instance;
            if (ToLocalPos(g.mousePos).y <= std::max(24.f, chrome.titleHeight)) {
                if (auto h = g.uiHandler.Lock(); h && h->IsBaseOf<InteractionNode>())
                    static_cast<InteractionNode*>(h.pointer)->LostFocus();
                dragging = true;
                dragMouse = ToParentLocalPos(g.mousePos);
                dragPosition = position;
                SetToUIHandler(true);
                TryRegisterAutoUpdate();
            }
        }
        return 1;
    }

    int32_t Window::OnMouseMove() { return 1; }

    int32_t Window::OnMouseUp(int32_t btnId_) {
        if (btnId_ == GLFW_MOUSE_BUTTON_LEFT && dragging) {
            // Apply the final pointer position even if there was no intervening update.
            auto nextPosition = dragPosition + ToParentLocalPos(GameBase::instance->mousePos) - dragMouse;
            if (IsMinimized()) normalPosition += nextPosition - position;
            position = nextPosition;
            dragging = false;
            SetToUIHandler(false);
            RefreshLayout();
        }
        return 1;
    }

    int32_t Window::Update() {
        if (taskBarLayoutPending) {
            taskBarLayoutPending = false;
            RefreshLayout();
        }
        if (!dragging) return 1;
        auto& g = *GameBase::instance;
        if (!g.mouse[GLFW_MOUSE_BUTTON_LEFT] || g.uiHandler.TryGetPointer() != this) {
            dragging = false;
            SetToUIHandler(false);
            return 1;
        }
        auto nextPosition = dragPosition + ToParentLocalPos(g.mousePos) - dragMouse;
        if (IsMinimized()) normalPosition += nextPosition - position;
        position = nextPosition;
        RefreshLayout();
        return 0;
    }

    void Window::HandleESC() { Close(); }
    Window::~Window() {
        closed = true;
        if (auto bar = taskBar.Lock()) bar->UnregisterWindow(this);
        GameBase::instance->RemoveUIModal(this);
    }

    void Window::Draw() {
        auto& g = *GameBase::instance;
        if (modal && g.whiteTex) *g.Quad().Alloc(g.whiteTex, 1, QuadMode::Normal, QuadAnchorMode::TopLeft) = modalShade;
        background.Draw();
    }

    void Window::ChromeButton::RebuildDrawCache() {
        hasHoverQuad = useGlyphQuad = false;
        glyphTex = {};
        iconQuadCount = 0;
        if (!parent) return;
        auto& g = *GameBase::instance;
        auto& white = g.whiteTex;
        auto& window = *static_cast<Window*>(parent.GetPointer());
        auto const& cfg = window.chrome;
        auto clampedAlpha = std::clamp(alpha, 0.f, 1.f);
        if (white.tex && worldSize.x > 0 && worldSize.y > 0) {
            auto hc = action == 2 ? cfg.closeHoverColor : cfg.buttonHoverColor;
            hc.a = uint8_t(hc.a * clampedAlpha);
            hoverQuad.Fill(white.uvRect, worldMinXY, worldSize / white.Size(), 0.f, hc);
            hasHoverQuad = true;
        }
        auto opacity = std::clamp(enabled ? alpha : alpha * .3f, 0.f, 1.f);
        auto const& frame = action == 0 ? (window.IsMinimized() ? cfg.restoreFrame : cfg.minimizeFrame)
            : action == 1 ? (window.IsMaximized() ? cfg.restoreFrame : cfg.maximizeFrame) : cfg.closeFrame;
        if (frame.tex && frame.uvRect.w > 0 && frame.uvRect.h > 0) {
            auto extent = frame.Size();
            auto factor = std::max(0.f, std::min({ 1.f, (size.x - 8.f) / extent.x, (size.y - 8.f) / extent.y }));
            auto tint = uint8_t(255 * opacity);
            glyphTex = frame.tex;
            glyphQuad.Fill(frame.uvRect, trans()(size * .5f), worldScale * factor, 0.f, RGBA8{ tint, tint, tint, tint });
            useGlyphQuad = true;
            return;
        }
        if (!white.tex) return;
        auto whiteSize = white.Size();
        auto color = cfg.textColor;
        color.a = uint8_t(color.a * opacity);
        iconAnchorMode = (action == 2) ? QuadAnchorMode::Center : QuadAnchorMode::TopLeft;
        auto addRect = [&](XY pos, XY rectSize, float angle = 0.f) {
            auto s = rectSize * worldScale;
            if (iconQuadCount >= 8 || s.x <= 0 || s.y <= 0) return;
            iconQuads[iconQuadCount++].Fill(white.uvRect, trans()(pos), s / whiteSize, angle, color);
        };
        auto center = size * .5f;
        if (action == 0) {
            addRect(center + XY{ -7, -1 }, { 14, 2 });
            if (window.IsMinimized()) addRect(center + XY{ -1, -7 }, { 2, 14 });
        }
        else if (action == 1) {
            auto box = [&](XY p) {
                addRect(p, { 14, 2 }); addRect(p + XY{ 0, 12 }, { 14, 2 });
                addRect(p, { 2, 14 }); addRect(p + XY{ 12, 0 }, { 2, 14 });
            };
            if (window.IsMaximized()) box(center + XY{ -4, -4 });
            box(center + XY{ -7, -7 });
        }
        else {
            addRect(center, { 18, 2 }, float(M_PI) * .25f);
            addRect(center, { 18, 2 }, -float(M_PI) * .25f);
        }
    }

    void Window::ChromeButton::Draw() {
        auto& g = *GameBase::instance;
        auto whiteTex = g.whiteTex.tex;
        if ((focused || hovered) && hasHoverQuad && whiteTex) {
            *g.Quad().Alloc(whiteTex, 1, QuadMode::Normal, QuadAnchorMode::TopLeft) = hoverQuad;
        }
        if (useGlyphQuad && glyphTex) {
            *g.Quad().Alloc(glyphTex, 1, QuadMode::Normal, QuadAnchorMode::Center) = glyphQuad;
            return;
        }
        if (iconQuadCount > 0 && whiteTex) {
            std::copy_n(iconQuads, iconQuadCount, g.Quad().Alloc(whiteTex, iconQuadCount, QuadMode::Normal, iconAnchorMode));
        }
    }
}
