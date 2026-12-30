#pragma once
#include "xx_ui_labelbutton.h"
#include "xx_ui_slider.h"

namespace terra_star {

struct Theme {
    static constexpr xx::RGBA8 text{226,243,255,255}, muted{152,185,209,255};
    static constexpr xx::RGBA8 cyan{91,222,250,255}, gold{255,199,100,255};
    xx::LabelButtonDefaults primary;
    xx::SliderDefaults drill;
    xx::S9Cfg panel;

    void Init(xx::GameBase& game);
    static float Scale(xx::XY window);
    static xx::Shared<xx::Label> Label(xx::Node& parent, xx::XY pos, std::string_view title,
                                      float size = 17, xx::RGBA8 color = text, xx::XY anchor = {0,.5f});
    xx::LabelButton& Button(xx::Node& parent, xx::XY center, xx::XY size, std::string_view title,
                            bool accent = false, float fontSize = 18) const;
    xx::Node& Panel(xx::Node& parent, xx::XY center, xx::XY size) const;
};

} // namespace terra_star
