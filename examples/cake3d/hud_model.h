#pragma once

#include <string_view>

namespace cake {
struct Simulation;

// Logical pixels. Layout and hit testing use the same dimensions at every DPI.
struct HudMetrics {
    float titleLeft{}, titleTop{}, titleSize{}, titleSpacing{};
    float subtitleSize{};
    float toolTop{}, toolRight{}, toolDiameter{}, toolGap{};
    float labelSize{}, labelGap{}, iconSize{}, buttonPadding{};
    float buttonHeight{}, buttonGap{}, dockMargin{}, dockBottom{};
    float hintSize{}, hintSpacing{}, hintHeight{};
    bool showHint = true;

    // Three full-width characters with 0.07 em tracking.
    float LabelWidth() const { return labelSize * 3.21f; }
};

HudMetrics MeasureHud(float width, float height);
std::wstring_view HintText(Simulation const& sim);
} // namespace cake
