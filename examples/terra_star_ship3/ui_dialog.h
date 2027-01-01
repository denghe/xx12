#pragma once
#include "ui_theme.h"

namespace terra_star {

struct Dialog {
    explicit operator bool() const { return bool(root); }
    void Show(Theme const& theme, std::string_view title, std::string_view message,
              std::string_view accept = "确定", std::function<void()> action = {});
    // Three-way prompt; Esc or the cancel button dismisses without running either action.
    void ShowChoices(Theme const& theme, std::string_view title, std::string_view message,
                     std::string_view confirm, std::function<void()> confirmAction,
                     std::string_view discard, std::function<void()> discardAction,
                     std::string_view cancel);
    void Update(bool escape);
    void Resize();
    void Draw() const;

private:
    xx::Shared<xx::Node> root;
    std::function<void()> onAccept, onDiscard;
    bool accepted{}, discarded{}, dismissed{};
};

} // namespace terra_star
