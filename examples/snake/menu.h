#pragma once
#include <algorithm>
#include <cmath>

namespace snake {

// Traversal order is down the left column, then down the right column.
enum MenuItem { Restart, Safety, Brightness, Speed, Effects, Music,
                Fullscreen, Sound, VSync, Hdr, Exit, Defaults, ItemCount };
constexpr bool IsSlider(int item) { return item >= Brightness && item <= Music; }

struct Slider {
    enum Scale { Centered, Logarithmic, MusicVolume };
    int minimum, initial, maximum;
    Scale scale{Centered};
    int Clamp(int value) const { return std::clamp(value,minimum,maximum); }

    // Logical pixels relative to the center of the 320 px track.
    int Thumb(int value) const {
        value = Clamp(value);
        if (scale == Logarithmic) return std::lround(160 * std::log10(value / 100.));
        if (scale == MusicVolume) return std::lround(value <= 20 ? 12.8*value - 160 : 96 + .8*(value-20));
        return std::lround(160. * (value-initial) / (value < initial ? initial-minimum : maximum-initial));
    }
    int Drag(int x) const {
        int mark = Thumb(initial), d = std::clamp(x,-160,160) - mark;
        // Snap to the default within five pixels, gradually return to full travel.
        double p = mark + (std::abs(d) >= 25 ? d : std::copysign(std::max(0,std::abs(d)-5)*1.25,d));
        if (scale == Logarithmic) return Clamp(std::lround(100 * std::pow(10.,p/160)));
        if (scale == MusicVolume) return Clamp(std::lround(p <= 96 ? (p+160)/12.8 : 20+(p-96)/.8));
        return Clamp(std::lround(initial + p/160 * (p < 0 ? initial-minimum : maximum-initial)));
    }
};
constexpr Slider sliders[]{{10,100,1000,Slider::Logarithmic},{10,100,200},{0,100,200},{0,20,100,Slider::MusicVolume}};
constexpr Slider const& Track(int item) { return sliders[item-Brightness]; }

} // namespace snake
