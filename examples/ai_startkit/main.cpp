#include "xx_gamebase.h"

namespace {

using namespace xx;

// A value-type object is ideal for many short-lived, independent items.
struct Bullet {
    XY position{}, velocity{};
    bool dead{};

    void Update(float dt) {
        position += velocity * dt;
        if (position.x > 640.f) dead = true;
    }
};

// A heap object is useful when other objects, callbacks, or UI controls refer to it.
struct Actor {
    XY position{};
    Weak<Actor> target;
    bool dead{};

    void Update(float dt) {
        if (auto target_ = target.Lock()) {
            auto delta = target_->position - position;
            if (delta.x * delta.x + delta.y * delta.y > 1.f) position += delta * (dt * 0.5f);
        }
    }
};

// XX_BEGIN / XX_YIELD stores the program counter in an object member.
// It creates a cheap stackless timeline without a coroutine frame.
struct Pulse {
    int32_t state{};
    float endTime{};
    float alpha{ 1.f };

    int32_t Update(float time) {
        XX_BEGIN(state);
        endTime = time + 0.5f;
        while (time < endTime) {
            alpha = (endTime - time) * 2.f;
            XX_YIELD_I(state);
        }
        alpha = 0.f;
        XX_END(state);
        return 1;
    }
};

struct StartKitGame final : GameBase {
    List<Bullet> bullets;
    List<Shared<Actor>> actors;
    List<Pulse> pulses;
    float runSeconds{ 1.f };

    void Init() override {
        title = "xx12 AI startkit";
        designSize = windowSize = { 640, 360 };
        hiddenWindow = true;

        bullets.Emplace(Bullet{ { 16, 170 }, { 180, 0 } });
        bullets.Emplace(Bullet{ { 16, 210 }, { 240, 0 } });

        auto leader = MakeShared<Actor>();
        leader->position = { 480, 120 };
        auto follower = MakeShared<Actor>();
        follower->position = { 80, 120 };
        follower->target = leader;
        actors.Emplace(std::move(leader));
        actors.Emplace(std::move(follower));

        pulses.Emplace();
    }

    void Update() override {
        // SwapRemoveAt() may move the last element into i. The loop always decrements i.
        for (int32_t i = bullets.len - 1; i >= 0; --i) {
            auto& bullet = bullets[i];
            bullet.Update(delta);
            if (bullet.dead) bullets.SwapRemoveAt(i);
        }

        for (int32_t i = actors.len - 1; i >= 0; --i) {
            auto actor = actors[i];
            actor->Update(delta);
            if (actor->dead) actors.SwapRemoveAt(i);
        }

        for (int32_t i = pulses.len - 1; i >= 0; --i) {
            if (pulses[i].Update(time)) pulses.SwapRemoveAt(i);
        }

        if (time >= runSeconds) running = false;
    }

    void Draw() override {
        auto& quad = Quad();
        auto draw = [&](XY position, XY size, RGBA8 color) {
            quad.Draw(whiteTex.tex, whiteTex.uvRect, position, 0, size / whiteTex.Size(), 0, 1, color);
        };
        for (auto const& bullet : bullets) draw(bullet.position, { 12, 4 }, RGBA8{ 255, 210, 80, 255 });
        for (auto const& actor : actors) draw(actor->position, { 24, 24 }, RGBA8{ 90, 190, 255, 255 });
        for (auto const& pulse : pulses) {
            auto a = uint8_t(std::clamp(pulse.alpha, 0.f, 1.f) * 255.f);
            draw({ 320, 270 }, { 48, 8 }, RGBA8{ a, a, a, a });
        }
    }
};

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    StartKitGame game;
    auto r = game.Run();
    return r;
}
