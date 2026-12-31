#pragma once
#include "ui_theme.h"

namespace terra_star {

struct Dialog {
    explicit operator bool() const { return bool(root); }
    void Show(Theme const& theme, std::string_view title, std::string_view message,
              std::string_view accept = "确定", std::function<void()> action = {});
    void Update(bool escape);
    void Resize();
    void Draw() const;

private:
    xx::Shared<xx::Node> root;
    std::function<void()> onAccept;
    bool accepted{}, dismissed{};
};

} // namespace terra_star
