#include "ui_dialog.h"

namespace terra_star {

void Dialog::Show(Theme const& theme, std::string_view title, std::string_view message,
                  std::string_view accept, std::function<void()> action) {
    assert(!root);
    accepted = discarded = dismissed = false;
    onAccept = std::move(action);
    onDiscard = {};
    root.Emplace()->InitRoot();
    Resize();
    auto& panel = theme.Panel(*root, {}, {540,220});
    Theme::Label(panel, {270,46}, title, 26, Theme::gold, .5f);
    Theme::Label(panel, {270,98}, message, 18, Theme::text, .5f);
    if (onAccept) {
        theme.Button(panel, {182,166}, {154,44}, "取消").onClicked = [this] { dismissed = true; };
    }
    theme.Button(panel, {onAccept ? 358.f : 270.f,166}, {154,44}, accept, true).onClicked = [this] { accepted = true; };
    xx::GameBase::instance->PushUIModal(root);
}

void Dialog::ShowChoices(Theme const& theme, std::string_view title, std::string_view message,
                         std::string_view confirm, std::function<void()> confirmAction,
                         std::string_view discard, std::function<void()> discardAction,
                         std::string_view cancel) {
    assert(!root);
    accepted = discarded = dismissed = false;
    onAccept = std::move(confirmAction);
    onDiscard = std::move(discardAction);
    root.Emplace()->InitRoot();
    Resize();
    auto& panel = theme.Panel(*root, {}, {600, 226});
    Theme::Label(panel, {300, 46}, title, 26, Theme::gold, .5f);
    Theme::Label(panel, {300, 100}, message, 18, Theme::text, .5f);
    theme.Button(panel, {116, 166}, {168, 44}, confirm, true).onClicked = [this] { accepted = true; };
    theme.Button(panel, {300, 166}, {168, 44}, discard).onClicked = [this] { discarded = true; };
    theme.Button(panel, {484, 166}, {168, 44}, cancel).onClicked = [this] { dismissed = true; };
    xx::GameBase::instance->PushUIModal(root);
}

void Dialog::Update(bool escape) {
    if (!escape && !dismissed && !discarded && !accepted) return;
    // Dispatch only after the input callback has returned and focus is released.
    xx::GameBase::instance->RemoveUIModal(root.pointer);
    root.Reset();
    auto confirm = std::move(onAccept);
    auto discard = std::move(onDiscard);
    onDiscard = {};
    if (escape || dismissed) return;
    if (accepted && confirm) confirm();
    else if (discarded && discard) discard();
}

void Dialog::Resize() {
    auto window = xx::GameBase::instance->windowSize;
    if (root) root->Resize(window*.5f, Theme::Scale(window));
}

void Dialog::Draw() const {
    auto& g = *xx::GameBase::instance;
    g.Quad().DrawRoundRect({}, g.windowSize, 0, {0,0,0,164}, 0, {}, 0);
    g.DrawNode(root);
}

} // namespace terra_star
