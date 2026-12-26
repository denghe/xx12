#pragma once
#include "view.h"

namespace snake {

struct ScenePlay final : xx::SceneBase {
    Game& game = static_cast<Game&>(*xx::GameBase::instance);
    Simulation sim;
    View view;
    void Init(uint32_t seed);
    void Update() override;
    void Draw() override;
    void OnResize(bool) override;
    void OnFocus(bool active) override;
    void MouseDown();

private:
    View::Hud hud;
    double fraction{};
    int mouseKey{}, lastHover{}, rewindTime{};
    bool padReady{}, padMenu{}, padFreeze{}, padA{}, padBack{}, padY{}, padUndo{}, repeated{};
    unsigned padMask{};
    Direction padDir{None}, lastKey{None};
    bool stepped{};

    void ReadPad();
    Direction Held() const;
    void Handle(int key);
    void MenuInput(int key);
    void RewindOne(bool repeat);
    void Move(int ms, Direction dir, bool press);
    void ToggleFullscreen();
};

} // namespace snake
