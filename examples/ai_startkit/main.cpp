#include "xx_gamebase.h"
#include "xx_bmtext.h"
#include "xx_camera.h"
#include <cwchar>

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
    Frame orb;
    BMText titleText, hintText;
    Camera camera;
    Weak<Actor> leaderTarget;
    XY clickLogic{ 320, 180 };
    bool clickVisible{};
    bool leftMouseDown{};
    float runSeconds{};

    void UpdateCamera() {
        // Keep the game in 640x360 logical coordinates. GameBase::size_2 is
        // the visible logical half-size after aspect-ratio preserving scaling.
        camera.Init(scale, 1.f, designSize * 0.5f);
        camera.offset = -size_2;
    }

    void UpdateTextLayout() {
        auto s = camera.scale;
        titleText.SetEx(uiDefaults.font, "XX12 AI STARTKIT", camera.ToScreenPos({ 320, 28 }), 24.f * s,
            { 180, 235, 255, 255 }, { 0.5f, 0.5f });
        hintText.SetEx(uiDefaults.font, "Click to move the leader through Camera::ToLogicPos", camera.ToScreenPos({ 320, 334 }), 14.f * s,
            { 150, 180, 205, 255 }, { 0.5f, 0.5f });
    }

    void Init() override {
        title = "xx12 AI startkit";
        designSize = windowSize = { 640, 360 };
        clearColor = { 9, 14, 28, 255 };
        outputConfig.vsync = true;
        hiddenWindow = false;

        bullets.Emplace(Bullet{ { 16, 170 }, { 180, 0 } });
        bullets.Emplace(Bullet{ { 16, 210 }, { 240, 0 } });

        auto leader = MakeShared<Actor>();
        leader->position = { 480, 120 };
        leaderTarget = leader;
        auto follower = MakeShared<Actor>();
        follower->position = { 80, 120 };
        follower->target = leader;
        actors.Emplace(std::move(leader));
        actors.Emplace(std::move(follower));

        pulses.Emplace();
    }

    void GfxInit() override {
        // GfxInit runs after the renderer and the default system font are ready.
        // The post-build step copies this file next to the executable.
        orb = TryLoadFrame("assets/startkit_orb.png");
        if (!orb) orb = TryLoadFrame("examples/ai_startkit/assets/startkit_orb.png");
        if (orb.tex) orb.tex->SetParm(TextureFilter::Linear);

        UpdateCamera();
        UpdateTextLayout();
    }

    void OnResize(bool) override {
        UpdateCamera();
        UpdateTextLayout();
    }

    void Update() override {
        if (keyboard[GLFW_KEY_ESCAPE]) {
            running = false;
            return;
        }
        if (runSeconds > 0.f && time >= runSeconds) {
            running = false;
            return;
        }

        auto leftDown = bool(mouse[GLFW_MOUSE_BUTTON_LEFT]);
        if (leftDown && !leftMouseDown) {
            // mousePos is in physical window pixels. Convert it back to the
            // 640x360 design coordinates before changing game state.
            auto logicPos = camera.ToLogicPos(mousePos);
            if (logicPos.x >= 0.f && logicPos.x <= designSize.x
                && logicPos.y >= 0.f && logicPos.y <= designSize.y) {
                clickLogic = logicPos;
                clickVisible = true;
                if (auto leader = leaderTarget.Lock()) leader->position = clickLogic;
            }
        }
        leftMouseDown = leftDown;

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

        // Keep the sample alive so the window can be inspected. The pulse is
        // restarted after it completes to keep Update visibly active.
        if (bullets.len == 0) {
            bullets.Emplace(Bullet{ { 16, 170 }, { 180, 0 } });
            bullets.Emplace(Bullet{ { 16, 210 }, { 240, 0 } });
        }
        if (pulses.len == 0) pulses.Emplace();
    }

    void Draw() override {
        auto& quad = Quad();
        auto draw = [&](XY position, XY size, RGBA8 color) {
            quad.Draw(whiteTex.tex, whiteTex.uvRect, camera.ToScreenPos(position), 0,
                size * camera.scale / whiteTex.Size(), 0, 1, color);
        };

        quad.DrawRoundRect(camera.ToScreenPos({ 320, 180 }), XY{ 608, 294 } * camera.scale, 18.f * camera.scale,
            { 18, 30, 52, 255 }, 2.f * camera.scale, { 54, 105, 145, 255 });
        titleText.DrawCached();
        hintText.DrawCached();

        // This sprite was loaded in GfxInit and is submitted from Draw.
        if (orb) quad.DrawFrame(orb, camera.ToScreenPos({ 320, 180 }), { 2.f * camera.scale, 2.f * camera.scale });
        for (auto const& bullet : bullets) draw(bullet.position, { 12, 4 }, RGBA8{ 255, 210, 80, 255 });
        for (auto const& actor : actors) draw(actor->position, { 24, 24 }, RGBA8{ 90, 190, 255, 255 });
        if (clickVisible) {
            // draw() converts the stored logical click point back to pixels.
            auto marker = RGBA8{ 255, 120, 90, 255 };
            draw(clickLogic + XY{ -14, -1 }, { 28, 2 }, marker);
            draw(clickLogic + XY{ -1, -14 }, { 2, 28 }, marker);
        }
        for (auto const& pulse : pulses) {
            auto a = uint8_t(std::clamp(pulse.alpha, 0.f, 1.f) * 255.f);
            draw({ 320, 270 }, { 48, 8 }, RGBA8{ a, a, a, a });
        }
    }
};

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR cmdLine, int) {
    xx::LogInit();
    auto logShutdown = xx::MakeScopeGuard(xx::LogShutdown);
    StartKitGame game;
    // Keep the interactive sample open by default. Automated runs may pass
    // --seconds N to request a finite run.
    if (cmdLine) {
        if (auto p = std::wcsstr(cmdLine, L"--seconds")) {
            p += 9;
            while (*p == L' ') ++p;
            game.runSeconds = std::max(0.f, std::wcstof(p, nullptr));
        }
    }
    auto r = game.Run();
    return r;
}
