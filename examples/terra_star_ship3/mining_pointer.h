#pragma once
#include "mining_camera.h"
#include "xx_console.h"
#include <optional>
#include <vector>

namespace terra_star {

// Receive presses through the scene's UI root so a short click between
// simulation ticks still counts, and menu/dialog clicks stay with their UI.
struct MiningPointer final : xx::MouseEventHandlerNode {
    xx::Weak<xx::Node> controls, overlayControls, overlayControls2, overlayControls3, overlayControls4, overlayControls5, panelControls;
    bool following{}, brushDown{};
    std::vector<xx::XY> brushPresses;
    std::optional<DigCircle> lastDig;

    static bool Shift() {
        auto const& keys = xx::GameBase::instance->keyboard;
        return keys[GLFW_KEY_LEFT_SHIFT] || keys[GLFW_KEY_RIGHT_SHIFT];
    }

    static bool Available() {
        auto const& game = *xx::GameBase::instance;
        return game.focused && !game.mouse[GLFW_MOUSE_BUTTON_RIGHT] &&
               !(game.console && game.console->visible) && !game.mousePos.IsOutOfEdge(game.windowSize);
    }

    int32_t OnMouseDown(int32_t button) override {
        if (button != GLFW_MOUSE_BUTTON_LEFT || !Available()) return 0;
        auto mouse = xx::GameBase::instance->mousePos;
        if ((controls && controls->PosInArea(mouse))
            || (overlayControls && overlayControls->PosInArea(mouse))
            || (overlayControls2 && overlayControls2->PosInArea(mouse))
            || (overlayControls3 && overlayControls3->PosInArea(mouse))
            || (overlayControls4 && overlayControls4->PosInArea(mouse))
            || (overlayControls5 && overlayControls5->PosInArea(mouse))
            || (panelControls && panelControls->PosInArea(mouse))) return 1;
        lastDig.reset();
        brushDown = Shift();
        if (brushDown) brushPresses.push_back(xx::GameBase::instance->mousePos);
        else following = !following;
        return 1;
    }

    void CancelStroke() {
        brushDown = false;
        brushPresses.clear();
        lastDig.reset();
    }

    std::optional<xx::XYd> Target(MiningCamera const& camera) const {
        if (!following || Shift() || !Available()) return {};
        // The margin inside the window is a steering input. Only the brush
        // requires a real cell under the cursor.
        return xx::XYd(camera.AimPoint(xx::GameBase::instance->mousePos) / Universe::tile);
    }

    void TickBrush(Universe& world, xx::Camera const& camera, int radius, BrokenTiles* broken = nullptr) {
        if (!brushDown && brushPresses.empty()) return;
        if (!Available()) return CancelStroke();
        auto dig = [&](xx::XY screen) {
            auto p = camera.ToLogicPos(screen) / Universe::tile;
            if (p.IsOutOfEdge(world.size)) return lastDig.reset();
            DigCircle circle{int(p.x),int(p.y),radius};
            world.Dig(circle,lastDig ? &*lastDig : nullptr,broken);
            lastDig = circle;
        };
        // A slow frame may contain several complete clicks. Each starts a
        // new stroke; never sweep the brush between separate presses.
        for (auto screen : brushPresses) {
            lastDig.reset();
            dig(screen);
        }
        brushPresses.clear();
        auto const& game = *xx::GameBase::instance;
        if (!brushDown || !Shift() || !game.mouse[GLFW_MOUSE_BUTTON_LEFT]) return CancelStroke();
        if (lastDig) dig(game.mousePos);
    }
};

} // namespace terra_star
