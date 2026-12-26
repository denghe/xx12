#include "tests.h"
#include "xx_gamebase.h"
#include <cstdio>

namespace cake::tests {
namespace {
constexpr int left = GLFW_MOUSE_BUTTON_LEFT, right = GLFW_MOUSE_BUTTON_RIGHT;

// Drive the same dispatch functions as the window without creating a window or GPU device.
struct InputProbe final : xx::GameBase {
    int keys{}, repeats{}, downs{}, ups{}, cancels{}, leaves{}, lastButton{}, mods{};
    xx::XY downPos{}, upPos{}, lastMove{};

    void OnKeyDown(int key, int, bool repeat) override {
        Require(key == GLFW_KEY_LEFT, "shortcut or blocked key reached the game");
        ++keys;
        if (repeat) ++repeats;
    }
    void OnMouseDown(int button, int modifiers) override {
        ++downs;
        lastButton = button;
        mods = modifiers;
        downPos = mousePos;
    }
    void OnMouseMove() override { lastMove = mousePos; }
    void OnMouseUp(int button) override {
        ++ups;
        lastButton = button;
        upPos = mousePos;
    }
    void OnMouseCancel() override { ++cancels; }
    void OnMouseLeave() override { ++leaves; }
};

struct Control final : xx::MouseEventHandlerNode {
    int clicks{};
    int OnMouseMove() override { return 1; }
    int OnMouseDown(int) override {
        SetToUIHandler(true);
        return 1;
    }
    int OnMouseUp(int) override {
        SetToUIHandler(false);
        ++clicks;
        return 1;
    }
    int OnKey(int, int, int) override { return 1; }
};
} // namespace

void TestInput() {
    InputProbe game;
    game.uiGrid.Init(64, 128);
    game.SetWindowSize({1280, 800});
    auto root = xx::MakeShared<xx::Node>();
    root->InitRoot(1);
    auto control = root->Make<Control>();
    control->InitDerived<Control>(1, {600, 680}, 0, 1, {80, 60});

    game.HandleKey(GLFW_KEY_LEFT, GLFW_PRESS, 0);
    game.HandleKey(GLFW_KEY_LEFT, GLFW_REPEAT, 0);
    game.HandleKey(GLFW_KEY_LEFT, GLFW_RELEASE, 0);
    Require(game.keys == 2 && game.repeats == 1 && !game.keyboard[GLFW_KEY_LEFT], "key repeat and release");

    constexpr xx::XY start{420, 340}, dock{640, 711};
    game.HandleMouseMove(start);
    game.HandleMouseButtonPressed(left, GLFW_MOD_SHIFT);
    Require(game.downPos == start && game.mods == GLFW_MOD_SHIFT && game.mouse[left].Once(), "mouse press");
    game.HandleMouseButtonPressed(right);
    game.HandleMouseButtonReleased(right);
    Require(game.ups == 1 && game.lastButton == right, "second button release");
    game.HandleMouseMove(dock);
    game.HandleMouseButtonReleased(left);
    Require(game.ups == 2 && game.lastButton == left && game.lastMove == dock && game.upPos == dock,
            "drag across UI lost its move or release after Once()");

    game.SetUIKeyboardHandler(control);
    game.HandleKey(GLFW_KEY_R, GLFW_PRESS, 0);
    game.HandleKey(GLFW_KEY_R, GLFW_RELEASE, 0);
    game.HandleMouseButtonPressed(left);
    game.HandleMouseButtonReleased(left);
    Require(control->clicks == 1 && game.downs == 2 && game.ups == 2, "UI click reached the game");
    game.HandleMouseButtonPressed(left);
    game.HandleMouseCancel();
    game.HandleMouseButtonReleased(left);
    Require(control->clicks == 1 && !game.mouse[left], "capture loss committed a UI click");

    game.HandleMouseMove(start);
    game.HandleMouseButtonPressed(left);
    game.HandleMouseLeave();
    Require(!game.mouseInWindow && game.leaves == 1 && game.mouse[left], "leave ended a captured drag");
    game.HandleMouseCancel();
    game.HandleMouseButtonReleased(left);
    Require(game.cancels == 2 && game.ups == 2 && !game.mouse[left], "synthetic release committed a click");

    game.HandleMouseMove(start);
    game.HandleMouseButtonPressed(left);
    game.HandleKey(game.consoleToggleKey, GLFW_PRESS, game.consoleToggleMods);
    game.HandleKey(game.consoleToggleKey, GLFW_RELEASE, 0);
    Require(game.GameInputBlocked() && game.cancels == 3, "console did not interrupt the drag");
    game.HandleKey(GLFW_KEY_R, GLFW_PRESS, 0);
    game.HandleKey(GLFW_KEY_R, GLFW_RELEASE, 0);
    game.HideConsole();
    control->SetToUIHandler(true);
    game.HandleMouseButtonReleased(left);
    Require(control->clicks == 1, "cancelled game press released on a new UI handler");
    control->SetToUIHandler(false);
    game.PushUIModal(root);
    game.HandleMouseButtonPressed(left);
    game.RemoveUIModal(root.pointer);
    game.HandleMouseButtonReleased(left);
    Require(game.downs == 4 && game.ups == 2 && game.mouseInWindow, "console or modal leaked a click");
    std::puts("Input checks passed (same-frame events, polling, UI, cancellation and console)");
}
} // namespace cake::tests
