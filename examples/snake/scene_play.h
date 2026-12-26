#pragma once
#include "view.h"
#include "progress.h"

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
    void Save();

private:
    View::Hud hud;
    Progress progress;
    std::array<int,5> preferences{};
    double fraction{};
    int mouseKey{}, rewindTime{}, grabOffset{}, initialThumb{}, previewDelay{};
    int heldMs{}, repeatAt{};
    Direction menuDir{None};
    bool thumbMoved{}, padLB{}, padRB{};
    bool padReady{}, padMenu{}, padFreeze{}, padA{}, padBack{}, padY{}, padUndo{}, repeated{};
    unsigned padMask{};
    Direction padDir{None}, lastKey{None};
    bool stepped{};

    void ReadPad();
    Direction Held() const;
    void Handle(int key);
    void MenuInput(int key);
    int& SliderValue(int item);
    void SetSlider(int item, int value);
    void DragSlider(int item, bool start);
    void MenuDirection(Direction dir);
    void RewindOne(bool repeat);
    void Move(int ms, Direction dir, bool press);
    void ToggleFullscreen();
};

} // namespace snake
