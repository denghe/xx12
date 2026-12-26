#include "hud_model.h"
#include "simulation.h"
#include <algorithm>

namespace cake {

HudMetrics MeasureHud(float width, float height) {
    bool shortWindow = height <= 550;
    bool compact = width <= 720 || shortWindow;
    HudMetrics metrics;
    metrics.titleLeft = compact ? 22.0f : std::clamp(width * 0.039f, 24.0f, 88.0f);
    metrics.titleTop = compact ? 23.0f : height * 0.0535f;
    metrics.titleSize = compact ? 25.0f : std::clamp(width * 0.028f, 29.0f, 52.0f);
    metrics.titleSpacing = compact ? 0.065f : 0.105f;
    metrics.subtitleSize = compact ? 16.0f : std::clamp(width * 0.0155f, 18.0f, 29.0f);

    metrics.toolTop = compact ? 21.0f : height * 0.053f;
    metrics.toolRight = compact ? 18.0f : std::clamp(width * 0.036f, 24.0f, 80.0f);
    metrics.toolDiameter = compact ? 38.0f : 44.0f;
    metrics.toolGap = compact ? 8.0f : 12.0f;

    metrics.labelSize = compact ? 14.0f : 15.0f;
    metrics.labelGap = compact ? 7.0f : 9.0f;
    metrics.iconSize = compact ? 20.0f : 22.0f;
    metrics.buttonPadding = compact ? std::clamp(width * 0.04f, 10.0f, 20.0f) : 22.0f;
    metrics.buttonHeight = compact ? 42.0f : 46.0f;
    metrics.buttonGap = compact ? 1.0f : 3.0f;
    metrics.dockMargin = compact ? 6.0f : 7.0f;
    metrics.dockBottom = compact ? std::max(height * 0.041f, 18.0f) : std::max(height * 0.036f, 20.0f);
    metrics.hintSize = compact ? 12.0f : 13.0f;
    metrics.hintSpacing = compact ? 0.065f : 0.115f;
    metrics.hintHeight = compact ? 16.8f : 18.2f;

    if (shortWindow) {
        metrics.showHint = false;
        metrics.buttonHeight = 34;
        metrics.dockMargin = 5;
        metrics.dockBottom = 8;
    }
    if (width <= 350) {
        metrics.titleSize = 21;
        metrics.labelSize = 13;
        metrics.labelGap = 4;
        metrics.buttonPadding = 11;
    }
    return metrics;
}

std::wstring_view HintText(Simulation const& sim) {
    if (sim.mode == Mode::Shake) {
        return L"拖动瓷盘或轻点，让布丁晃一晃";
    }
    if (sim.mode == Mode::Orbit) {
        return L"拖动旋转视角，滚轮缩放";
    }

    switch (sim.spoon.phase) {
    case SpoonPhase::Aim:
        if (sim.IsDraggingSpoon()) {
            return L"把银勺拖到布丁上，松开挖取";
        }
        if (sim.spoon.cutRejected) {
            return L"请在还没挖过的地方再试一次";
        }
        break;
    case SpoonPhase::Press:
        return sim.spoon.pressHeld ? L"松开银勺，挖起这一块" : L"银勺正在切入…";
    case SpoonPhase::Lift:
        return L"提起银勺…";
    case SpoonPhase::Hold:
        return L"拖动银勺看切面，轻点布丁再挖一勺";
    case SpoonPhase::Return:
        if (sim.HasQueuedScoop()) {
            return L"正在送出这一勺…";
        }
        break;
    case SpoonPhase::Idle:
        break;
    }
    return L"在布丁上按住，松开挖起一勺";
}

} // namespace cake
