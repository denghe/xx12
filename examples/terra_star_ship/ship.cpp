#include "ship.h"

#include <cmath>

namespace terra_star {
namespace {

using namespace xx;
constexpr float pi = 3.14159265358979323846f;

bool Down(GameBase const& game, int key) {
    return bool(game.keyboard[key]);
}

} // namespace

void Ship::Reset() {
    position = {Universe::width * .5f, Universe::width * .5f};
    facing = {1, 0};
    drilling = false;
    movedThisFrame = false;
}

xx::XY Ship::Cardinal(xx::XY input, xx::XY fallback) {
    if (input.Mag2() < .0001f) return fallback;
    if (std::abs(input.x) >= std::abs(input.y)) return {input.x < 0 ? -1.f : 1.f, 0};
    return {0, input.y < 0 ? -1.f : 1.f};
}

void Ship::DrillFootprint(Universe& world, xx::XY center, xx::XY direction) {
    int x = int(std::floor(center.x));
    int y = int(std::floor(center.y));
    std::array<xx::XY, 3> cells{};
    if (direction.x) {
        cells = {xx::XY{float(int(std::floor(center.x - .5f))), float(y)},
                 xx::XY{float(int(std::floor(center.x + .5f))), float(y)},
                 xx::XY{float(int(std::floor(center.x + direction.x * 1.5f))), float(y)}};
    } else {
        cells = {xx::XY{float(x), float(int(std::floor(center.y - .5f)))},
                 xx::XY{float(x), float(int(std::floor(center.y + .5f)))},
                 xx::XY{float(x), float(int(std::floor(center.y + direction.y * 1.5f)))}};
    }
    for (auto cell : cells) world.Dig({int(cell.x), int(cell.y), 0});
}

void Ship::Update(Universe& world, xx::GameBase const& game, bool enabled) {
    movedThisFrame = false;
    xx::XY input{};
    if (enabled) {
        input.x = float(Down(game, GLFW_KEY_D) || Down(game, GLFW_KEY_RIGHT))
                - float(Down(game, GLFW_KEY_A) || Down(game, GLFW_KEY_LEFT));
        input.y = float(Down(game, GLFW_KEY_S) || Down(game, GLFW_KEY_DOWN))
                - float(Down(game, GLFW_KEY_W) || Down(game, GLFW_KEY_UP));
        auto const& pad = game.joy;
        input.x += pad.axes[GLFW_GAMEPAD_AXIS_LEFT_X];
        input.y += pad.axes[GLFW_GAMEPAD_AXIS_LEFT_Y];
        if (pad.btns[GLFW_GAMEPAD_BUTTON_DPAD_LEFT]) input.x = -1;
        if (pad.btns[GLFW_GAMEPAD_BUTTON_DPAD_RIGHT]) input.x = 1;
        if (pad.btns[GLFW_GAMEPAD_BUTTON_DPAD_UP]) input.y = -1;
        if (pad.btns[GLFW_GAMEPAD_BUTTON_DPAD_DOWN]) input.y = 1;
    }
    if (input.Mag2() > 1.f) input = input.Normalize();
    auto nextFacing = Cardinal(input, facing);
    bool moving = input.Mag2() > .0025f;
    auto old = position;
    if (moving) {
        position += input * (speed * std::min(game.delta, .05f));
        position.x = std::clamp(position.x, 1.5f, float(Universe::width) - 1.5f);
        position.y = std::clamp(position.y, 1.5f, float(Universe::width) - 1.5f);
        facing = nextFacing;
        movedThisFrame = (position - old).Mag2() > .000001f;
    }

    bool buttonDrill = enabled && (Down(game, GLFW_KEY_SPACE)
        || bool(game.joy.btns[GLFW_GAMEPAD_BUTTON_A]));
    drilling = moving || buttonDrill;
    if (drilling) {
        auto distance = (position - old).Mag();
        int count = std::max(1, int(std::ceil(distance * 2.f)));
        for (int i = 0; i <= count; ++i) {
            float t = float(i) / count;
            DrillFootprint(world, old + (position - old) * t, facing);
        }
    }
}

void Ship::PrepareDraw(xx::Camera const& camera) {
    auto cellPixels = Universe::tile * camera.scale;
    drawCenter = camera.ToScreenPos(position * Universe::tile);
    drawNose = camera.ToScreenPos((position + facing * 1.45f) * Universe::tile);
    auto length = std::max(10.f, cellPixels * 2.f);
    auto width = std::max(7.f, cellPixels * .72f);
    drawBodySize = facing.x ? xx::XY{length, width} : xx::XY{width, length};
    drawAngle = facing.x ? 0.f : pi * .5f;
    drawDrillRadius = std::max(4.f, cellPixels * .23f);
}

void Ship::Draw() const {
    auto& q = xx::GameBase::instance->Quad();
    auto border = xx::RGBA8{21, 43, 64, 255};
    auto hull = xx::RGBA8{79, 199, 221, 255};
    auto drill = xx::RGBA8{255, 160, 57, 255};
    q.DrawGlow(drawNose, drawDrillRadius * 3.f, drill, 2.f, 0.f, drilling ? 1.25f : .45f);
    q.DrawRoundRect(drawCenter, drawBodySize, std::min(7.f, drawBodySize.y * .35f), hull,
                    std::max(1.f, drawBodySize.y * .12f), border, .5f, drawAngle);
    q.DrawRoundRect(drawNose, {drawDrillRadius * 1.25f, drawDrillRadius * .72f},
                    drawDrillRadius * .25f, drill, 0.f, {}, .5f, drawAngle);
    q.DrawRing(drawNose, drawDrillRadius, .48f, drill, 0.f, 6.f, .58f,
               0.f, drilling ? 1.f : .7f, {}, .18f);
}

} // namespace terra_star
