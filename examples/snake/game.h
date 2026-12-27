#pragma once
#include "xx_gamebase.h"
#include "xx_scenebase.h"
#include <future>

namespace snake {

xx::Span Resource(wchar_t const* name);

enum Cue { Start, Tick, Turn, EatWhite, Bonus, Shed, Ripen, EatGreen, Pause, Resume,
           Reset, Lost, Block, EatBlue, EatPurple, EatOrange, EatRed, Rewind, Repeat, CueCount };

struct Game final : xx::GameBaseEx {
    std::array<xx::Shared<xx::SoundSource>, CueCount> effects;
    xx::Shared<xx::SoundSource> music;
    std::future<xx::SoundSource> pendingMusic;
    int track{}, repeats{}, failedTracks{};
    std::vector<int> presses;
    float runSeconds{};
    int shedSteps{-1};
    int grassPercent{-1}, fps{}, maxFps{0};
    bool chinese{}, resumeCapture{}, frameLimit{};
    std::filesystem::path settings, original;
    void SetLanguage(bool zh);
    void Stat() override { fps = int(std::lround(drawFPS / drawFPSTimePool)); }
    std::filesystem::path capturePath;
    bool failed{};

    void Init() override;
    void GfxInit() override;
    void UpdateMusic();
    void ToggleFrameLimit();
    void Update() override;
    void Draw() override;
    void OnKeyDown(int key, int mods, bool repeat) override;
    void OnMouseDown(int button, int mods) override;
    void OnFocus(bool active) override;
    void OnExit() override;
    void Play(Cue cue, int cell = 16);
};

} // namespace snake
