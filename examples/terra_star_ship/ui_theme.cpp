#include "ui_theme.h"
// FillSettings instantiates the state callback for every built-in control.
#include "xx_ui_link.h"
#include "xx_ui_checkbox.h"
#include "xx_ui_textinput.h"
#include "xx_ui_dropdownlist.h"
#include "xx_ui_scrollview.h"
#include "xx_ui_logview.h"
#include "xx_ui_colorpicker.h"

namespace terra_star {
namespace {
struct PanelNode : xx::Node {
    xx::S9 background;
    void TransUpdate() override { background.SyncNode(worldMinXY, size, worldScale, alpha); }
    void Draw() override { background.Draw(); }
};
}

void Theme::Init(xx::GameBase& game) {
    using namespace xx::literals;
    auto& defaults = game.uiDefaults;
    auto button = xx::MakeRoundedS9(32, 8, 1, 0x091f36_rgb, 0x346484_rgb);
    panel = xx::MakeRoundedS9(48, 16, 1, {5,16,32,245}, 0x315776_rgb);
    auto bar = xx::MakeRoundedS9(10, 2, 0, 0x35bedd_rgb, {});
    auto thumb = xx::MakeRoundedS9(20, 6, 1, 0xb7f4ff_rgb, 0x47c7ed_rgb);
    auto& white = game.whiteTex;
    defaults.FillSettings<1.f,1.35f,.45f>(defaults.font, text, button, {3,8,3,8},
        panel, bar, thumb, white, white, white, white);
    defaults.labelButton.onStateChanged = [](xx::LabelButton& btn, xx::UIState state) {
        bool hover = state == xx::UIState::Highlight;
        bool disabled = state == xx::UIState::Disabled;
        btn.RefText().SetColorMult(disabled ? .6f : hover ? 2.f : 1.6f);
        btn.RefBackground().SetColorMult(disabled ? .5f : hover ? 1.75f : 1.f);
    };
    primary = defaults.labelButton;
    primary.background = xx::MakeRoundedS9(32, 8, 1.5f, 0x004660_rgb, 0x38d8ff_rgb);
    defaults.dropDownList.paddings = defaults.dropDownListItem.paddings = {5,10,5,10};
    defaults.dropDownListItem.markerColor = {0,0,0,0};
    defaults.dropDownListItem.selectedMarkerColor = cyan;
    defaults.slider.background = xx::MakeRoundedS9(24, 7, 0, 0x091a2b_rgb, {});
    defaults.slider.onStateChanged = [](xx::Slider& slider, xx::UIState state) {
        bool hover = state == xx::UIState::Highlight;
        slider.SetColorMult(state == xx::UIState::Disabled ? .5f : hover ? 2.f : 1.25f);
        slider.RefBackground().SetColorMult(hover ? 2.f : 1.f);
    };
    drill = defaults.slider;
    drill.bar = xx::MakeRoundedS9(10, 2, 0, 0xf3a843_rgb, {});
    drill.block = xx::MakeRoundedS9(20, 6, 1, 0xffdf9b_rgb, 0xe79e39_rgb);
}

float Theme::Scale(xx::XY window) {
    return std::min(window.x / 1000.f, window.y / 720.f);
}

xx::Shared<xx::Label> Theme::Label(xx::Node& parent, xx::XY pos, std::string_view title,
                                   float size, xx::RGBA8 color, xx::XY anchor) {
    auto label = parent.Make<xx::Label>();
    label->Init(3, pos, anchor, size, color, 1.55f).SetText(title);
    return label;
}

xx::LabelButton& Theme::Button(xx::Node& parent, xx::XY center, xx::XY size, std::string_view title,
                               bool accent, float fontSize) const {
    auto& style = accent ? primary : xx::GameBase::instance->uiDefaults.labelButton;
    return parent.Make<xx::LabelButton>()->Init(4, center, .5f, fontSize, size, title, style);
}

xx::Node& Theme::Panel(xx::Node& parent, xx::XY center, xx::XY size) const {
    auto& node = *parent.Make<PanelNode>();
    node.background.Set(panel.frame, panel.center, panel.textureScale, panel.color);
    return node.Init(1, center, .5f, 1, size);
}

} // namespace terra_star
