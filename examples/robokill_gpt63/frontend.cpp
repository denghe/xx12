#include "pch.h"
#include "game.h"
#include "stage_effects.inc"
#include <cstring>

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr xx::RGBA8 kTitleGold{ 255, 170, 0, 255 };
constexpr xx::RGBA8 kTitleShadow{ 0, 0, 0, 255 };
constexpr xx::RGBA8 kStoryCyan{ 0, 253, 253, 255 };
constexpr xx::RGBA8 kUnregisteredGray{ 68, 68, 68, 255 };

constexpr RoboLine kStorySource[3] = {
    { "MERCENARY SHIP: DARKSTAR \nLOCATION: ENTERING ORBIT AROUND MARS",
      "佣兵舰「暗星号」\n正在进入火星轨道" },
    { "DESTINATION: SPACE STATION TITAN PRIME \nSTATUS: OVERRUN BY HOSTILE ROBOT FORCES",
      "目的地：「泰坦一号」空间站\n空间站已被敌方机器人占领" },
    { "MISSION: LIBERATE TITAN PRIME", "任务目标：夺回「泰坦一号」空间站" },
};
constexpr RoboLine kTitleSource[] = { {"START","开始游戏"}, {"OPTIONS","游戏设置"}, {"CREDITS","制作人员"} };
constexpr RoboLine kOptionTitles[] = { {"Music","音乐"}, {"Sound","音效"}, {"Level of Detail","画面细节"} };
constexpr RoboLine kOptionButtons[] = {
    {"OFF","关闭"}, {"ON","开启"}, {"OFF","关闭"}, {"ON","开启"}, {"LOW","低"}, {"HIGH","高"}, {"BACK","返回"},
};
constexpr RoboLine kCreditTexts[] = {
    {"CREDITS","制作人员"}, {"PROGRAMMING","程序设计"}, {"MICHAEL REITZENSTEIN","MICHAEL REITZENSTEIN"},
    {"GRAPHICS AND SFX","美术与音效"}, {"ROD SMITH","ROD SMITH"},
    {"COPYRIGHT 2008 ROCK SOLID GAMES","版权所有  2008 ROCK SOLID GAMES"}, {"BACK","返回"},
};

// Original MainMenu layout: Vert/Horiz at 100 Hz with 161x45 buttons scaled
// to 0.95 for measurement, SF Chrome Fenders at 32 / 48 / 26 px and the
// globalMenuY = 350 stack center. Side offsets alternate like applySlideIn.
constexpr float kMenuSlide = 800.f;
constexpr float kMenuButtonHalfW = 80.5f;
constexpr float kMenuButtonHalfH = 22.5f;
constexpr float kMainDx[3] = { kMenuSlide, -kMenuSlide, kMenuSlide };
constexpr float kOptionTitleDx[3] = { kMenuSlide, -kMenuSlide, kMenuSlide };
constexpr float kOptionButtonDx[7] = {
    kMenuSlide, kMenuSlide, -kMenuSlide, -kMenuSlide, kMenuSlide, kMenuSlide, -kMenuSlide,
};
constexpr float kCreditDx[7] = {
    kMenuSlide, -kMenuSlide, kMenuSlide, -kMenuSlide, kMenuSlide, -kMenuSlide, kMenuSlide,
};
constexpr float kOptionTitleY[3] = { 208.5f, 299.25f, 390.f };
constexpr float kOptionButtonX[2] = { 319.525f, 480.475f };
constexpr float kOptionButtonY[3] = { 253.875f, 344.625f, 435.375f };
constexpr float kOptionBackY = 486.125f;
constexpr float kCreditTextY[6] = { 208.625f, 272.625f, 296.625f, 352.625f, 376.625f, 432.625f };
constexpr float kCreditBackY = 494.f;
constexpr float kSlotButtonY[5] = { 211.125f, 261.875f, 312.625f, 363.375f, 414.125f };
constexpr float kSlotBackY = 488.875f;
constexpr float kSlotDx[6] = {
    kMenuSlide, -kMenuSlide, kMenuSlide, -kMenuSlide, kMenuSlide, -kMenuSlide,
};
// enterName(): vert([vert([title, input], 0), CONTINUE], 40, 400, 300) and
// applySlideIn(..., 1, 0, -600).
constexpr float kNameTitleY = 234.625f;
constexpr float kNameInputY = 282.625f;
constexpr float kNameContinueY = 368.0f;
constexpr float kNameDy = -600.f;
constexpr int kNameMaxChars = 12;
// startButtons(): title + three episode columns + BACK at globalMenuY = 350.
constexpr float kMissionTitleY = 203.125f;
constexpr float kMissionEpisodeY = 243.125f;
constexpr float kMissionColX[3] = { 215.05f, 400.f, 584.95f };
constexpr float kMissionRowY[4] = { 288.5f, 339.25f, 390.f, 440.75f };
constexpr float kMissionBackY = 491.5f;
constexpr float kMissionColDx[3] = { -kMenuSlide, kMenuSlide, kMenuSlide };
constexpr float kMissionTitleDx = -kMenuSlide;
constexpr float kMissionBackDx = -kMenuSlide;

XY OptionButtonCenter(int index) {
    if (index >= 6) return { 400.f, kOptionBackY };
    return { kOptionButtonX[index & 1], kOptionButtonY[index >> 1] };
}

XY SaveSlotButtonCenter(int index) {
    if (index >= 5) return { 400.f, kSlotBackY };
    return { 400.f, kSlotButtonY[index] };
}

int MissionColumn(int index) { return index < 4 ? 0 : index < 7 ? 1 : 2; }
int MissionRow(int index) { return index < 4 ? index : index < 7 ? index - 4 : index - 7; }

XY MissionButtonCenter(int index) {
    int column = MissionColumn(index);
    return { kMissionColX[column], kMissionRowY[MissionRow(index)] };
}

XY MissionEndingCenter() { return { kMissionColX[2], kMissionRowY[3] }; }
XY MissionBackCenter() { return { 400.f, kMissionBackY }; }

int PageFromScreen(RoboScreen s) {
    switch (s) {
    case RoboScreen::Help: return 1;
    case RoboScreen::Credits: return 2;
    case RoboScreen::SaveSlots: return 3;
    case RoboScreen::EnterName: return 4;
    case RoboScreen::Missions: return 5;
    default: return 0;
    }
}

float Clamp01(float v) { return std::clamp(v, 0.f, 1.f); }

float SquareInterp(float a, float b, float t) {
    t = Clamp01(t);
    return a + (b - a) * t * t;
}

float SquareSquareInterp(float a, float b, float t) {
    t = Clamp01(t) * 2.f;
    if (t < 1.f) return a + (b - a) * t * t * .5f;
    return a + (b - a) * (-(t - 2.f) * (t - 2.f) + 2.f) * .5f;
}

float DegToRad(float deg) { return deg * (kPi / 180.f); }
}

void StageEffect::Init(StageEffectSpec const& s, xx::Frame f) {
    frame = std::move(f);
    x = s.x; y = s.y;
    baseAlpha = s.alpha;
    scaleX = s.scaleX; scaleY = s.scaleY;
    baseRotation = s.rotation;
    additive = s.additive;
    rotateSpeed = s.rotateSpeed;
    pulseSpeed = s.pulseSpeed;
    blinkInterval = s.blinkInterval;
    blinkAlpha = s.blinkAlpha;
    pulseTicks = blinkTicks = 0;
    rotation = baseRotation;
    alpha = baseAlpha;
}

void StageEffect::Reset(std::mt19937& rng) {
    pulseTicks = pulseSpeed > 0.f ? int(rng() % 101) : 0;
    blinkTicks = blinkInterval > 0 ? int(rng() % 101) : 0;
    rotation = rotateSpeed != 0.f ? float(rng() % 36000) / 100.f : baseRotation;
    Advance();
}

void StageEffect::Advance() {
    alpha = baseAlpha;
    if (blinkInterval > 0) {
        ++blinkTicks;
        if (blinkTicks % blinkInterval > blinkInterval / 2) alpha *= blinkAlpha;
    }
    if (pulseSpeed > 0.f) {
        ++pulseTicks;
        float s = std::sin(float(pulseTicks) * 2.f * pulseSpeed * kPi / 180.f);
        alpha *= (1.f + s) * .5f;
    }
    if (rotateSpeed != 0.f) {
        rotation += rotateSpeed;
        while (rotation > 360.f) rotation -= 360.f;
        while (rotation < -360.f) rotation += 360.f;
    }
}

xx::Shared<xx::BMFont> Game::LoadBMFont(std::string_view name) {
    auto local = std::filesystem::path("assets/fonts") / std::string(name);
    auto source = std::filesystem::path("examples/robokill_gpt63/assets/fonts") / std::string(name);
    std::filesystem::path path;
    if (std::filesystem::exists(local)) path = local;
    else if (std::filesystem::exists(source)) path = source;
    else return {};
    auto full = std::filesystem::absolute(path).generic_string();
    auto font = xx::MakeShared<xx::BMFont>();
    if (font->Init(full, true) != 0) return {};
    return font;
}

xx::Frame& Game::FxFrame(std::string_view name) {
    std::string key(name);
    if (auto it = fxFrames.find(key); it != fxFrames.end()) return it->second;
    auto frame = LoadFrame(key);
    auto [it, inserted] = fxFrames.emplace(std::move(key), std::move(frame));
    return it->second;
}

void Game::LoadFrontendAssets() {
    assets.menu = FxFrame("menu.jpg");
    assets.logo = FxFrame("logo_glow.png");
    assets.story1 = FxFrame("story_1.jpg");
    assets.story2 = FxFrame("story_2.jpg");
    assets.story3 = FxFrame("story_3.jpg");
    assets.loadingImage = LoadFrame("3_preload.CustomPreloader_loadingImage.png");
    assets.loadingBar = LoadFrame("1_preload.CustomPreloader_preloaderBarImage.png");
    assets.loadingCorner = LoadFrame("2_preload.CustomPreloader_corner_embed.png");
    assets.titleButton = LoadFrame("menu_button.png");
    assets.titleButtonOver = LoadFrame("menu_button_over.png");
    // White alpha mask generated from the menu_button_over.png silhouette:
    // a Gaussian outer glow that follows the button border like Flash's GlowFilter.
    assets.titleButtonGlow = LoadFrame("menu_button_glow.png");
    assets.levelOKOver = LoadFrame("levelup_ok_over.png");
    assets.unlockPanel = LoadFrame("unlock_panel.png");
    assets.unlockButton = LoadFrame("unlock_button.png");
    assets.storyShip1 = LoadFrame("story_ship_1.png");
    assets.storyShip2 = LoadFrame("story_ship_2.png");
    assets.fontTitle = LoadBMFont("TitleItalic.fnt");
    assets.fontChrome = LoadBMFont("SFChromeFenders.fnt");
    assets.fontPixelation = LoadBMFont("Pixelation.fnt");
    BuildStageEffects();
}

void Game::BuildStageEffects() {
    auto build = [&](StageEffectSpec const* specs, size_t count, std::vector<StageEffect>& out) {
        out.clear();
        out.reserve(count);
        for (size_t i = 0; i < count; ++i) {
            StageEffect effect;
            effect.Init(specs[i], FxFrame(specs[i].image));
            out.push_back(std::move(effect));
        }
    };
    build(kMenuFx, std::size(kMenuFx), menuFx);
    build(kStory1Fx, std::size(kStory1Fx), storyFx[0]);
    build(kStory2Fx, std::size(kStory2Fx), storyFx[1]);
    build(kStory3Fx, std::size(kStory3Fx), storyFx[2]);
    build(kStoryShip1Fx, std::size(kStoryShip1Fx), ship1Fx);
    build(kStoryShip2Fx, std::size(kStoryShip2Fx), ship2Fx);
    ResetEffects(menuFx);
    for (auto& fx : storyFx) ResetEffects(fx);
    ResetEffects(ship1Fx);
    ResetEffects(ship2Fx);
}

void Game::ResetEffects(std::vector<StageEffect>& effects) {
    for (auto& e : effects) e.Reset(rng);
}

void Game::StartLaunchFlow() {
    launchStage = RoboLaunchStage::Loading;
    launchScene = 0; launchFromScene = launchToScene = 0;
    launchNextActive = false;
    launchTime = 0.f;
    launchTransTime = launchTransActiveAt = launchTransTotal = 0.f;
    loadingAlpha = 0.f; loadingProgress = 0.f;
    launchAccum = menuAccum = 0.0;
    storyTicks = 0; storyShownChars = -1;
    menuInitialized = false;
    titleTicks = 0;
    menuFromPage = menuToPage = 0; menuAnimTicks = 80; menuPageHover = -1;
    notifierX = 976.f;
    titleHoverBtn = -1; skipHover = false; mousePrev = false;
}

void Game::StartStoryScene(int scene, bool playMusic) {
    launchScene = scene;
    storyTicks = 0;
    storyShownChars = -1;
    skipHover = false;
    ResetEffects(storyFx[scene - 1]);
    if (scene == 2) ResetEffects(ship2Fx);
    else if (scene == 3) ResetEffects(ship1Fx);
    AdvanceStoryText(scene, 0);
    StopVoice(textVoice, "textPrint");
    // Story.as: Sounds.introTrack.play() (music channel, plays once, no fade in).
    if (playMusic) SetMainMusic(sndIntroTrack, RoboMusicKind::Intro, 0, false);
}

void Game::StartTitleMenu() {
    menuInitialized = true;
    titleTicks = 0;
    titleHoverBtn = -1;
    menuPageHover = -1;
    int page = PageFromScreen(screen);
    menuFromPage = menuToPage = page;
    menuAnimTicks = 0;
    notifierX = 976.f;
    ResetEffects(menuFx);
    if (screen == RoboScreen::SaveSlots) {
        slotsDirty = true;
        RefreshSlots();
    } else if (screen == RoboScreen::EnterName) {
        enterNameDraft.clear();
        ++enterNameRevision;
    } else if (screen == RoboScreen::Missions) {
        currentMission = ReadCurrentMission(saveSlot);
    }
    RefreshMenuText();
}

void Game::SkipLaunchToTitle() {
    launchStage = RoboLaunchStage::None;
    launchScene = 0;
    storyTicks = 0;
    skipHover = false;
    launchAccum = menuAccum = 0.0;
    screen = RoboScreen::Title;
    // Story skip: Story.introTrackPlay.stop(250) fades the intro track out.
    StopVoice(textVoice, "textPrint");
    FadeOutMainMusic(250);
    StartTitleMenu();
    StepMenuTick();
    UpdateMenuHover();
}

void Game::StepLaunch(float dt) {
    switch (launchStage) {
    case RoboLaunchStage::Loading: {
        launchTime += dt;
        constexpr float duration = 6.5f;
        loadingProgress = Clamp01(launchTime / 6.2f);
        float ms = launchTime * 1000.f;
        float alpha = SquareInterp(0.f, 1.f, (ms - 500.f) / 900.f);
        if (ms > 6000.f) alpha *= Clamp01(1.f - (ms - 6000.f) / 300.f);
        loadingAlpha = Clamp01(alpha);
        if (launchTime >= duration - 1e-4f) {
            loadingAlpha = 0.f;
            StartStoryScene(1, true);
            launchStage = RoboLaunchStage::Scene;
            launchTime = 0.f;
        }
        break;
    }
    case RoboLaunchStage::Scene: {
        StepStoryTick(launchScene);
        if (storyTicks >= StoryDurationTicks(launchScene)) {
            int from = launchScene;
            int to = from == 3 ? 4 : from + 1;
            launchStage = RoboLaunchStage::Transition;
            launchFromScene = from;
            launchToScene = to;
            launchNextActive = false;
            launchTransTime = 0.f;
            launchTransActiveAt = to == 4 ? 1.6f : 0.6f;
            launchTransTotal = to == 4 ? 2.0f : 1.0f;
        }
        break;
    }
    case RoboLaunchStage::Transition: {
        launchTransTime += dt;
        if (!launchNextActive) {
            StepStoryTick(launchFromScene);
            if (launchTransTime >= launchTransActiveAt - 1e-4f) {
                launchNextActive = true;
                if (launchToScene <= 3) {
                    StartStoryScene(launchToScene, false);
                    StepStoryTick(launchToScene);
                } else {
                    StartTitleMenu();
                    StepMenuTick();
                }
            }
        } else {
            if (launchToScene <= 3) StepStoryTick(launchToScene);
            else StepMenuTick();
        }
        if (launchTransTime >= launchTransTotal - 1e-4f) {
            if (launchToScene <= 3) {
                launchScene = launchToScene;
                launchStage = RoboLaunchStage::Scene;
            } else {
                launchStage = RoboLaunchStage::None;
                launchScene = 0;
                menuAccum = 0.0;
            }
        }
        break;
    }
    default:
        break;
    }
}

void Game::StepStoryTick(int scene) {
    ++storyTicks;
    if (scene >= 1 && scene <= 3) {
        auto& fx = storyFx[scene - 1];
        for (auto& e : fx) e.Advance();
        if (scene == 2) for (auto& e : ship2Fx) e.Advance();
        if (scene == 3) for (auto& e : ship1Fx) e.Advance();
        if (storyTicks == 40) textVoice = PlaySfx(sndTextPrint);
        int chars = std::clamp(int(float(storyTicks - 38) / 1.25f), 0, int(kStorySource[scene - 1].en.size()));
        if (chars != storyShownChars) AdvanceStoryText(scene, chars);
        // Typing finished: Story.finishSound() stops the typewriter clip.
        if (textVoice && chars >= int(kStorySource[scene - 1].en.size())) StopVoice(textVoice, "textPrint");
    }
}

void Game::StepMenuTick() {
    ++titleTicks;
    for (auto& e : menuFx) e.Advance();
    notifierX = 976.f + (-400.f) * SquareSquareInterp(0.f, 1.f, float(titleTicks) / 100.f);
    if (titleTicks == 10) SetMainMusic(sndMenuTrack, RoboMusicKind::Menu, 0, true);
    bool animating = menuAnimTicks < 80;
    if (animating) ++menuAnimTicks;
    if (animating || titleTicks <= 100) RefreshMenuText();
}

void Game::AdvanceStoryText(int scene, int chars) {
    storyShownChars = chars;
    if (!assets.fontChrome || scale <= 0.f) return;
    auto value = kStorySource[scene - 1].Typed(chars);
    storyText.SetEx(assets.fontChrome, value, StageToWorld({ 10.f, 84.5f }), 20.f * scale, kStoryCyan, { 0.f, 0.f }, 24.5f * scale);
    storyShadow.SetEx(assets.fontChrome, value, StageToWorld({ 11.2f, 85.7f }), 20.f * scale, kTitleShadow, { 0.f, 0.f }, 24.5f * scale);
}

void Game::LoadPrefs() {
    std::ifstream in(saveRoot / "prefs.txt");
    if (!in) return;
    std::string line;
    while (std::getline(in, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        auto key = std::string_view(line).substr(0, eq);
        bool value = line.substr(eq + 1) == "1";
        if (key == "musicpref") musicOn = value;
        else if (key == "soundpref") soundOn = value;
        else if (key == "lodpref") detailHigh = value;
    }
}

void Game::SavePrefs() const {
    std::ofstream out(saveRoot / "prefs.txt", std::ios::trunc);
    out << "musicpref=" << int(musicOn) << '\n'
        << "soundpref=" << int(soundOn) << '\n'
        << "lodpref=" << int(detailHigh) << '\n';
}

void Game::ApplyPrefs() {
    // globalMusicVolume / globalSoundVolume are 1 or 0 in the original.
    SetMusicVolume(musicOn ? 1.f : 0.f);
    SetAudioVolume(soundOn ? 1.f : 0.f);
    UpdateAudio(0.f);
}

void Game::GoMenuPage(RoboScreen target) {
    int page = PageFromScreen(target);
    if (screen == target && menuToPage == page) return;
    menuFromPage = menuToPage;
    menuToPage = page;
    menuAnimTicks = 0;
    menuPageHover = -1;
    titleHoverBtn = -1;
    screen = target;
    if (target == RoboScreen::SaveSlots) {
        slotsDirty = true;
        RefreshSlots();
    } else if (target == RoboScreen::EnterName) {
        enterNameDraft.clear();
        ++enterNameRevision;
    } else if (target == RoboScreen::Missions) {
        currentMission = ReadCurrentMission(saveSlot);
    }
    RefreshMenuText();
}

float Game::MenuSlideOffset(int page, float dx) const {
    if (menuAnimTicks >= 80) return 0.f;
    float t = Clamp01(float(menuAnimTicks) / 80.f);
    if (menuToPage == page) return dx * (1.f - std::sqrt(t));
    if (menuFromPage == page) return dx * t * t;
    return 0.f;
}

float Game::MenuSlideOffsetY(int page, float dy) const {
    if (menuAnimTicks >= 80) return 0.f;
    float t = Clamp01(float(menuAnimTicks) / 80.f);
    if (menuToPage == page) return dy * (1.f - std::sqrt(t));
    if (menuFromPage == page) return dy * t * t;
    return 0.f;
}

void Game::RefreshMenuText() {
    if (scale <= 0.f || !assets.fontTitle) return;
    int tickKey = std::min(titleTicks, 100);
    if (menuTextTicks == tickKey && menuTextAnim == menuAnimTicks && menuTextFrom == menuFromPage &&
        menuTextTo == menuToPage && menuTextSlots == slotTextRevision && menuTextMission == currentMission &&
        menuTextName == enterNameRevision && std::abs(menuTextScale - scale) < .0001f) return;
    menuTextTicks = tickKey; menuTextAnim = menuAnimTicks; menuTextFrom = menuFromPage;
    menuTextTo = menuToPage; menuTextSlots = slotTextRevision; menuTextMission = currentMission;
    menuTextName = enterNameRevision; menuTextScale = scale;
    auto setTextColored = [&](RoboText& shadow, RoboText& label, std::string_view value, XY p, float size, float shadowOffset, XY anchor, uint8_t alpha) {
        // Centre Chinese button captions in the space to the left of the star.
        if (chinese && anchor.x == 0.f) {
            p.x += 45.f;
            anchor.x = .5f;
            size = std::min(size, 22.f);
        }
        auto gold = kTitleGold; gold.a = alpha;
        auto shade = kTitleShadow; shade.a = alpha;
        shadow.SetEx(assets.fontTitle, value, StageToWorld({ p.x + shadowOffset, p.y + shadowOffset }), size * scale, shade, anchor);
        label.SetEx(assets.fontTitle, value, StageToWorld(p), size * scale, gold, anchor);
    };
    auto setText = [&](RoboText& shadow, RoboText& label, std::string_view value, XY p, float size, float shadowOffset, XY anchor) {
        setTextColored(shadow, label, value, p, size, shadowOffset, anchor, 255);
    };
    for (int i = 0; i < 3; ++i) {
        XY p = { 340.f + MenuSlideOffset(0, kMainDx[i]), (chinese ? 247.f : 249.f) + 53.f * i };
        setText(titleShadows[i], titleLabels[i], kTitleSource[i].Get(), p, 25.f, 1.5f, { 0.f, .5f });
    }
    float skipX = chinese ? 699.f : 709.f;
    float skipSize = (chinese ? 22.f : 25.f) * scale;
    skipShadow.SetEx(assets.fontTitle, Tr("SKIP", "跳过"), StageToWorld({ skipX + 1.5f, 540.5f }), skipSize, kTitleShadow, { 0.f, .5f });
    skipLabel.SetEx(assets.fontTitle, Tr("SKIP", "跳过"), StageToWorld({ skipX, 539.f }), skipSize, kTitleGold, { 0.f, .5f });
    if (assets.fontChrome)
        unregisteredLabel.SetEx(assets.fontChrome, Tr("Unregistered", "未注册"), StageToWorld({ notifierX + (chinese ? 58.f : 26.f), 533.f }), 18.f * scale, kUnregisteredGray, { 0.f, 0.f });
    for (int i = 0; i < 3; ++i) {
        XY p = { 400.f + MenuSlideOffset(1, kOptionTitleDx[i]), kOptionTitleY[i] };
        setText(optionLabelShadows[i], optionLabels[i], kOptionTitles[i].Get(), p, 32.f, 1.9f, { .5f, .5f });
    }
    for (int i = 0; i < 7; ++i) {
        XY c = OptionButtonCenter(i);
        XY p = { c.x + MenuSlideOffset(1, kOptionButtonDx[i]) - 60.f, c.y };
        setText(optionButtonShadows[i], optionButtonLabels[i], kOptionButtons[i].Get(), p, 25.f, 1.5f, { 0.f, .5f });
    }
    const float creditSizes[6] = { 48.f, chinese ? 23.f : 32.f, 32.f, chinese ? 23.f : 32.f, 32.f, chinese ? 25.f : 32.f };
    for (int i = 0; i < 6; ++i) {
        XY p = { 400.f + MenuSlideOffset(2, kCreditDx[i]), kCreditTextY[i] };
        setText(creditShadows[i], creditLabels[i], kCreditTexts[i].Get(), p, creditSizes[i], i == 0 ? 2.8f : 1.9f, { .5f, .5f });
    }
    XY back = { 400.f + MenuSlideOffset(2, kCreditDx[6]) - 60.f, kCreditBackY };
    setText(creditShadows[6], creditLabels[6], kCreditTexts[6].Get(), back, 25.f, 1.5f, { 0.f, .5f });
    for (int i = 0; i < 6; ++i) {
        std::string label = i < 5 ? (occupied[i] ? ProfileLabel(i,ReadSaveName(i)) : Tr("(EMPTY SLOT)", "新建档案")) : Tr("BACK", "返回");
        XY c = SaveSlotButtonCenter(i);
        XY p = { c.x + MenuSlideOffset(3, kSlotDx[i]) - 60.f, c.y };
        float size = i < 5 ? 22.f : 25.f;
        if (i < 5 && occupied[i]) {
            float width = assets.fontTitle->TextWidth(xx::StringU8ToU32(label), size);
            if (width > 100.f) size *= 100.f / width;
        }
        setText(slotButtonShadows[i], slotButtonLabels[i], label, p, size, i < 5 ? 1.3f : 1.5f, { 0.f, .5f });
    }
    // enterName(): title, input text and CONTINUE; all three slide down from
    // y = -600 with the 100 Hz sqrt ease.
    float nameDy = MenuSlideOffsetY(4, kNameDy);
    setText(enterNameShadows[0], enterNameLabels[0], Tr("ENTER YOUR NAME:", "请输入名字"), { 400.f, kNameTitleY + nameDy }, 48.f, 2.8f, { .5f, .5f });
    float nameWidth{};
    for (unsigned char ch : enterNameDraft) {
        if (auto* glyph = assets.fontTitle->Get(ch))
            nameWidth += glyph->xadvance * 48.f / float(assets.fontTitle->fontSize);
    }
    enterNameTextWidth = nameWidth;
    setText(enterNameShadows[1], enterNameLabels[1], enterNameDraft, { 400.f, kNameInputY + nameDy }, 48.f, 2.8f, { .5f, .5f });
    setText(enterNameShadows[2], enterNameLabels[2], Tr("CONTINUE", "继续"), { 340.f, kNameContinueY + nameDy }, 25.f, 1.5f, { 0.f, .5f });
    if (chinese) {
        setText(enterNameShadows[3], enterNameLabels[3], "可用英文字母、数字和空格，最多 12 个字符",
            { 400.f, 323.f + nameDy }, 17.f, 1.2f, { .5f, .5f });
    }
    // startButtons(): SELECT A MISSION, three episode columns and BACK.
    setText(missionTitleShadow, missionTitle, Tr("SELECT A MISSION", "选择任务"),
        { 400.f + MenuSlideOffset(5, kMissionTitleDx), kMissionTitleY }, 32.f, 1.9f, { .5f, .5f });
    constexpr int firstMissionInColumn[3] = { 0, 4, 7 };
    for (int c = 0; c < 3; ++c) {
        uint8_t alpha = firstMissionInColumn[c] <= currentMission ? uint8_t(255) : uint8_t(153);
        auto label = TrFmt("EPISODE {}", "第 {} 章", c + 1);
        XY p = { kMissionColX[c] + MenuSlideOffset(5, kMissionColDx[c]), kMissionEpisodeY };
        setTextColored(missionEpisodeShadows[c], missionEpisodeLabels[c], label, p, 32.f, 1.9f, { .5f, .5f }, alpha);
    }
    for (int i = 0; i < 10; ++i) {
        XY c = MissionButtonCenter(i);
        XY p = { c.x + MenuSlideOffset(5, kMissionColDx[MissionColumn(i)]) - 60.f, c.y };
        auto label = TrFmt("MISSION {}", "任务 {}", i + 1);
        uint8_t alpha = i <= currentMission ? uint8_t(255) : uint8_t(128);
        setTextColored(missionButtonShadows[i], missionButtonLabels[i], label, p, 25.f, 1.5f, { 0.f, .5f }, alpha);
    }
    XY ending = MissionEndingCenter();
    XY endingText = { ending.x + MenuSlideOffset(5, kMissionColDx[2]) - 60.f, ending.y };
    setText(missionButtonShadows[10], missionButtonLabels[10], Tr("ENDING", "结局"), endingText, 25.f, 1.5f, { 0.f, .5f });
    setText(missionButtonShadows[11], missionButtonLabels[11], Tr("BACK", "返回"),
        { 400.f + MenuSlideOffset(5, kMissionBackDx) - 60.f, kMissionBackY }, 25.f, 1.5f, { 0.f, .5f });
}

void Game::UpdateMenuPageInput(bool click) {
    auto m = WorldToStage(mousePos);
    auto hit = [&](XY c) {
        return std::abs(m.x - c.x) <= kMenuButtonHalfW && std::abs(m.y - c.y) <= kMenuButtonHalfH;
    };
    if (screen == RoboScreen::EnterName) {
        bool changed = false;
        auto append = [&](char ch) {
            if (enterNameDraft.size() < size_t(kNameMaxChars)) {
                enterNameDraft.push_back(ch);
                changed = true;
            }
        };
        if (keyboard[GLFW_KEY_BACKSPACE].Once() && !enterNameDraft.empty()) {
            enterNameDraft.pop_back();
            changed = true;
        }
        if (keyboard[GLFW_KEY_SPACE].Once()) append(' ');
        for (int i = 0; i < 26; ++i) if (keyboard[GLFW_KEY_A + i].Once()) append(char('A' + i));
        for (int i = 0; i < 10; ++i) if (keyboard[GLFW_KEY_0 + i].Once()) append(char('0' + i));
        if (changed) {
            ++enterNameRevision;
            RefreshMenuText();
        }
        bool submit = keyboard[GLFW_KEY_ENTER].Once() || (click && hit({ 400.f, kNameContinueY }));
        if (submit && !enterNameDraft.empty()) {
            CreateProfileWithName(saveSlot, enterNameDraft);
            if (!saveError) {
                missionsReturnPage = enterNameReturnPage;
                GoMenuPage(RoboScreen::Missions);
            }
        }
        return;
    }
    if (screen == RoboScreen::Missions) {
        if (keyboard[GLFW_KEY_ESCAPE].Once()) {
            GoMenuPage(missionsReturnPage == 3 ? RoboScreen::SaveSlots : RoboScreen::Title);
            return;
        }
        if (!click) return;
        for (int i = 0; i < 10; ++i) {
            if (i <= currentMission && hit(MissionButtonCenter(i))) {
                StartMission(i);
                return;
            }
        }
        if (currentMission >= 10 && hit(MissionEndingCenter())) {
            // MainMenu.missions(): ENDING pushes the End scene (lifetime totals).
            screen = RoboScreen::End;
            ReadSaveTotals(saveSlot, endCash, endKills);
            titleHoverBtn = -1;
            menuPageHover = -1;
            RefreshDynamicText();
            return;
        }
        if (hit(MissionBackCenter())) GoMenuPage(missionsReturnPage == 3 ? RoboScreen::SaveSlots : RoboScreen::Title);
        return;
    }
    if (keyboard[GLFW_KEY_ESCAPE].Once() || keyboard[GLFW_KEY_ENTER].Once()) { GoMenuPage(RoboScreen::Title); return; }
    if (!click) return;
    if (screen == RoboScreen::Help) {
        for (int i = 0; i < 6; ++i) if (hit(OptionButtonCenter(i))) {
            bool value = (i & 1) != 0;
            if (i < 2) musicOn = value;
            else if (i < 4) soundOn = value;
            else detailHigh = value;
            ApplyPrefs();
            SavePrefs();
            return;
        }
        if (hit(OptionButtonCenter(6))) GoMenuPage(RoboScreen::Title);
    } else if (screen == RoboScreen::Credits) {
        if (hit({ 400.f, kCreditBackY })) GoMenuPage(RoboScreen::Title);
    }
}

void Game::UpdateSaveSlotsInput(bool click) {
    auto m = WorldToStage(mousePos);
    auto hit = [&](XY c) {
        return std::abs(m.x - c.x) <= kMenuButtonHalfW && std::abs(m.y - c.y) <= kMenuButtonHalfH;
    };
    if (deleteConfirm) {
        if (keyboard[GLFW_KEY_ESCAPE].Once() || keyboard[GLFW_KEY_N].Once() || (click && HitButton({ 505, 365 }, { 180, 42 }))) { deleteConfirm = saveError = false; return; }
        if (keyboard[GLFW_KEY_ENTER].Once() || keyboard[GLFW_KEY_Y].Once() || (click && HitButton({ 295, 365 }, { 180, 42 }))) { ResetSave(); deleteConfirm = false; return; }
        return;
    }
    if (editingSaveName) {
        if (keyboard[GLFW_KEY_ENTER].Once() || (click && HitButton({ 295, 365 }, { 180, 42 }))) { CommitSaveNameEdit(); return; }
        if (keyboard[GLFW_KEY_ESCAPE].Once() || (click && HitButton({ 505, 365 }, { 180, 42 }))) { CancelSaveNameEdit(); return; }
        if (keyboard[GLFW_KEY_BACKSPACE].Once()) { if (!saveNameDraft.empty()) saveNameDraft.pop_back(); slotsDirty = true; return; }
        if (keyboard[GLFW_KEY_SPACE].Once() && saveNameDraft.size() < 20) { saveNameDraft.push_back(' '); slotsDirty = true; return; }
        for (int i = 0; i < 26 && saveNameDraft.size() < 20; ++i) if (keyboard[GLFW_KEY_A + i].Once()) { saveNameDraft.push_back(char('A' + i)); slotsDirty = true; return; }
        for (int i = 0; i < 10 && saveNameDraft.size() < 20; ++i) if (keyboard[GLFW_KEY_0 + i].Once()) { saveNameDraft.push_back(char('0' + i)); slotsDirty = true; return; }
        return;
    }
    if (keyboard[GLFW_KEY_ESCAPE].Once()) { GoMenuPage(RoboScreen::Title); return; }
    for (int i = 0; i < 5; ++i) if (keyboard[GLFW_KEY_1 + i].Once()) { SelectSaveSlot(i); BeginGame(); return; }
    if (keyboard[GLFW_KEY_UP].Once()) SelectSaveSlot((saveSlot + 4) % 5);
    if (keyboard[GLFW_KEY_DOWN].Once()) SelectSaveSlot((saveSlot + 1) % 5);
    if (keyboard[GLFW_KEY_DELETE].Once() && occupied[saveSlot]) { slotsDirty = deleteConfirm = true; return; }
    if (keyboard[GLFW_KEY_F2].Once() || keyboard[GLFW_KEY_N].Once()) { BeginSaveNameEdit(); return; }
    auto openSlot = [&](int i) {
        SelectSaveSlot(i);
        if (occupied[i]) { missionsReturnPage = 3; GoMenuPage(RoboScreen::Missions); }
        else { enterNameReturnPage = 3; GoMenuPage(RoboScreen::EnterName); }
    };
    if (keyboard[GLFW_KEY_ENTER].Once()) { openSlot(saveSlot); return; }
    if (!click) return;
    for (int i = 0; i < 5; ++i) if (hit(SaveSlotButtonCenter(i))) { openSlot(i); return; }
    if (hit(SaveSlotButtonCenter(5))) GoMenuPage(RoboScreen::Title);
}

void Game::RefreshStoryText() {
    if (launchScene < 1 || launchScene > 3) return;
    if (storyShownChars < 0) storyShownChars = 0;
    AdvanceStoryText(launchScene, storyShownChars);
}

void Game::UpdateMenuHover() {
    titleHoverBtn = -1;
    menuPageHover = -1;
    skipHover = false;
    if (launchStage != RoboLaunchStage::None) {
        bool activeIntro = launchStage == RoboLaunchStage::Scene ||
            (launchStage == RoboLaunchStage::Transition && launchNextActive && launchToScene <= 3);
        if (activeIntro) {
            auto m = WorldToStage(mousePos);
            skipHover = m.x >= 674.f && m.x <= 794.f && m.y >= 517.f && m.y <= 558.f;
        }
        return;
    }
    auto m = WorldToStage(mousePos);
    if (screen == RoboScreen::Title) {
        for (int i = 0; i < 3; ++i) {
            float x0 = 320.f, y0 = 225.f + 53.f * i;
            if (m.x >= x0 && m.x <= x0 + 161.f && m.y >= y0 && m.y <= y0 + 45.f) {
                titleHoverBtn = i;
                break;
            }
        }
    } else if (screen == RoboScreen::Help) {
        for (int i = 0; i < 7; ++i) {
            XY c = OptionButtonCenter(i);
            if (std::abs(m.x - c.x) <= kMenuButtonHalfW && std::abs(m.y - c.y) <= kMenuButtonHalfH) {
                menuPageHover = i;
                break;
            }
        }
    } else if (screen == RoboScreen::Credits) {
        if (std::abs(m.x - 400.f) <= kMenuButtonHalfW && std::abs(m.y - kCreditBackY) <= kMenuButtonHalfH)
            menuPageHover = 0;
    } else if (screen == RoboScreen::SaveSlots) {
        for (int i = 0; i < 6; ++i) {
            XY c = SaveSlotButtonCenter(i);
            if (std::abs(m.x - c.x) <= kMenuButtonHalfW && std::abs(m.y - c.y) <= kMenuButtonHalfH) {
                menuPageHover = i;
                break;
            }
        }
    } else if (screen == RoboScreen::EnterName) {
        if (std::abs(m.x - 400.f) <= kMenuButtonHalfW && std::abs(m.y - kNameContinueY) <= kMenuButtonHalfH)
            menuPageHover = 0;
    } else if (screen == RoboScreen::Missions) {
        for (int i = 0; i < 10 && i <= currentMission; ++i) {
            XY c = MissionButtonCenter(i);
            if (std::abs(m.x - c.x) <= kMenuButtonHalfW && std::abs(m.y - c.y) <= kMenuButtonHalfH) {
                menuPageHover = i;
                break;
            }
        }
        if (menuPageHover < 0 && currentMission >= 10) {
            XY c = MissionEndingCenter();
            if (std::abs(m.x - c.x) <= kMenuButtonHalfW && std::abs(m.y - c.y) <= kMenuButtonHalfH)
                menuPageHover = 10;
        }
        if (menuPageHover < 0) {
            XY c = MissionBackCenter();
            if (std::abs(m.x - c.x) <= kMenuButtonHalfW && std::abs(m.y - c.y) <= kMenuButtonHalfH)
                menuPageHover = 11;
        }
    }
}

void Game::UpdateLaunchInput() {
    bool click = mouse[GLFW_MOUSE_BUTTON_LEFT] && !mousePrev;
    mousePrev = bool(mouse[GLFW_MOUSE_BUTTON_LEFT]);
    if (launchStage == RoboLaunchStage::Loading) {
        if (keyboard[GLFW_KEY_ESCAPE].Once() || keyboard[GLFW_KEY_ENTER].Once() || click) SkipLaunchToTitle();
        return;
    }
    bool activeIntro = launchStage == RoboLaunchStage::Scene ||
        (launchStage == RoboLaunchStage::Transition && launchNextActive && launchToScene <= 3);
    if (!activeIntro) return;
    auto m = WorldToStage(mousePos);
    bool hitSkip = m.x >= 674.f && m.x <= 794.f && m.y >= 517.f && m.y <= 558.f;
    skipHover = hitSkip;
    if ((click && hitSkip) || keyboard[GLFW_KEY_ESCAPE].Once() || keyboard[GLFW_KEY_ENTER].Once()) SkipLaunchToTitle();
}

void Game::DrawBlackOverlay(float alpha) {
    alpha = Clamp01(alpha);
    if (alpha <= .001f) return;
    DrawRectStage({ 400.f, 300.f }, { 800.f, 600.f }, { 0, 0, 0, uint8_t(std::lround(alpha * 255.f)) }, 0.f);
}

void Game::DrawStageCorners() {
    if (!assets.loadingCorner.tex || probeNoImages) return;
    auto white = xx::RGBA8_White;
    DrawFrameStage(assets.loadingCorner, { 0.f, 0.f }, { 0.f, 0.f }, { 1.f, 1.f }, white, 0.f);
    DrawFrameStage(assets.loadingCorner, { 0.f, 600.f }, { 0.f, 0.f }, { 1.f, 1.f }, white, -kPi * .5f);
    DrawFrameStage(assets.loadingCorner, { 800.f, 0.f }, { 0.f, 0.f }, { 1.f, 1.f }, white, kPi * .5f);
    DrawFrameStage(assets.loadingCorner, { 800.f, 600.f }, { 0.f, 0.f }, { 1.f, 1.f }, white, kPi);
}

void Game::DrawLoading() {
    DrawBlackOverlay(1.f);
    if (probeNoImages) return;
    if (assets.loadingImage.tex && loadingAlpha > .001f) {
        uint8_t v = uint8_t(std::lround(Clamp01(loadingAlpha) * 255.f));
        DrawFrameStage(assets.loadingImage, { 0.f, 0.f }, { 0.f, 0.f }, { 1.f, 1.f }, { v, v, v, v });
    }
    if (assets.loadingBar.tex && loadingProgress > .001f && loadingAlpha > .001f) {
        auto previousBlend = blend;
        BlendFunc({ xx::BlendFactor::One, xx::BlendFactor::One, xx::BlendOp::Add });
        uint8_t v = uint8_t(std::lround(Clamp01(loadingAlpha) * 255.f));
        Quad().Draw(assets.loadingBar.tex, assets.loadingBar.uvRect, StageToWorld({ 71.f, 528.f }), { 0.f, 0.f },
            { loadingProgress * scale, scale }, 0.f, 1.f, { v, v, v, 255 });
        BlendFunc(previousBlend);
    }
    DrawStageCorners();
}

void Game::DrawStageEffectList(std::vector<StageEffect>& effects, XY offset, float alpha, bool applyMenuLod) {
    if (probeNoImages) return;
    auto previousBlend = blend;
    for (auto& e : effects) {
        if (applyMenuLod && !detailHigh && e.frame.uvRect.w < 600) continue;
        float a = Clamp01(e.alpha * alpha);
        if (!e.frame.tex || a <= .001f) continue;
        XY pos = StageToWorld({ e.x + offset.x, e.y + offset.y });
        XY s = { e.scaleX * scale, e.scaleY * scale };
        float rot = DegToRad(e.rotation);
        uint8_t v = uint8_t(std::lround(a * 255.f));
        if (e.additive) {
            BlendFunc({ xx::BlendFactor::One, xx::BlendFactor::One, xx::BlendOp::Add });
            Quad().Draw(e.frame.tex, e.frame.uvRect, pos, { .5f, .5f }, s, rot, 1.f, { v, v, v, 255 });
        } else {
            BlendFunc(blendDefault);
            Quad().Draw(e.frame.tex, e.frame.uvRect, pos, { .5f, .5f }, s, rot, 1.f, { v, v, v, v });
        }
    }
    BlendFunc(previousBlend);
}

void Game::DrawIntroScene(int scene, float overlay) {
    if (scene < 1 || scene > 3) return;
    DrawStageEffectList(storyFx[scene - 1]);
    if (!probeNoText) {
        storyShadow.DrawCached();
        storyText.DrawCached();
    }
    float shipX = -50.f + 350.f * (float(storyTicks) / 700.f);
    if (scene == 2) {
        if (assets.storyShip2.tex && !probeNoImages) DrawFrameStage(assets.storyShip2, { shipX, 500.f }, { .5f, .5f });
        DrawStageEffectList(ship2Fx, { shipX, 500.f });
    } else if (scene == 3) {
        if (assets.storyShip1.tex && !probeNoImages) DrawFrameStage(assets.storyShip1, { shipX, 400.f }, { .5f, .5f });
        DrawStageEffectList(ship1Fx, { shipX, 400.f });
    }
    if (!probeNoImages) {
        auto& button = skipHover ? assets.levelOKOver : assets.levelOK;
        DrawFrameStage(button, { 674.f, 517.f }, { 0.f, 0.f });
    }
    if (!probeNoText) {
        skipShadow.DrawCached();
        skipLabel.DrawCached();
    }
    float fade = overlay;
    if (scene == 1) fade = std::max(fade, Clamp01(1.f - .02f * float(storyTicks)));
    DrawBlackOverlay(fade);
}

void Game::DrawTitleButton(int index, XY topLeft) {
    bool hover = titleHoverBtn == index;
    bool down = hover && mouse[GLFW_MOUSE_BUTTON_LEFT];
    if (hover) {
        if (down) DrawFrameStage(assets.titleButtonOver, { topLeft.x + 4.025f, topLeft.y + 1.125f }, { 0.f, 0.f }, { .95f, .95f });
        else DrawFrameStage(assets.titleButtonOver, topLeft, { 0.f, 0.f });
    } else {
        DrawFrameStage(assets.titleButton, topLeft, { 0.f, 0.f });
    }
}

void Game::DrawMenuButtonVisual(XY center, bool overImage, bool selectedGlow, bool hoverGlow, bool down) {
    if (!assets.titleButton.tex) return;
    if ((selectedGlow || hoverGlow) && assets.titleButtonGlow.tex) {
        // Outline-style highlight hugging the button silhouette (original
        // selected: GlowFilter 0xFFCD00; hover: white glow on the dim button).
        auto tint = selectedGlow ? xx::RGBA8{ 255, 145, 0, 255 } : xx::RGBA8{ 255, 255, 255, 140 };
        XY s = down ? XY{ .95f, .95f } : XY{ 1.f, 1.f };
        DrawFrameStage(assets.titleButtonGlow, center, { .5f, .5f }, s, tint);
    }
    auto& frame = overImage ? assets.titleButtonOver : assets.titleButton;
    if (down) DrawFrameStage(frame, center, { .5f, .5f }, { .95f, .95f });
    else DrawFrameStage(frame, center, { .5f, .5f });
}

void Game::DrawMenuItems() {
    auto drawPage = [&](int page) {
        bool active = page == menuToPage;
        if (page == 0) {
            if (!probeNoImages) {
                for (int i = 0; i < 3; ++i) {
                    float sx = MenuSlideOffset(0, kMainDx[i]);
                    DrawTitleButton(i, { 320.f + sx, 225.f + 53.f * i });
                }
            }
            if (!probeNoText) {
                for (int i = 0; i < 3; ++i) {
                    titleShadows[i].DrawCached();
                    titleLabels[i].DrawCached();
                }
            }
        } else if (page == 1) {
            bool selected[6] = { !musicOn, musicOn, !soundOn, soundOn, !detailHigh, detailHigh };
            if (!probeNoImages) {
                for (int i = 0; i < 7; ++i) {
                    XY c = OptionButtonCenter(i);
                    c.x += MenuSlideOffset(1, kOptionButtonDx[i]);
                    bool hover = active && menuPageHover == i;
                    bool down = hover && mouse[GLFW_MOUSE_BUTTON_LEFT];
                    if (i == 6) DrawMenuButtonVisual(c, hover, false, false, down);
                    else DrawMenuButtonVisual(c, selected[i], selected[i], hover && !selected[i], down);
                }
            }
            if (!probeNoText) {
                for (int i = 0; i < 3; ++i) {
                    optionLabelShadows[i].DrawCached();
                    optionLabels[i].DrawCached();
                }
                for (int i = 0; i < 7; ++i) {
                    optionButtonShadows[i].DrawCached();
                    optionButtonLabels[i].DrawCached();
                }
            }
        } else if (page == 2) {
            if (!probeNoImages) {
                XY c = { 400.f + MenuSlideOffset(2, kCreditDx[6]), kCreditBackY };
                bool hover = active && menuPageHover == 0;
                bool down = hover && mouse[GLFW_MOUSE_BUTTON_LEFT];
                DrawMenuButtonVisual(c, hover, false, false, down);
            }
            if (!probeNoText) {
                for (int i = 0; i < 7; ++i) {
                    creditShadows[i].DrawCached();
                    creditLabels[i].DrawCached();
                }
            }
        } else if (page == 3) {
            if (!probeNoImages) {
                for (int i = 0; i < 6; ++i) {
                    XY c = SaveSlotButtonCenter(i);
                    c.x += MenuSlideOffset(3, kSlotDx[i]);
                    bool hover = active && menuPageHover == i;
                    bool down = hover && mouse[GLFW_MOUSE_BUTTON_LEFT];
                    DrawMenuButtonVisual(c, hover, false, false, down);
                }
            }
            if (!probeNoText) {
                for (int i = 0; i < 6; ++i) {
                    slotButtonShadows[i].DrawCached();
                    slotButtonLabels[i].DrawCached();
                }
            }
        } else if (page == 4) {
            float dy = MenuSlideOffsetY(4, kNameDy);
            if (!probeNoImages) {
                XY c = { 400.f, kNameContinueY + dy };
                bool hover = active && menuPageHover == 0;
                bool down = hover && mouse[GLFW_MOUSE_BUTTON_LEFT];
                DrawMenuButtonVisual(c, hover, false, false, down);
            }
            if (!probeNoText) {
                for (size_t i = 0; i < enterNameLabels.size(); ++i) {
                    enterNameShadows[i].DrawCached();
                    enterNameLabels[i].DrawCached();
                }
                if (active && (titleTicks / 25) % 2 == 0) {
                    float caretX = 400.f + enterNameTextWidth * .5f + 4.f;
                    DrawRectStage({ caretX, kNameInputY + dy }, { 3.f, 40.f }, kTitleGold, 0.f);
                }
            }
        } else {
            if (!probeNoImages) {
                for (int i = 0; i < 10; ++i) {
                    XY c = MissionButtonCenter(i);
                    c.x += MenuSlideOffset(5, kMissionColDx[MissionColumn(i)]);
                    if (i > currentMission) {
                        DrawFrameStage(assets.titleButton, c, { .5f, .5f }, { 1.f, 1.f }, { 128, 128, 128, 128 });
                    } else {
                        bool hover = active && menuPageHover == i;
                        bool down = hover && mouse[GLFW_MOUSE_BUTTON_LEFT];
                        DrawMenuButtonVisual(c, hover, false, false, down);
                    }
                }
                if (currentMission >= 10) {
                    XY c = MissionEndingCenter();
                    c.x += MenuSlideOffset(5, kMissionColDx[2]);
                    bool hover = active && menuPageHover == 10;
                    bool down = hover && mouse[GLFW_MOUSE_BUTTON_LEFT];
                    DrawMenuButtonVisual(c, hover, false, false, down);
                }
                XY back = MissionBackCenter();
                back.x += MenuSlideOffset(5, kMissionBackDx);
                bool hover = active && menuPageHover == 11;
                bool down = hover && mouse[GLFW_MOUSE_BUTTON_LEFT];
                DrawMenuButtonVisual(back, hover, false, false, down);
            }
            if (!probeNoText) {
                missionTitleShadow.DrawCached();
                missionTitle.DrawCached();
                for (int c = 0; c < 3; ++c) {
                    missionEpisodeShadows[c].DrawCached();
                    missionEpisodeLabels[c].DrawCached();
                }
                for (int i = 0; i < 10; ++i) {
                    missionButtonShadows[i].DrawCached();
                    missionButtonLabels[i].DrawCached();
                }
                if (currentMission >= 10) {
                    missionButtonShadows[10].DrawCached();
                    missionButtonLabels[10].DrawCached();
                }
                missionButtonShadows[11].DrawCached();
                missionButtonLabels[11].DrawCached();
            }
        }
    };
    if (menuAnimTicks < 80 && menuFromPage != menuToPage) drawPage(menuFromPage);
    drawPage(menuToPage);
}

void Game::DrawTitleScene(bool controls) {
    DrawStageEffectList(menuFx, {}, 1.f, true);
    if (!controls) return;
    DrawMenuItems();
    if (!probeNoImages) {
        DrawFrameStage(assets.unlockPanel, { notifierX - 27.f, 529.f }, { 0.f, 0.f });
    }
    if (!probeNoText) unregisteredLabel.DrawCached();
    if (!probeNoImages) {
        DrawFrameStage(assets.unlockButton, { notifierX, 553.f }, { 0.f, 0.f });
    }
}
