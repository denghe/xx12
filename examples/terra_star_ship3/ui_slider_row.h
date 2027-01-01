#pragma once
#include "settings.h"
#include "ui_theme.h"

namespace terra_star {

// The scene owns both the row and the bound value for the lifetime of the UI.
struct SliderRow {
    void Init(xx::Node& parent, float y, std::string_view title, float& value, SliderRange range,
              xx::SliderDefaults const& style, std::function<void()> changed, std::string_view unit = {}) {
        Theme::Label(parent, {0,y}, title);
        readout = Theme::Label(parent, {396,y}, "", 17, Theme::text, {1,.5f});
        slider = parent.Make<xx::Slider>();
        slider->BeginInit(3, {124,y}, {0,.5f}, {208,24}, range.Normalize(value)).SetDefaults(style);
        slider->insetLeft = slider->insetRight = 9;
        slider->RefThumb().size = {14,20};
        slider->Commit();
        slider->callbackWhenBlockMoving = true;
        binding = &value;
        limits = range;
        suffix = unit;
        slider->onChanged = [this, changed = std::move(changed)](double t) {
            float next = limits.FromSlider(t);
            bool edited = *binding != next;
            *binding = next;
            Sync();
            if (edited && changed) changed();
        };
        Sync();
    }

    void SetRange(SliderRange range) {
        limits = range;
        displayed = std::numeric_limits<float>::quiet_NaN();
        Sync();
    }

    void Sync() {
        float value = *binding;
        // A click inside the current step can still move the native thumb.
        auto t = limits.Normalize(value);
        if (slider->value != t) slider->SetValue(t).FillTrans();
        if (displayed == value) return;
        displayed = value;
        readout->SetText(std::format("{:.{}f}{}", value, limits.decimals, suffix));
    }

private:
    xx::Shared<xx::Slider> slider;
    xx::Shared<xx::Label> readout;
    SliderRange limits{};
    float* binding{};
    float displayed = std::numeric_limits<float>::quiet_NaN();
    std::string_view suffix;
};

} // namespace terra_star
