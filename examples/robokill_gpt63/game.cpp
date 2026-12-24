#include "pch.h"
#include "game.h"
#include "crashlog.h"
#include "xx_capture.h"
#include <cstdlib>

Game gg;

namespace {
constexpr xx::RGBA8 kGold{ 255, 205, 70, 255 };
constexpr xx::RGBA8 kLevelGold{ 255, 170, 0, 255 };       // 0xFFAA00 (GameObject defaultCol)
constexpr xx::RGBA8 kLevelMaxGold{ 255, 214, 35, 255 };   // 0xFFD623 (16766499)
constexpr xx::RGBA8 kLevelNumberGold{ 255, 200, 0, 255 }; // 0xFFC800 (16762880)
// InventoryScreen.LevelUp.slide: sqrt slide-in from (0,-600) over 15 ticks.
float LevelUpSlideY(int ticks) {
    float p = std::clamp(ticks / 15.f, 0.f, 1.f);
    return -600.f * (1.f - std::sqrt(p));
}
constexpr xx::RGBA8 kBlue{ 40, 145, 220, 255 };
constexpr xx::RGBA8 kPanel{ 5, 13, 28, 235 };
constexpr float kPi = 3.14159265358979323846f;
constexpr std::string_view kCommTexts[10]{
    "THE MAIN LIFT IS OFFLINE.     \nTRY AND FIND A SERVICE LIFT TO DECK 1.         \nGOOD LUCK.",
    "OK, WE NEED TO SET UP A BASE OF OPERATIONS ON THIS DECK.      \nYOUR MISSION PLAN IS TO ... *(GARBLED TAUNT)*",
    "LOCATE AND DESTROY THE FOUR MANUFACTURING UNITS ON THIS DECK.",
    "THIS IS THE POWER GENERATION FACILITY. \nFIND THE MAIN CONTROL COMPUTER AND SHUT IT DOWN.",
    "I'M GETTING DISTRESS CALLS FROM SURVIVORS TRAPPED IN THE SHUTTLE BAYS.    \nDO WHATEVER YOU CAN TO HELP THEM.",
    "FIND AND SECURE THE DECK LIFT AND DESTROY ALL TARGETS OF OPPORTUNITY. ",
    "MAYDAY.         \nWE ARE UNDER ATTACK. WE NEED YOUR ASSISTANCE. \nGET TO THE DOCKS IMMEDIATELY.",
    "THE ENEMY ARE PREPARING ASSASSIN BOTS TO USE AGAINST YOU.   \nHUNT THEM DOWN BEFORE THEY COME ONLINE.",
    "BEFORE YOU MOVE UP TO THE COMMAND DECK, RAID THE ARMOURY. \nTHERE ARE FOUR RARE WEAPONS TO FIND.",
    "WE'RE GETTING MASSIVE ROBOT PRODUCTION READINGS FROM THE DECKS BELOW.\nWE CANNOT STOP THEM.\nFIND THE COMMAND ROOM AND SET A COURSE FOR THE SUN.",
};
}

XY Game::StageOrigin() const {
    return { (windowSize.x - cStageW * scale) * .5f, (windowSize.y - cStageH * scale) * .5f };
}

XY Game::StageToWorld(XY p) const {
    auto o = StageOrigin();
    return { o.x + p.x * scale, o.y + p.y * scale };
}

XY Game::WorldToStage(XY p) const {
    auto o = StageOrigin();
    return { (p.x - o.x) / std::max(scale, .001f), (p.y - o.y) / std::max(scale, .001f) };
}

xx::Frame Game::LoadFrame(std::string_view name) {
    auto local = std::filesystem::path("assets/images") / std::string(name);
    auto source = std::filesystem::path("examples/robokill_gpt63/assets/images") / std::string(name);
    if (std::filesystem::exists(local)) return TryLoadFrame(local.string());
    if (std::filesystem::exists(source)) return TryLoadFrame(source.string());
    return {};
}

xx::Shared<xx::SoundSource> Game::LoadSound(std::string_view name, bool looping) {
    auto local = std::filesystem::path("assets/sounds") / std::string(name);
    auto source = std::filesystem::path("examples/robokill_gpt63/assets/sounds") / std::string(name);
    if (std::filesystem::exists(local)) return TryLoadSoundSource(local.string(), looping);
    if (std::filesystem::exists(source)) return TryLoadSoundSource(source.string(), looping);
    return {};
}

namespace {
std::vector<RoboRoomDef> const& EpisodeRooms(int episode) {
    switch (episode) {
    case 0: return roboEpisode0; case 1: return roboEpisode1; case 2: return roboEpisode2;
    case 3: return roboEpisode3; case 4: return roboEpisode4; case 5: return roboEpisode5;
    case 6: return roboEpisode6; case 7: return roboEpisode7; case 8: return roboEpisode8;
    default: return roboEpisode9;
    }
}
}

void Game::Init() {
    title = "Robokill - native C++23 port";
    designSize = minSize = { cStageW, cStageH };
    windowSize = { 1000, 750 };
    clearColor = { 2, 5, 12, 255 };
    outputConfig.vsync = !campaignTest && !headless;
    if (headless || campaignTest) outputConfig.maxFrameRate = 60.f;
#if defined(_WIN32)
    wchar_t* local = nullptr; size_t localLen = 0;
    if (_wdupenv_s(&local, &localLen, L"LOCALAPPDATA") == 0 && local) {
        saveRoot = std::filesystem::path(local) / "xx12" / "Robokill";
        free(local);
    } else saveRoot = std::filesystem::path("robokill_profiles");
#else
    if (auto local = std::getenv("LOCALAPPDATA")) saveRoot = std::filesystem::path(local) / "xx12" / "Robokill";
    else saveRoot = std::filesystem::path("robokill_profiles");
#endif
    std::error_code crashDirectoryError;
    std::filesystem::create_directories(saveRoot,crashDirectoryError);
    RoboSetCrashDirectory(saveRoot);
    LoadPrefs();
    ApplyPrefs();
    outputConfig.onDeviceDiagnostic = [](std::string const& report) {
        RoboCrashCheckpoint(std::format("device lost tick={} screen={} episode={} room={},{} player={},{} "
            "shield={} enemies={} bullets={} blocks={} drops={} credits={} gear={},{},{},{}",
            gg.gameTicks, int(gg.screen), gg.episode, gg.roomX, gg.roomY, gg.player.x, gg.player.y,
            gg.shield, gg.enemies.size(), gg.bullets.size(), gg.blocks.size(), gg.drops.size(), gg.credits,
            gg.gear[0].id, gg.gear[1].id, gg.gear[2].id, gg.gear[3].id));
        RoboWriteCrashReport(report);
    };
    if (traceInput) traceChannel = xx::LogOpenChannel(
        std::format("robokill-interaction-{}", testInstance.empty() ? "default" : testInstance),
        saveRoot / "interaction.log");
    RoboCrashCheckpoint(std::format("init instance={} saveRoot={} slot={} speed={:.2f} density={:.2f} crashDirectory={}",
        testInstance.empty()?"default":testInstance,saveRoot.string(),saveSlot,simulationSpeed,enemyDensity,
        crashDirectoryError ? crashDirectoryError.value() : 0));
    if (!headless || !traceInput || !saveRoot.parent_path().parent_path().filename().string().starts_with("robokill-test-"))
    {
        deviceLossAfter = -1;
        startupProbe.clear();
    }
    if (headless && traceInput) {
        outputConfig.onDeviceAttempt = [](UINT index, DXGI_ADAPTER_DESC1 const& desc, UINT attempt, HRESULT hr) {
            auto entry = std::format("pid={} adapter={} vendor=0x{:04X} device=0x{:04X} luid={:08X}{:08X} "
                                     "attempt={} hr=0x{:08X} selected={}",
                GetCurrentProcessId(), index, desc.VendorId, desc.DeviceId,
                UINT(desc.AdapterLuid.HighPart), desc.AdapterLuid.LowPart, attempt, UINT(hr), int(SUCCEEDED(hr)));
            RoboCrashCheckpoint(entry);
            std::ofstream(gg.saveRoot / "adapter.log", std::ios::app) << entry << '\n';
        };
    }
    if (!startupProbe.empty()) {
        outputConfig.vsync = true; // Match manual launches on the hidden desktop.
        outputConfig.maxFrameRate = 0;
        if (startupProbe.find("sdr") != std::string::npos) outputConfig.mode = xx::DXOutputMode::SDR;
        if (startupProbe.find("ascii") != std::string::npos)
            for (char32_t c = 32; c < 127; ++c) sysFontChars.push_back(c);
        probeNoSdf = startupProbe.contains("no-sdf");
        probeNoText = startupProbe.contains("no-text");
        probeNoImages = startupProbe.contains("no-images");
        probeClearOnly = startupProbe.contains("clear-only");
        ProbeStage("init");
    }
    if (startupProbe.find("no-save") == std::string::npos)
        SelectSaveSlot(requestedSaveSlot >= 0 ? requestedSaveSlot : 0);
    if (campaignTest) {
        auto base=saveRoot.parent_path().parent_path().filename().string();
        if (!base.starts_with("robokill-test-") || !traceInput || !headless ||
            std::filesystem::exists(savePath) || requestedRoom || requestedEpisode>=0 || requestedWeapon>=0) {
            running=false;
            return;
        }
        rng.seed(12345);
    }
    if (resetSaveRequested) {
        screen = RoboScreen::SaveSlots;
        std::error_code ec;
        deleteConfirm = std::filesystem::exists(savePath,ec);
    }

}

// The isolated startup test can hold one or several points without allowing
// the message pump to submit additional frames. Never wait for the GPU here.
void Game::ProbeStage(std::string_view stage) {
    if (startupProbe.empty()) return;
    auto device = xx::DX12GetDevice();
    auto record = [&](std::string_view event) {
        auto reason = device ? device->GetDeviceRemovedReason() : S_OK;
        std::ofstream(saveRoot / "startup.log", std::ios::app)
            << std::format("{} {} {} frame={} reason=0x{:08X}\n", GetTickCount64(), event, stage, probeFrame, UINT(reason));
    };
    record("reach");
    if (("," + startupProbe + ",").find(std::format(",{},", stage)) == std::string::npos) return;
    auto release = saveRoot / std::format("release-{}", stage);
    auto deadline = GetTickCount64() + 30000;
    while (!std::filesystem::exists(release)) {
        if (device && FAILED(device->GetDeviceRemovedReason())) { record("removed"); return; }
        if (GetTickCount64() >= deadline) { record("timeout"); return; }
        Sleep(20);
    }
    record("resume");
}

void Game::Delay() {
    if (startupProbe.empty()) return;
    if (++probeFrame == 1) {
        ProbeStage("presented");
        if (startupProbe.find("retired") != std::string::npos) {
            xx::DX12WaitIdle();
            ProbeStage("retired");
        }
    }
    if (probeFrame == 10 || probeFrame == 60 || probeFrame == 120) ProbeStage("running");
}

void Game::LoadGraphicsAssets() {
    LoadFrontendAssets();
    if (startupProbe.find("menu-only") != std::string::npos) return;
    LoadCombatAssets();
    LoadInventoryAssets();
    LoadSoundBank();
    for (int i=0;i<6;++i) assets.playerHead[i]=LoadFrame(std::format("player_head{:03}.png",i+1));
    for (int i=0;i<20;++i) assets.playerLegs[i]=LoadFrame(std::format("player_legs{:03}.png",i+1));
    assets.riot=LoadFrame("riotshield.png");
    assets.levelFrame=LoadFrame("levelup_frame.png");
    assets.levelOK=LoadFrame("levelup_ok.png");
    assets.levelStar=LoadFrame("levelup_star.png");
    assets.levelStar2=LoadFrame("levelup_star2.png");
    assets.flare=LoadFrame("flare_1.png");
    assets.uncommonGlow=LoadFrame("uncommon_glow.png");
    assets.rareGlow=LoadFrame("rare_glow.png");
    assets.enemyBullet = LoadFrame("gruntbullet.png");
    assets.door = LoadFrame("door001.png");
    assets.invButton = LoadFrame("button_inv.png");
    assets.mapButton = LoadFrame("button_map.png");
    assets.menuButton = LoadFrame("button_menu.png");
    assets.shield = LoadFrame("shield_full.png");
    assets.xp = LoadFrame("xp_full.png");
    assets.inventory = LoadFrame("inventory.png");
    assets.controls = LoadFrame("control.png");
    assets.mapRoom = LoadFrame("map_room1.png");
    assets.mapComplete = LoadFrame("map_complete.png");
    assets.mapHere=LoadFrame("map_room3.png");
    assets.mapGoal=LoadFrame("map_uncomplete.png");
    assets.mapHidden=LoadFrame("map_room2.png");
    assets.mapShop=LoadFrame("map_teleporter_base.png");
    assets.mapPortal=LoadFrame("map_teleporter.png");
}

void Game::GfxInit() {
    ProbeStage("font");
    LoadGraphicsAssets();
    ProbeStage("assets");
    if (startupProbe.find("uploaded") != std::string::npos) {
        xx::DX12WaitIdle();
        ProbeStage("uploaded");
    }
    if (verifyRooms) VerifyRooms();
    if (!started && screen >= RoboScreen::Game) {
        auto target = screen;
        BeginGame();
        if (!completed) screen = target;
        if (screen == RoboScreen::LevelUp) {
            // Dev/test hook for --state levelup: show the level-2 screen (level number 02,
            // Light Shotgun unlock) from tick 0.
            level = 2;
            levelUpTicks = levelUpShieldCount = levelUpDamageCount = 0;
        }
        if (screen==RoboScreen::Map) LayoutMap();
    }
    RefreshTextLayout();
    launchEnabled = screen == RoboScreen::Title && !headless && !campaignTest && !verifyRooms &&
        startupProbe.empty() && !resetSaveRequested && !stateSpecified && !skipIntroRequested;
    if (launchEnabled) {
        StartLaunchFlow();
    } else {
        StartTitleMenu();
        // Title/menu track is the base "Main" scene music; a direct game launch
        // (dev/test hook) starts from the same state and ducks it like MainScene.init.
        SetMainMusic(sndMenuTrack, RoboMusicKind::Menu, 0, true);
        if (started && screen >= RoboScreen::Game) DuckMainMusic();
    }
    if (!startupProbe.empty()) {
        ProbeStage("layout");
        delayUpdates.Emplace([this] {
            ProbeStage("recorded");
            if (startupProbe.find("drawn") != std::string::npos) {
                xx::DX12WaitIdle();
                ProbeStage("drawn");
            }
        });
    }
}

void Game::OnExit() {
    RoboCrashCheckpoint(std::format("exit started={} screen={} tick={} room={},{}",
        int(started),int(screen),gameTicks,roomX,roomY));
    if (started) SaveGame();
    sound.StopAll();
    delayUpdates.Clear();
    ShaderEnd();
    if (traceChannel.handle) xx::LogCloseChannel(traceChannel);
    RoboCrashShutdownMarker();
}

void Game::OnFocus(bool focused_) {
    if (!focused_ && screen == RoboScreen::Game) {
        previousScreen = screen;
        screen = RoboScreen::Paused;
    }
}

void Game::DrawFrameStage(xx::Frame& f, XY p, XY anchor, XY s, xx::RGBA8 c, float rot) {
    if (!f.tex) return;
    Quad().Draw(f.tex, f.uvRect, StageToWorld(p), anchor, { s.x * scale, s.y * scale }, rot, 1.f, c);
}

void Game::DrawRectStage(XY p, XY size, xx::RGBA8 c, float radius, float border, xx::RGBA8 borderColor) {
    Quad().DrawRoundRect(StageToWorld(p), { size.x * scale, size.y * scale }, radius * scale,
        c, border * scale, borderColor, { .5f, .5f });
}

void RoboText::SetEx(xx::Shared<xx::BMFont> font, std::string_view text, XY pos, float size, xx::RGBA8 color, XY anchor, float lineHeight) {
    float height=lineHeight>0.f?lineHeight:size*1.35f;
    pos.y-=std::count(text.begin(),text.end(),'\n')*height*anchor.y;
    count=0;
    while (!text.empty() && count<int(lines.size())) {
        auto n=text.find('\n');
        if (n!=0) lines[count++].SetEx(font,text.substr(0,n),pos,size,color,anchor);
        if (n==std::string_view::npos) break;
        text.remove_prefix(n+1);
        pos.y+=height;
    }
}

void Game::DrawText(RoboText& text, std::string_view value, XY p, float size, xx::RGBA8 color, XY anchor) {
    text.SetEx(uiDefaults.font, value, StageToWorld(p), size * scale, color, anchor);
}

void Game::RefreshTextLayout() {
    if (scale <= 0.f) return;
    slotsDirty = true;
    DrawText(saveErrorLabel,"SAVE FAILED   /   CHECK FILE ACCESS",{400,472},13,{255,120,90,255},{.5f,.5f});
    lastScale = scale;
    DrawText(titleText, "ROBOKILL", { 400, 115 }, 34, kGold, { .5f, .5f });
    DrawText(subtitleText, "MERCENARY SHIP: DARKSTAR", { 400, 151 }, 13, { 180, 205, 230, 255 }, { .5f, .5f });
    DrawText(helpText, "ARROWS / WASD MOVE    MOUSE FIRE    I INVENTORY    M MAP    P PAUSE", { 400, 578 }, 10, { 170, 190, 220, 255 }, { .5f, .5f });
    DrawText(creditsText, "ROBOKILL  |  ROCK SOLID GAMES 2008\nNATIVE C++23 / DIRECTX 12 PORT", { 400, 300 }, 15, { 220, 230, 245, 255 }, { .5f, .5f });
    DrawText(overlayText, "", { 400, 300 }, 20, kGold, { .5f, .5f });
    DrawText(hudText, "", { 10, 10 }, 10, { 235, 240, 255, 255 }, { 0.f, 0.f });
    DrawText(labels[0], "MERCENARY SHIP: DARKSTAR\nLOCATION: ENTERING ORBIT AROUND MARS\n\nPRESS ENTER OR CLICK TO SKIP", { 400, 486 }, 16, { 235, 240, 255, 255 }, { .5f, .5f });
    DrawText(labels[1], "START", { 400, 245 }, 16, kGold, { .5f, .5f });
    DrawText(labels[2], "HOW TO PLAY", { 400, 305 }, 16, kGold, { .5f, .5f });
    DrawText(labels[3], "CREDITS", { 400, 365 }, 16, kGold, { .5f, .5f });
    DrawText(labels[4], "HOW TO PLAY\n\nMOVE WITH ARROWS OR W A S D\nAIM WITH THE MOUSE AND HOLD LEFT BUTTON TO FIRE\nVISIT THE SHOP TILE TO BUY AND SELL GEAR\nI   DRAG TO EQUIP     M   OBJECTIVES AND TELEPORTS\n\nPRESS ENTER, ESC OR CLICK TO RETURN", { 400, 310 }, 14, { 230, 235, 250, 255 }, { .5f, .5f });
    DrawText(labels[5], "PRESS ENTER, ESC OR CLICK TO RETURN", { 400, 470 }, 12, kGold, { .5f, .5f });
    DrawText(labels[6], "MAP DISPLAY", { 400, 70 }, 24, kGold, { .5f, .5f });
    DrawText(labels[13], "SELECT PROFILE", { 400, 92 }, 24, kGold, { .5f, .5f });
    DrawText(labels[14], "1-5 PLAY    UP/DOWN SELECT    F2 EDIT    DEL DELETE    ESC BACK", { 400, 510 }, 11, { 195, 215, 240, 255 }, { .5f, .5f });

    DrawText(labels[10], "GAME PAUSED\n\nP / ENTER   RESUME\n\nS   SAVE AND EXIT TO PROFILES", { 400, 300 }, 17, kGold, { .5f, .5f });
    RefreshDynamicText();
    RefreshMenuText();
    RefreshStoryText();
}

void Game::RefreshDynamicText() {
    if (scale <= 0.f) return;
    // Map / Inventory / Shop / Pause / Help are painted directly from the original
    // HUDDisplay assets in DrawHudScreen(); the old debug text labels are unused.
    DrawText(labels[6],"",{0,0},10,{0,0,0,0});
    if (screen==RoboScreen::LevelUp) {
        // InventoryScreen.LevelUp: separate SFC text objects in fixed slots (size 28 stats,
        // size 70 level number centred in the star, size 24 typed unlock line, OK button label).
        float dy=LevelUpSlideY(levelUpTicks);
        auto put=[&](RoboText& t,std::string const& s,XY p,float size,xx::RGBA8 c,XY anchor) {
            t.SetEx(assets.fontChrome,s,StageToWorld({p.x,p.y+dy}),size*scale,c,anchor);
        };
        put(levelShieldLabel,"Shields",{205,273},28,kLevelGold,{0.f,0.f});
        put(levelShieldPlus,"+",{285,273},28,kLevelGold,{0.f,0.f});
        put(levelShieldValue,levelUpShieldCount>0?std::to_string(levelUpShieldCount):"",{313,273},28,
            levelUpShieldCount>=10?kLevelMaxGold:kLevelGold,{0.f,0.f});
        put(levelDamageLabel,"Damage",{375,273},28,kLevelGold,{0.f,0.f});
        put(levelDamagePlus,"+",{455,273},28,kLevelGold,{0.f,0.f});
        put(levelDamageValue,levelUpDamageCount>0?std::format("{}%",levelUpDamageCount):"",{475,273},28,
            levelUpDamageCount>=5?kLevelMaxGold:kLevelGold,{0.f,0.f});
        put(labels[8],std::format("{:02}",level),{597,250},70,kLevelNumberGold,{.5f,.5f});
        std::string available;
        if (levelUpTicks>=140) {
            constexpr std::pair<int,std::string_view> unlocked[]{
                {1,"Light Blaster"},{2,"Light Shotgun"},{3,"Medium Blaster"},
                {5,"Light Grenade"},{6,"Medium Shotgun"},{8,"Heavy Blaster"},
                {10,"Medium Grenade"},{12,"Heavy Shotgun"},{15,"Heavy Grenade"},
                {16,"Light Laser"},{20,"Light Pulse Gun"},{21,"Medium Laser"},
                {25,"Medium Pulse Gun"},{26,"Heavy Laser"},{30,"Heavy Pulse Gun"}
            };
            for (auto [required,name] : unlocked) if (required==level) {
                available=std::format("{} Now Available",name);
                // GameObjectFilterTextType created at tick 140: speed 5/2, offset 40.
                int visible=int((levelUpTicks-140-40+2)/2.5f);
                if (visible<=0) available.clear();
                else if (visible<int(available.size())) available.resize(size_t(visible));
                break;
            }
        }
        put(labels[7],available,{204,317},24,kLevelGold,{0.f,0.f});
        put(levelOkLabel,"OK",{502,332},26,kLevelGold,{0.f,.5f});
    }
    if (screen==RoboScreen::Complete) {
        DrawText(labels[8],std::format("{}\n{}\nLV {}     CASH ${}     KILLS {}",
            episode==9?"CAMPAIGN COMPLETE":std::format("MISSION {:02}",episode+1),ObjectiveText(),level,credits,score),
            {400,285},16,{216,238,255,255},{.5f,.5f});
        DrawText(labels[9],episode==9?"REPLAY   /   ENTER":"NEXT MISSION   /   ENTER",{288,390},13,kGold,{.5f,.5f});
        DrawText(labels[12],"PROFILES   /   ESC",{530,390},13,kGold,{.5f,.5f});
    }
    if (screen == RoboScreen::End) {
        // End.as texts: font SFC size 28, color 0xFFAA00, left column x=132 and value column x=517.
        auto withCommas=[](long long value) {
            std::string s=std::to_string(value);
            for (int i=int(s.size())-3; i>0; i-=3) s.insert(size_t(i),",");
            return s;
        };
        auto setEnd=[&](RoboText& t,std::string const& value,XY p) {
            t.SetEx(assets.fontChrome,value,StageToWorld(p),28.f*scale,kGold,{0.f,0.f});
        };
        setEnd(labels[8],"Total Cash Gained Before Destruction:",{132,252});
        setEnd(labels[9],"Total Number Of Robots Destroyed:",{132,281});
        setEnd(labels[10],"$"+withCommas(endCash),{517,252});
        setEnd(labels[11],withCommas(endKills),{517,281});
        DrawText(labels[12],"OK   /   ENTER",{647,328},13,kGold,{.5f,.5f});
    }
    if (screen == RoboScreen::GameOver) labels[11].SetEx(uiDefaults.font, std::format("MISSION FAILED\n\nSCORE {:05d}\nENTER RETRY    ESC PROFILES", score), StageToWorld({ 400, 300 }), 20.f * scale, { 255, 210, 120, 255 }, { .5f, .5f });
    if (screen == RoboScreen::SaveSlots && slotsDirty) RefreshSlots();
}

void Game::ResetGame() {
    enemies.clear();
    bullets.clear();
    pickups.clear();
    drops.clear();
    dropCount=0;
    pendingTutorialInventory=false;
    roomLoot.clear(); broken.clear();
    xp=queuedXP=levelPause=stride=playerFlash=0;
    levelUpTicks=levelUpShieldCount=levelUpDamageCount=0;
    legTarget=legRotation=bodyRotation=0;
    unlocked.clear();
    effects.clear();
    particles.clear();
    floorMarks.clear();
    roomDecals.clear(); roomLights.clear();
    commWindow = {};
    controlHelp = {};
    doorOpen.fill(0.f);
    roomHasRespawn = roomHasShip = false;
    teleportDelta = 50;
    ambushActive=false; ambushProgress=0;
    hasHadTrap=hadWeaponPickup=hadItemPickup=false;
    playerFalling=0; dying=false; deathTicks=0; respawnSeek=false;
    spawnRoomX=spawnRoomY=-1000;
    playerFallStart={};
    rewardTexts.clear(); pickupTexts.clear();
    enraged=false; traps.clear();
    for (int i=0;i<4;++i) weaponShotCount[i]=Roll(0,10);
    player = { 400.f, 300.f };
    aim = player;
    shield = 1.f;
    experience = 0.f;
    credits = 0;
    keys = 0;
    score = 0;
    totalKills = 0;
    level = 1;
    dragSlot=hoverSlot=-1;
    completed=false;
    StopCommVoice();
    StopVoice(shopVoice, "alienTalk");
    StopVoice(textVoice, "textPrint");
    StopVoice(expVoice, "experienceTick");
    StopVoice(cavernHandle, "cavern");
    StopVoice(inventoryTextVoice, "textPrintRobot");
    StopPropAmbient();
    roomTraps.clear();
    inventoryOpenedCount=inventoryTextTicks=expVoiceUntilMs=0;
    shieldsLastWarnTick=-1000000;
    hudWasOpen=false;
    objectives.clear();
    collected.clear();
    cleared.clear();
    visited.clear();
    inventoryHelp=mapHelp=shopHelp=teleportHelp=false;
    roomsExplored=0;
    stockTicks=noticeTicks=gameTicks=0;
    tickRemainder=0;
    lastMedkit=-101;
    notice.clear();
    gear={};
    gear[0]=gear[1]=Item{1};
    episode = requestedEpisode >= 0 ? std::clamp(requestedEpisode, 0, 9) : 0;
    currentMission = 0;
    roomX = roomY = -1000;
    roomCleared = false;
}

void Game::StartCommWindow() {
    auto* room = FindRoom(roomX, roomY);
    if (!room || !room->Has(0)) return;
    StopCommVoice();
    commWindow = {};
    commWindow.active = true;
    commWindow.textShown = -1;
    commWindow.blinkRange = 200;
    commWindow.talkLimit = 5;
    commWindow.talkDirection = 1;
}

void Game::SkipCommWindow() {
    if (!commWindow.active || commWindow.killed) return;
    commWindow.killed = true;
    commWindow.killTicks = 0;
    // CommWindow skip: chan.stop() immediately cuts the foreman's voice.
    StopCommVoice();
}

void Game::StepCommWindow() {
    if (controlHelp.active && controlHelp.slideTicks < 80) ++controlHelp.slideTicks;
    if (!commWindow.active) return;
    int length = int(kCommTexts[std::clamp(episode, 0, 9)].size());
    if (commWindow.killed) {
        ++commWindow.killTicks;
        if (commWindow.killTicks > 20) {
            commWindow.active = false;
            // CommWindow._remove: switch the Main scene music to droneBig (2 s fade in).
            SetMainMusic(sndDroneBig, RoboMusicKind::Drone, 2000, true);
            if (episode == 0) controlHelp = { true, 0, 0 };
        }
        return;
    }
    ++commWindow.ticks;
    if (commWindow.ticks == 40 && !commWindow.soundStarted) {
        commWindow.soundStarted = true;
        // CommWindow._update: Quest.playSpecific(currentEpisode) (or missionComplete on finish).
        if (episode >= 0 && episode < 10) questVoice = PlaySfx(sndQuest[episode], 0);
    }
    if (commWindow.ticks >= 40)
        commWindow.textShown = std::min(length, std::max(0, (commWindow.ticks - 38) / 5));
    if (commWindow.ticks > 420 + 4 * length) {
        commWindow.active = false;
        // CommWindow._remove: switch the Main scene music to droneBig (2 s fade in).
        SetMainMusic(sndDroneBig, RoboMusicKind::Drone, 2000, true);
        if (episode == 0) controlHelp = { true, 0, 0 };
        return;
    }
    // Foreman's AlienBase talking/blink animation.
    commWindow.talking = commWindow.ticks >= 40 && commWindow.ticks < 340;
    if ((commWindow.ticks % 2) == 0 && Roll(0, 999) < 800) {
        commWindow.talk += commWindow.talkDirection;
        if (commWindow.talk >= commWindow.talkLimit) commWindow.talkDirection = -1;
        if (commWindow.talk <= 0) {
            if (commWindow.talking) {
                commWindow.talkDirection = 1;
                commWindow.talkLimit = Roll(3, 5);
            } else commWindow.talkDirection = 0;
        }
    }
    int frame = commWindow.talk;
    if (!commWindow.talking && commWindow.talk == 0) {
        ++commWindow.blink;
        if (commWindow.blink > commWindow.blinkRange) {
            commWindow.blink = 0;
            commWindow.blinkRange = Roll(150, 250);
        } else if (commWindow.blink >= commWindow.blinkRange - 20) {
            int left = commWindow.blinkRange - commWindow.blink;
            int step = std::abs(10 - left) / 4;
            frame = 5 + (3 - step);
        }
    }
    commWindow.frame = std::clamp(frame, 0, 8);
}

void Game::DrawCommWindow() {
    if (!commWindow.active) return;
    auto text = kCommTexts[std::clamp(episode, 0, 9)];
    int length = int(text.size());
    float fadeIn = std::clamp(commWindow.ticks / 30.f, 0.f, 1.f);
    float fadeOut = 1.f;
    if (commWindow.killed)
        fadeOut = std::clamp(1.f - commWindow.killTicks / 20.f, 0.f, 1.f);
    else
        fadeOut = std::clamp(1.f - (commWindow.ticks - (400 + 4 * length)) / 20.f, 0.f, 1.f);
    float alpha = std::clamp(fadeIn * fadeOut, 0.f, 1.f);
    if (alpha <= .001f) return;
    uint8_t v = uint8_t(std::lround(alpha * 255.f));
    if (assets.commWindow.tex)
        DrawFrameStage(assets.commWindow, { 400.f, 120.f }, { .5f, .5f }, { 1.f, 1.f }, { v, v, v, v });
    int frame = std::clamp(commWindow.frame, 0, int(assets.foreman.size()) - 1);
    if (assets.foreman[frame].tex)
        DrawFrameStage(assets.foreman[frame], { 156.f, 118.5f }, { .5f, .5f }, { 1.f, 1.f }, { v, v, v, v });
    if (commWindow.ticks >= 40 && commWindow.textShown > 0 && assets.fontChrome) {
        auto shown = text.substr(0, size_t(std::clamp(commWindow.textShown, 0, length)));
        uint8_t ta = v;
        RoboText shadow, body;
        shadow.SetEx(assets.fontChrome, shown, StageToWorld({ 247.1f, 75.1f }), 18.f * scale, { 0, 0, 0, ta }, { 0.f, 0.f }, 22.5f * scale);
        body.SetEx(assets.fontChrome, shown, StageToWorld({ 246.f, 74.f }), 18.f * scale, { 0, 253, 253, ta }, { 0.f, 0.f }, 22.5f * scale);
        shadow.DrawCached();
        body.DrawCached();
    }
    if (assets.okButton.tex) {
        bool over = !commWindow.killed && HitButton({ 286.5f, 160.5f }, { 161.f, 41.f });
        bool down = over && mouse[GLFW_MOUSE_BUTTON_LEFT];
        float s = down ? .95f : 1.f;
        if (over) {
            uint8_t gv = uint8_t(std::lround(alpha * 255.f * .45f));
            auto previous = blend;
            BlendFunc({ xx::BlendFactor::One, xx::BlendFactor::One, xx::BlendOp::Add });
            DrawFrameStage(assets.okButton, { 286.5f, 160.5f }, { .5f, .5f }, { s * 1.04f, s * 1.04f }, { gv, gv, gv, 255 });
            BlendFunc(previous);
        }
        DrawFrameStage(assets.okButton, { 286.5f, 160.5f }, { .5f, .5f }, { s, s }, { v, v, v, v });
    }
    if (assets.fontChrome) {
        RoboText shadow, label;
        shadow.SetEx(assets.fontChrome, "SKIP", StageToWorld({ 287.5f, 160.5f }), 26.f * scale, { 0, 0, 0, v }, { .5f, .5f });
        label.SetEx(assets.fontChrome, "SKIP", StageToWorld({ 286.f, 159.f }), 26.f * scale, { 0, 253, 253, v }, { .5f, .5f });
        shadow.DrawCached();
        label.DrawCached();
    }
}

void Game::DrawControlHelp() {
    if (!controlHelp.active || !assets.controlHelp.tex) return;
    float t = std::clamp(controlHelp.slideTicks / 80.f, 0.f, 1.f);
    float ease = t < .5f ? 2.f * t * t : 1.f - (-2.f * t + 2.f) * (-2.f * t + 2.f) * .5f;
    float x = -220.f + 400.f * ease;
    DrawFrameStage(assets.controlHelp, { x, 295.f }, { .5f, .5f }, { 1.f, 1.f }, { 255, 255, 255, 255 });
}

void Game::BeginGame() {
    started = false;
    ResetGame();
    if (!requestedRoom && requestedEpisode < 0) LoadSave();
    auto const& rooms = EpisodeRooms(episode);
    if (requestedRoom) { roomX = requestedRoomX; roomY = requestedRoomY; }
    if (!FindRoom(roomX, roomY)) {
        auto start = std::find_if(rooms.begin(), rooms.end(), [](auto& r) { return r.Has(0); });
        if (start == rooms.end()) start = rooms.begin();
        roomX = start->x; roomY = start->y;
    }
    if (requestedWeapon>=0) gear[0]={requestedWeapon*3+1};
    if (!requestedLoadout.empty()) {
        std::stringstream list(requestedLoadout);
        std::string token;
        int slot=0;
        while (slot<4 && std::getline(list,token,',')) {
            try {
                int id=std::clamp(std::stoi(token),1,15);
                gear[slot++]={id};
            } catch (...) { break; }
        }
        RoboCrashCheckpoint(std::format("test loadout={} density={:.2f}",requestedLoadout,enemyDensity));
    }
    if (shield <= 0.f) shield = 1.f;
    BuildEpisodeMap();
    EnterRoom(roomX, roomY);
    teleportDelta = -80;
    StartCommWindow();
    started = true;
    screen = completed?RoboScreen::Complete:RoboScreen::Game;
    runStartTime = time;
    // MainScene.init: GameSoundScene.forName("Main").volumeTarget = 0.4 while in game.
    DuckMainMusic();
    SaveGame();
}

void Game::BuildEpisodeMap() {
    roomCoords.clear();
    for (auto const& r : EpisodeRooms(episode)) roomCoords.push_back({ float(r.x), float(r.y) });
}

RoboRoomDef const* Game::FindRoom(int x, int y) const {
    auto const& rooms = EpisodeRooms(std::clamp(episode, 0, 9));
    auto it = std::find_if(rooms.begin(), rooms.end(), [x, y](auto const& r) { return r.x == x && r.y == y; });
    return it == rooms.end() ? nullptr : &*it;
}

bool Game::HasAdjacentRoom(int direction) const {
    static constexpr int dx[] = { 0, 1, 0, -1 };
    static constexpr int dy[] = { -1, 0, 1, 0 };
    return direction >= 0 && direction < 4 && FindRoom(roomX + dx[direction], roomY + dy[direction]);
}

bool Game::HitButton(XY p, XY size) const {
    auto m = WorldToStage(mousePos);
    return m.x >= p.x - size.x * .5f && m.x <= p.x + size.x * .5f &&
        m.y >= p.y - size.y * .5f && m.y <= p.y + size.y * .5f;
}

void Game::UpdateScreenInput() {
    bool click = mouse[GLFW_MOUSE_BUTTON_LEFT] && !mousePrev;
    mousePrev = bool(mouse[GLFW_MOUSE_BUTTON_LEFT]);

    if (screen == RoboScreen::End) {
        // End.as: OK (stage 647,328) or Enter returns to MainMenu.
        auto stage = WorldToStage(mousePos);
        bool onOK = stage.x >= 587.f && stage.x <= 707.f && stage.y >= 307.f && stage.y <= 349.f;
        if (keyboard[GLFW_KEY_ENTER].Once() || keyboard[GLFW_KEY_ESCAPE].Once() || (click && onOK))
            GoMenuPage(RoboScreen::Title);
        return;
    }
    if (screen == RoboScreen::Title) {
        auto stage = WorldToStage(mousePos);
        auto hitTitle = [&](int i) {
            // Keep the settled hit boxes active while the decorative slide-in
            // animation is still playing, matching the original clickable slots.
            float x0 = 320.f, y0 = 225.f + 53.f * i;
            return stage.x >= x0 && stage.x <= x0 + 161.f && stage.y >= y0 && stage.y <= y0 + 45.f;
        };
        if (keyboard[GLFW_KEY_ENTER].Once() || (click && hitTitle(0))) {
            if (AnyProfileExists()) GoMenuPage(RoboScreen::SaveSlots);
            else { SelectSaveSlot(0); enterNameReturnPage = 0; GoMenuPage(RoboScreen::EnterName); }
        }
        else if (click && hitTitle(1)) GoMenuPage(RoboScreen::Help);
        else if (click && hitTitle(2)) GoMenuPage(RoboScreen::Credits);
        else if (keyboard[GLFW_KEY_H].Once()) GoMenuPage(RoboScreen::Help);
        else if (keyboard[GLFW_KEY_C].Once()) GoMenuPage(RoboScreen::Credits);
        else if (keyboard[GLFW_KEY_S].Once()) {
            if (launchEnabled) {
                StartStoryScene(1, true);
                launchStage = RoboLaunchStage::Scene;
                launchAccum = 0;
            } else screen = RoboScreen::Story;
        }
        else if (keyboard[GLFW_KEY_ESCAPE].Once()) running = false;
        return;
    }
    if (screen == RoboScreen::SaveSlots) {
        UpdateSaveSlotsInput(click);
        return;
    }
    if (screen == RoboScreen::Story) {
        if (keyboard[GLFW_KEY_ESCAPE].Once() || keyboard[GLFW_KEY_ENTER].Once() || click) screen = RoboScreen::Title;
        return;
    }
    if (screen == RoboScreen::Help || screen == RoboScreen::Credits || screen == RoboScreen::EnterName || screen == RoboScreen::Missions) {
        UpdateMenuPageInput(click);
        return;
    }
    if (screen==RoboScreen::Inventory || screen==RoboScreen::Shop) {
        UpdateInventory(click);
        return;
    }
    if (screen==RoboScreen::LevelUp) {
        if (keyboard[GLFW_KEY_ENTER].Once() || (levelUpTicks>=15 && click && HitButton({521,332},{114,39}))) ConfirmLevelUp();
        return;
    }
    if (screen==RoboScreen::Complete) {
        if (keyboard[GLFW_KEY_ENTER].Once() || (click && HitButton({288,390},{220,44}))) NextMission();
        else if (keyboard[GLFW_KEY_ESCAPE].Once() || (click && HitButton({530,390},{220,44}))) LeaveGame();
        return;
    }
    if (screen == RoboScreen::Map) {
        // Map.as teleport buttons: only while the current room is cleared and no
        // teleport slide is already running.  OK / M / ESC close the display.
        if (click && mapTeleportCell<0 && roomCleared && !HitButton(hudOkCenter,hudButtonSize)) {
            auto stage=WorldToStage(mousePos);
            for (int i=0;i<int(mapCells.size());++i) {
                auto& cell=mapCells[i];
                if (cell.portal && HitButton(cell.pos,{36,28})) {
                    mapTeleportCell=i;
                    mapTeleportProgress=0;
                    return;
                }
            }
        }
        bool okClick=click && HitButton(hudOkCenter,hudButtonSize);
        bool closeKey=keyboard[GLFW_KEY_ESCAPE].Once() || keyboard[GLFW_KEY_M].Once() ||
            keyboard[GLFW_KEY_E].Once() || keyboard[GLFW_KEY_I].Once() || keyboard[GLFW_KEY_Q].Once();
        if ((okClick || closeKey) && mapTeleportCell<0) {
            uiSpeech.clear();
            screen=RoboScreen::Game;
        }
        return;
    }
    if (screen == RoboScreen::Paused) {
        bool overQuit=HitButton(pauseQuitCenter,pauseButtonSize);
        bool overContinue=HitButton(pauseContinueCenter,pauseButtonSize);
        if (click && overQuit) { LeaveGame(); return; }
        if ((click && overContinue) || keyboard[GLFW_KEY_ESCAPE].Once() || keyboard[GLFW_KEY_P].Once()) {
            screen=RoboScreen::Game;
            return;
        }
        return;
    }
    if (screen == RoboScreen::GameHelp) {
        if ((click && HitButton(helpOkCenter,{150,42})) || keyboard[GLFW_KEY_ESCAPE].Once() || keyboard[GLFW_KEY_ENTER].Once())
            screen=RoboScreen::Game;
        return;
    }
    if (screen == RoboScreen::GameOver) {
        if (keyboard[GLFW_KEY_ENTER].Once() || click) BeginGame();
        else if (keyboard[GLFW_KEY_ESCAPE].Once()) LeaveGame();
        return;
    }
    if (commWindow.active && !commWindow.killed && click && HitButton({286.5f,160.5f},{161.f,41.f})) {
        SkipCommWindow();
        awaitRelease = true;
        return;
    }
    // Original MainScene key handler only reacts while !hasCommWindow():
    // I/Q or INV opens Inventory, M/E or MAP opens Map, P/ESC or MENU opens Pause.
    if (!commWindow.active) {
        if (click && HitButton({686.125f,595.325f},{42.75f,12.35f})) { mapHelp=true; EnterHudScreen(RoboScreen::Map); return; }
        if (click && HitButton({731.875f,595.325f},{42.75f,12.35f})) { inventoryHelp=true; EnterHudScreen(RoboScreen::Inventory); return; }
        if (click && HitButton({777.625f,595.325f},{42.75f,12.35f})) { EnterHudScreen(RoboScreen::Paused); return; }
        if (keyboard[GLFW_KEY_ESCAPE].Once() || keyboard[GLFW_KEY_P].Once()) { EnterHudScreen(RoboScreen::Paused); return; }
        if (keyboard[GLFW_KEY_M].Once() || keyboard[GLFW_KEY_E].Once()) { mapHelp=true; EnterHudScreen(RoboScreen::Map); return; }
        if (keyboard[GLFW_KEY_I].Once() || keyboard[GLFW_KEY_Q].Once()) { inventoryHelp=true; EnterHudScreen(RoboScreen::Inventory); return; }
    }
}

void Game::UpdateGame(float dt) {
    float dx = float(bool(keyboard[GLFW_KEY_D]) || bool(keyboard[GLFW_KEY_RIGHT])) - float(bool(keyboard[GLFW_KEY_A]) || bool(keyboard[GLFW_KEY_LEFT]));
    float dy = float(bool(keyboard[GLFW_KEY_S]) || bool(keyboard[GLFW_KEY_DOWN])) - float(bool(keyboard[GLFW_KEY_W]) || bool(keyboard[GLFW_KEY_UP]));
    StepGame({{dx,dy},WorldToStage(mousePos),!awaitRelease && mouse[GLFW_MOUSE_BUTTON_LEFT]});
}

void Game::AddRewardText(std::string text, xx::RGBA8 color, XY pos, int delay, int extraLife) {
    rewardTexts.push_back({std::move(text),color,pos,0,delay,extraLife});
}

void Game::AddPickupText(std::string text, xx::RGBA8 color, XY pos) {
    pickupTexts.push_back({std::move(text),color,pos,0});
}

void Game::StepAmbush() {
    if (!ambushActive) return;
    ++ambushProgress;
    if (ambushProgress==100) {
        // GameLevel._update: ambushProgress == 100 -> "AMBUSH!" + Sounds.trap.
        AddRewardText("AMBUSH!",{255,72,62,255});
        PlaySfx(sndTrap);
    }
    bool expedite=false;
    for (auto& e : enemies)
        if (std::hypot(e.pos.x-player.x,e.pos.y-player.y)<200) { expedite=true; break; }
    if (expedite) {
        // GameLevel.expediateAmbush: every enemy finishes teleporting at once.
        for (auto& e : enemies) if (e.teleporting>=0 && e.teleporting<50) e.teleporting=50;
        if (ambushProgress<100) {
            AddRewardText("AMBUSH!",{255,72,62,255});
            PlaySfx(sndTrap);
        }
        ambushActive=false;
    } else if (ambushProgress>150) {
        ambushActive=false;
    }
}

bool Game::IsStartRoom(int x, int y) const {
    auto room=FindRoom(x,y);
    return room && room->Has(0);
}

bool Game::CanCreateTrap() const {
    // PlayerBase.canCreateTrap: never in the start room or a recorded spawn point.
    if (IsStartRoom(roomX,roomY)) return false;
    if (spawnRoomX==roomX && spawnRoomY==roomY) return false;
    return true;
}

bool Game::PlayerOverPit() const {
    // PlayerBase.canFall: the doorway thresholds never fall through the room edge.
    if (std::abs(player.x-400.f)<24.f && (player.y<=20.f || player.y>=580.f)) return false;
    if (std::abs(player.y-300.f)<24.f && (player.x<=20.f || player.x>=780.f)) return false;
    auto exists=[&](XY p) {
        int cx=int(std::floor((p.x-10.f)/52.f)), cy=int(std::floor((p.y-14.f)/52.f));
        if (cx<0 || cx>=15 || cy<0 || cy>=11) return false;
        return floorGrid[cy*15+cx]!='.';
    };
    // GameObjectBase.noExistGreedy(0.75): four corners at 0.375 * 45px sprite.
    constexpr float half=16.9f;
    return !exists({player.x-half,player.y-half}) && !exists({player.x+half,player.y-half}) &&
           !exists({player.x-half,player.y+half}) && !exists({player.x+half,player.y+half});
}

void Game::StartPlayerDeath() {
    if (dying) return;
    queuedXP=0;
    dying=true; deathTicks=0;
    // PlayerBase.kill: scar + shrapnel are skipped when the robot fell into a pit.
    if (playerFalling<=0) {
        MarkExplosion(player);
        DoShrapnel(20,.5f,0.f,.5f,player);
    }
    PlaySfx(sndExplosion);
    StopCommVoice();
    if (commWindow.active) { commWindow.killed=true; commWindow.killTicks=0; }
}

void Game::ReclaimRoom(int x, int y) {
    // regenerateGrid: Explored=null, Regenerate=true, spawn point removed. In this port
    // a reclaimed room is rebuilt from its baked definition on the next entry.
    visited.erase({x,y});
    cleared.erase({x,y});
    std::erase_if(collected,[&](auto const& t){ return std::get<0>(t)==x && std::get<1>(t)==y; });
    std::erase_if(broken,[&](auto const& t){ return std::get<0>(t)==x && std::get<1>(t)==y; });
    std::erase_if(roomLoot,[&](auto const& t){ return std::get<0>(t)==x && std::get<1>(t)==y; });
    std::erase_if(drops,[&](auto const& d){ return d.x==x && d.y==y; });
    floorMarks.erase(x*1000+y);
    if (spawnRoomX==x && spawnRoomY==y) spawnRoomX=spawnRoomY=-1000;
}

void Game::FinishDeath() {
    // MainScene.finishDeath: current room plus up to two frontier rooms are reclaimed.
    ReclaimRoom(roomX,roomY);
    int reclaimed=0;
    static constexpr int ddx[]{0,1,0,-1}, ddy[]{-1,0,1,0};
    for (int n=0;n<2;++n) {
        std::vector<std::pair<int,int>> candidates;
        for (auto p : roomCoords) {
            int x=int(p.x), y=int(p.y);
            if (IsStartRoom(x,y) || objectives.contains({x,y}) || !visited.contains({x,y})) continue;
            bool frontier=false;
            for (int d=0;d<4;++d) {
                auto nb=FindRoom(x+ddx[d],y+ddy[d]);
                if (nb && !visited.contains({nb->x,nb->y})) frontier=true;
            }
            if (frontier) candidates.emplace_back(x,y);
        }
        if (candidates.empty()) break;
        auto [x,y]=candidates[size_t(Roll(0,int(candidates.size())-1))];
        ReclaimRoom(x,y);
        ++reclaimed;
    }
    std::vector<std::string> messages;
    int toll=0;
    if (reclaimed>0) {
        messages.push_back(reclaimed==1?"ROBOTS HAVE RECLAIMED 1 ROOM":std::format("ROBOTS HAVE RECLAIMED {} ROOMS",reclaimed));
        toll=std::min(credits,(level+1)*50);
        if (toll>0) messages.push_back(std::format("DEATH TAKES A TOLL OF -${}",toll));
    }
    credits=std::max(0,credits-toll);
    // resetPlayer(): shields refill, inventory/level/xp/cash/kills/keys/help carry over.
    shield=1.f; playerFlash=0; playerVelocity={}; stride=0;
    legTarget=legRotation=bodyRotation=0; recoil={};
    playerFalling=0; playerFallStart={};
    player={400,300};
    int tx=0, ty=0;
    bool target=false;
    if (spawnRoomX>-999 && FindRoom(spawnRoomX,spawnRoomY)) { tx=spawnRoomX; ty=spawnRoomY; target=true; }
    if (!target) for (auto p : roomCoords) {
        if (IsStartRoom(int(p.x),int(p.y))) { tx=int(p.x); ty=int(p.y); break; }
    }
    dying=false; deathTicks=0; respawnSeek=true;
    EnterRoom(tx,ty);
    teleportDelta=-80; // Player constructor: shouldTeleport, teleportOffset 80.
    for (int i=0;i<int(messages.size());++i)
        AddRewardText(messages[size_t(i)],{0,253,253,255},{400.f,300.f+40.f*i},i*100,100);
    SaveGame();
}

void Game::StepGame(Controls input) {
    aim=input.target;
    ++gameTicks;
    ++roomTicks;
    for (auto& r : rewardTexts) ++r.age;
    std::erase_if(rewardTexts,[](auto const& r){ return r.age>100+r.delay+r.extraLife+50; });
    for (auto& p : pickupTexts) ++p.age;
    std::erase_if(pickupTexts,[](auto const& p){ return p.age>=110; });
    if (crashTestAfter >= 0 && gameTicks >= crashTestAfter) {
        RoboCrashCheckpoint(std::format("crash test requested tick={} room={},{} player={:.1f},{:.1f}",
            gameTicks,roomX,roomY,player.x,player.y));
#if defined(_WIN32)
        RaiseException(EXCEPTION_ACCESS_VIOLATION,0,0,nullptr);
#else
        std::terminate();
#endif
    }
    // PickupBase._update advances the launch velocity before damping it.
    // Ordinary drops start at zero. Treasure launches and future serialized
    // drops therefore keep the same deterministic motion without Draw-side
    // state changes.
    for (auto& drop : drops) if (drop.x==roomX && drop.y==roomY) {
        drop.pos.x += drop.velocity.x;
        drop.pos.y += drop.velocity.y;
        drop.velocity.x *= .95f;
        drop.velocity.y *= .95f;
        drop.anim += .01f;
    }
    if (stockTicks>0) --stockTicks;
    if (noticeTicks>0) --noticeTicks;
    // Dead robot waiting for the 250 tick death sequence to finish (PlayerBase._removed).
    if (dying) {
        if (++deathTicks>=250) { FinishDeath(); return; }
        StepCombat(.01f);
        return;
    }
    float dx=input.move.x, dy=input.move.y;
    StepCommWindow();
    bool falling=playerFalling>0;
    if (falling || teleportDelta<0) UpdatePlayerMotion({});
    else UpdatePlayerMotion(input.move);
    UpdateMounts();
    if (input.fire && !falling && teleportDelta>=0) FirePlayer();
    // GameObjectBase._update runs at the end of PlayerBase._update, after movement and
    // firing have been handled.  While a comm window is open the original increments
    // teleportOffset alongside teleporting, so the delta (teleporting - teleportOffset)
    // stays pinned and beforeTeleporting() keeps the player parked and unable to fire.
    if (teleportDelta < 50 && !commWindow.active && !falling) {
        ++teleportDelta;
        if (teleportDelta == 1) {
            EmitParticles("Teleport", player, 0.f, int(RoboFxLayer::AbovePlayer));
            EmitParticles("TeleportRing", player, 0.f, int(RoboFxLayer::Player));
            // GameObjectBase._update: Sounds.teleport.play() when teleporting hits offset + 1.
            PlaySfx(sndTeleport);
        }
    }
    // GameObjectBase._update falling: progress 0..100, shrink 0.005/tick, fade 0.01/tick,
    // slide linearly from the fall start toward (400,300) by progress/500; kill at >100.
    if (playerFalling>0) {
        ++playerFalling;
        float k=playerFalling/500.f;
        player={playerFallStart.x+(400.f-playerFallStart.x)*k,playerFallStart.y+(300.f-playerFallStart.y)*k};
        legPosition={player.x-(player.x-400)/80,player.y-(player.y-300)/60};
        if (playerFalling>100) { StartPlayerDeath(); StepCombat(.01f); return; }
    } else if (teleportDelta>=0 && PlayerOverPit()) {
        playerFalling=1;
        playerFallStart=player;
        queuedXP=0; // PlayerBase._update: queuedLevelUp = false while falling.
        EmitParticles("fall",player,0.f,int(RoboFxLayer::AbovePlayer));
        PlaySfx(sndTrap);
        AddRewardText("WARNING: TAKE CARE AROUND EDGES",{255,72,62,255},{400,300},0,200);
    }
    StepCombat(.01f);
    if (playerFalling>0 || dying) {
        if (playerFalling>100 && !dying) StartPlayerDeath();
        return;
    }
    if (shield<.1f && Bonus(19)) {
        for (auto& e : enemies) if (std::hypot(player.x-e.pos.x,player.y-e.pos.y)<200) e.hp-=Bonus(19);
        for (int i=4;i<bagStart;++i) if (gear[i].id==19) gear[i]={};
        effects.push_back({RoboEffect::Kind::Explosion,player,.45f,.45f,400});
        PlaySfx(sndExplosion); // PlayerBase.doRevenge
    }
    if (shield<.25f && gameTicks-lastMedkit>100) {
        for (int i=4;i<bagStart;++i) if (gear[i].id==21) {
            shield+=gear[i].attribute/Capacity();
            lastMedkit=gameTicks;
            gear[i]={};
            PlaySfx(sndMedkit); // PlayerBase.medKitParticles
            break;
        }
    }
    if (autoplayCheat && shield < .25f) {
        shield=1.f;
        RoboCrashCheckpoint(std::format("autoplay shield refill tick={} room={},{}",gameTicks,roomX,roomY));
    }
    UpdateExperience();
    shield = std::clamp(shield, 0.f, 1.f);
    if (shield <= 0.f) {
        // PlayerBase.kill -> MainScene deathSequence (no Game Over screen in the original).
        StartPlayerDeath();
        return;
    }
    UpdateMission();
    if (screen==RoboScreen::Complete) CheckLevelUp();
    if (screen!=RoboScreen::Game) return;
    if (roomCleared) {
        int direction = -1;
        if (std::abs(player.x - 400) < 34) {
            if (dy < 0 && player.y <= 32) direction = 0;
            if (dy > 0 && player.y >= 568) direction = 2;
        }
        if (std::abs(player.y - 300) < 34) {
            if (dx < 0 && player.x <= 28) direction = 3;
            if (dx > 0 && player.x >= 772) direction = 1;
        }
        if (direction >= 0 && HasAdjacentRoom(direction)) EnterAdjacentRoom(direction);
        if (autoplayCheat && roomCleared && gameTicks % 120 == 0) {
            // Test-only exploration assist. It preserves the normal door,
            // key, room construction and save path while preventing a long
            // stress run from camping on an unreachable corner of a room.
            constexpr XY autoplayEntrance[]{{400,50},{750,300},{400,550},{50,300}};
            for (int i=0;i<4;++i) {
                int d=(autoplayDoorCursor+i)%4;
                if (!HasAdjacentRoom(d)) continue;
                static constexpr int doorDX[]{0,1,0,-1}, doorDY[]{-1,0,1,0};
                auto target=FindRoom(roomX+doorDX[d],roomY+doorDY[d]);
                if (target && cleared.contains({target->x,target->y})) continue;
                player=autoplayEntrance[(d+2)%4];
                autoplayDoorCursor=(d+1)%4;
                RoboCrashCheckpoint(std::format("autoplay door room={},{} dir={} keys={}",roomX,roomY,d,keys));
                EnterAdjacentRoom(d);
                break;
            }
            // A dead-end branch can have all adjacent rooms cleared. Continue
            // through one ordinary open door so the stress driver keeps
            // exercising room persistence and reloads.
            if (roomCleared) for (int i=0;i<4;++i) {
                int d=(autoplayDoorCursor+i)%4;
                if (!HasAdjacentRoom(d)) continue;
                player=autoplayEntrance[(d+2)%4];
                autoplayDoorCursor=(d+1)%4;
                EnterAdjacentRoom(d);
                break;
            }
        }
    }
}

void Game::Update() {
    if (gameTicks%30==0)
        RoboCrashCheckpoint(std::format("update screen={} tick={} room={},{} player={:.1f},{:.1f} enemies={} bullets={} blocks={} effects={} hp={:.3f}",
            int(screen),gameTicks,roomX,roomY,player.x,player.y,enemies.size(),bullets.size(),blocks.size(),effects.size(),shield));
    if (runSeconds > 0.0 && time - runStartTime >= runSeconds) { running = false; return; }
    if (std::abs(lastScale - scale) > .001f) RefreshTextLayout();
    if (campaignTest && started) {
        RunCampaignTest();
        RefreshDynamicText();
        return;
    }
    bool launchFrame = launchStage != RoboLaunchStage::None;
    if (launchFrame) {
        UpdateLaunchInput();
        launchAccum += std::min(double(delta), 0.25);
        int steps = 0;
        while (launchAccum >= .01 && steps < 60 && launchStage != RoboLaunchStage::None) {
            StepLaunch(.01f);
            launchAccum -= .01;
            ++steps;
        }
        if (launchStage == RoboLaunchStage::None) menuAccum = 0;
        UpdateMenuHover();
    } else if (screen == RoboScreen::End) {
        // End scene keeps the MainMenu background animation running.
        menuAccum += std::min(double(delta), 0.25);
        int steps = 0;
        while (menuAccum >= .01 && steps < 60) { StepMenuTick(); menuAccum -= .01; ++steps; }
    } else if (screen == RoboScreen::Title || screen == RoboScreen::Help || screen == RoboScreen::Credits || screen == RoboScreen::SaveSlots || screen == RoboScreen::EnterName || screen == RoboScreen::Missions) {
        menuAccum += std::min(double(delta), 0.25);
        int steps = 0;
        while (menuAccum >= .01 && steps < 60) {
            StepMenuTick();
            menuAccum -= .01;
            ++steps;
        }
        UpdateMenuHover();
    }
    if (!launchFrame) {
        auto before = screen;
        if (screen==RoboScreen::Map || screen==RoboScreen::Inventory || screen==RoboScreen::Shop ||
            screen==RoboScreen::Paused || screen==RoboScreen::GameHelp) ++uiTicks;
        // First inventory open: stop the robot typewriter loop once its help text is typed.
        if (inventoryTextVoice && ++inventoryTextTicks>=240) StopVoice(inventoryTextVoice, "textPrintRobot");
        if (screen==RoboScreen::LevelUp) {
            // InventoryScreen.LevelUp._update, one HUD tick per update.
            ++levelUpTicks;
            if (levelUpTicks%8==0 && levelUpTicks>110)
                levelUpDamageCount=std::min(5,levelUpDamageCount+1);
            if (levelUpTicks%7==0 && levelUpTicks>30)
                levelUpShieldCount=std::min(10,levelUpShieldCount+1);
        }
        UpdateScreenInput();
        if (!mousePrev) awaitRelease = false;
        else if (screen != before) awaitRelease = true;
        if (before==RoboScreen::Game && screen==RoboScreen::Game) {
            tickRemainder+=delta*simulationSpeed;
            int ticks=int(tickRemainder*100);
            int tickBudget=std::clamp(int(std::ceil(5.f*simulationSpeed)),5,500);
            int runTicks=std::min(tickBudget,ticks);
            tickRemainder-=runTicks*.01;
            for (int i=0;i<runTicks && screen==RoboScreen::Game;++i) UpdateGame(.01f);
        }
        if (screen==RoboScreen::Map && mapTeleportCell>=0) {
            ++mapTeleportProgress;
            if (mapTeleportProgress>=60 && mapTeleportCell<int(mapCells.size())) {
                auto target=mapCells[mapTeleportCell];
                mapTeleportCell=-1;
                mapTeleportProgress=0;
                screen=RoboScreen::Game;
                EnterRoom(target.x,target.y);
                teleportDelta=-80;
                CheckLevelUp();
                if (screen==RoboScreen::Game) SaveGame();
            }
        }
        if (screen==RoboScreen::Map && before!=screen) LayoutMap();
        if (screen!=before && (screen==RoboScreen::Inventory || screen==RoboScreen::Shop)) {
            dragSlot=hoverSlot=-1;
            noticeTicks=0;
            notice.clear();
        }
        // HUDDisplay.open / HUDDisplay.kill slide sound whenever a panel toggles.
        bool hudOpen = screen==RoboScreen::Map || screen==RoboScreen::Inventory || screen==RoboScreen::Shop ||
            screen==RoboScreen::Paused || screen==RoboScreen::GameHelp;
        if (hudOpen != hudWasOpen) PlaySfx(sndSlide);
        hudWasOpen = hudOpen;
    }
    UpdateAudio(float(delta));
    RefreshDynamicText();
    if (traceInput) {
        TraceState();
        if (deviceLossAfter >= 0 && gameTicks >= deviceLossAfter) {
            deviceLossAfter = -1;
            delayUpdates.Emplace([] {
                Microsoft::WRL::ComPtr<ID3D12Device5> device;
                if (auto current = xx::DX12GetDevice(); current && SUCCEEDED(current->QueryInterface(IID_PPV_ARGS(&device))))
                    device->RemoveDevice();
            });
        }
        // Keep automated F9 captures in the isolated test profile and off the clipboard.
        if (captureRequested) {
            captureRequested = false;
            delayUpdates.Emplace([this] {
                xx::CaptureBackbuffer(true,saveRoot/"backbuffer.png",true,false);
            });
        }
    }
}

void Game::Draw() {
    if (probeClearOnly) return;
    if (launchStage == RoboLaunchStage::Loading) { DrawLoading(); return; }
    if (launchStage == RoboLaunchStage::Scene) {
        DrawIntroScene(launchScene);
        DrawStageCorners();
        return;
    }
    if (launchStage == RoboLaunchStage::Transition) {
        if (!launchNextActive) {
            DrawIntroScene(launchFromScene);
            float sceneAlpha = std::clamp(1.f - launchTransTime / 0.5f, 0.f, 1.f);
            float ramp = std::clamp(launchTransTime / 0.3f, 0.f, 1.f);
            DrawBlackOverlay(1.f - sceneAlpha * (1.f - ramp));
            DrawStageCorners();
        } else {
            float hold = launchTransActiveAt + 0.1f;
            float overlay = launchTransTime < hold ? 1.f : std::clamp(1.f - (launchTransTime - hold) / 0.3f, 0.f, 1.f);
            if (launchToScene <= 3) {
                DrawIntroScene(launchToScene);
                DrawStageCorners();
            } else {
                DrawTitleScene(true);
            }
            DrawBlackOverlay(overlay);
        }
        return;
    }
    if (screen == RoboScreen::End) {
        if (!probeNoImages) {
            DrawFrameStage(assets.menu,{0,0},{0,0});
            DrawFrameStage(assets.complete,{400,265},{.5f,.5f});
            DrawRectStage({647,328},{120,42},{10,48,76,255},5,1,kBlue);
        }
        if (!probeNoText) for (int i : {8,9,10,11,12}) labels[i].DrawCached();
        return;
    }
    if (screen == RoboScreen::Title || screen == RoboScreen::Help || screen == RoboScreen::Credits || screen == RoboScreen::Story || screen == RoboScreen::SaveSlots || screen == RoboScreen::EnterName || screen == RoboScreen::Missions) {
        if (screen == RoboScreen::Story) {
            auto& story = assets.story1;
            DrawFrameStage(story, { 0, 0 }, { 0, 0 });
            DrawRectStage({ 400, 478 }, { 760, 125 }, { 0, 0, 0, 165 }, 4.f);
            labels[0].DrawCached();
            return;
        }
        if (screen == RoboScreen::Title || screen == RoboScreen::Help || screen == RoboScreen::Credits || screen == RoboScreen::SaveSlots || screen == RoboScreen::EnterName || screen == RoboScreen::Missions) {
            DrawTitleScene(true);
            if (screen == RoboScreen::SaveSlots && (editingSaveName || deleteConfirm)) {
                DrawRectStage({400,300},{600,410},{3,9,19,195},5);
                DrawRectStage({400,300},{500,220},{5,16,28,255},8,2,kGold);
                DrawRectStage({295,365},{180,42},{69,39,23,255},4,1,kGold);
                DrawRectStage({505,365},{180,42},{15,55,80,255},4,1,kBlue);
                acceptLabel.DrawCached(); cancelLabel.DrawCached();
                labels[15].DrawCached();
            }
            return;
        }
        return;
    }

    // World layers, low to high (original GameSceneZOrder):
    // "" / Background / Floor -> BelowPlayer -> Player -> PlayerHead -> AbovePlayer / AfterAbovePlayer
    DrawCombat();
    for (auto& drop : drops) if (drop.x==roomX && drop.y==roomY) {
        int id=drop.item.id;
        if (id < -1 || id >= int(assets.icons.size())) continue;
        if (id>0 && drop.item.mods) {
            auto& glow=std::popcount(unsigned(drop.item.mods))>1?assets.rareGlow:assets.uncommonGlow;
            DrawFrameStage(glow,{drop.pos.x-7,drop.pos.y-7},{.5f,.5f},{1,1},{255,255,255,210});
        }
        // Shield drops use -1 and cash uses 0.  Select those special frames
        // before indexing the fixed icon atlas.  Debug STL correctly caught
        // the previous order when a shield drop reached Draw().
        xx::Frame* image{};
        if (id<0) image=&assets.shieldDrop;
        else if (id==0) image=drop.item.attribute<250?&assets.cashSmall:
            drop.item.attribute<750?&assets.cashDrop:&assets.cashHeavy;
        else image=&assets.icons[id];
        DrawFrameStage(*image,drop.pos);
        if (drop.tutorial && assets.fontChrome) {
            // PickupWeapon.createPickMeUp: Pixelation-34 size 7 "PICK ME UP!" 20px above
            // the drop, gold #FFAA00 with GameObjectFilterBlink (100 tick interval).
            int phase=(gameTicks+int(drop.pos.x*3.f+drop.pos.y*7.f))%100;
            if (phase<=50) {
                hudLabel.SetEx(assets.fontChrome,"PICK ME UP!",StageToWorld({drop.pos.x,drop.pos.y-20}),
                    10.f*scale,{255,170,0,255},{.5f,.5f});
                hudLabel.DrawCached();
            }
        }
    }
    for (auto const& p : pickups) {
        if (p.kind==RoboPickup::Kind::Chest) { DrawFrameStage(assets.chest,p.pos); continue; }
        xx::RGBA8 c = p.kind == RoboPickup::Kind::Key ? xx::RGBA8{ 255, 200, 50, 255 } : p.kind == RoboPickup::Kind::Cash ? xx::RGBA8{ 80, 230, 150, 255 } : xx::RGBA8{ 60, 160, 255, 255 };
        DrawRectStage(p.pos, { 16, 16 }, c, 5.f, 1.f, { 220, 245, 255, 220 });
    }
    // PickupText: "Floor" layer, Pixelation-34 size 7, fade in 10 / hold 100 / fade out 10.
    if (assets.fontChrome && !pickupTexts.empty()) {
        for (auto const& p : pickupTexts) {
            float a=p.age<10?p.age/10.f:p.age<100?1.f:std::clamp(1.f-(p.age-100)/10.f,0.f,1.f);
            auto c=p.color; c.a=uint8_t(std::lround(c.a*a));
            hudLabel.SetEx(assets.fontChrome,p.text,StageToWorld(p.pos),10.f*scale,c,{.5f,.5f});
            hudLabel.DrawCached();
        }
    }
    float playerAlpha=teleportDelta<50?std::clamp(teleportDelta/50.f,0.f,1.f):1.f;
    float playerScale=1.f;
    if (playerFalling>0) {
        // GameObjectBase falling: baseScale -= 0.005/tick, baseAlpha -= 0.01/tick.
        playerAlpha*=std::clamp(1.f-.01f*playerFalling,0.f,1.f);
        playerScale=std::clamp(1.f-.005f*playerFalling,0.f,1.f);
    }
    auto playerTint=[&]() {
        auto baseTint=playerFlash?xx::RGBA8{255,116,110,255}:xx::RGBA8_White;
        float fallK=playerFalling>0?std::clamp(1.f-playerFalling/100.f,0.f,1.f):1.f;
        auto fade=[&](uint8_t c,float a){ return uint8_t(std::lround(c*a*fallK)); };
        return xx::RGBA8{fade(baseTint.r,playerAlpha),fade(baseTint.g,playerAlpha),
            fade(baseTint.b,playerAlpha),fade(baseTint.a,playerAlpha)};
    };
    // BelowPlayer: riot shield and legs sit below the Player layer (enemies, projectiles, weapons).
    if (playerAlpha>.001f) {
        auto tint=playerTint();
        if (Bonus(16)) DrawFrameStage(assets.riot,player,{.5f,.5f},{1,1},tint,bodyRotation);
        // PlayerBase.updateLowHealth: shield_low additive, blinking 1/0.2 alpha every 60 ticks.
        if (!enemies.empty() && shield<.5f && assets.shieldLow.tex) {
            float la=playerAlpha*(((gameTicks%60)>30)?.2f:1.f);
            auto previous=blend;
            BlendFunc({xx::BlendFactor::One,xx::BlendFactor::One,xx::BlendOp::Add});
            DrawFrameStage(assets.shieldLow,player,{.5f,.5f},{1,1},{255,255,255,uint8_t(std::lround(255*la))});
            BlendFunc(previous);
        }
        DrawFrameStage(assets.playerLegs[stride/3],legPosition,{.5f,.5f},{playerScale,playerScale},tint,legRotation);
    }
    DrawParticleLayer(int(RoboFxLayer::BelowPlayer));
    // Player layer: enemies, projectiles and the player weapons (PlayerBase.applyOffsetsToWeapons
    // adds the in-game weapon objects to the "Player" layer, same as enemies).
    DrawCombatActors();
    if (playerAlpha>.001f) {
        auto tint=playerTint();
        for (int i=0;i<4;++i) if (gear[i].Gun())
            DrawFrameStage(assets.guns[gear[i].id],gunPositions[i],{.5f,1},
                {(i==0 || i==2) ? -1.f : 1.f,1.f},tint,bodyRotation);
    }
    DrawParticleLayer(int(RoboFxLayer::Player));
    // PlayerHead: the robot head & shoulders layer is above "Player", so it covers the
    // inner part of every attached weapon (Player_constructor.LayerName = "PlayerHead").
    if (playerAlpha>.001f) {
        auto tint=playerTint();
        DrawFrameStage(assets.playerHead[std::min(5,(level-1)/5)],player,{.5f,.5f},{playerScale,playerScale},tint,bodyRotation);
    }
    // PlayerBase.updateLowHealth: "SHIELDS CRITICAL!" blinks above the robot when
    // shields < 0.2 and enemies remain (hidden while ticks % 60 < 30).
    if (playerAlpha>.001f && !enemies.empty() && shield<.2f && (gameTicks%60)>=30 && assets.fontChrome) {
        auto c=xx::RGBA8{255,72,62,uint8_t(std::lround(255*playerAlpha))};
        hudLabel.SetEx(assets.fontChrome,"SHIELDS CRITICAL!",StageToWorld({player.x,player.y-32.f}),10.f*scale,c,{.5f,.5f});
        hudLabel.DrawCached();
    }
    DrawCombatOverlay();
    // Text layers: BeforeTextLayer (HUDDisplay backdrop) -> TextLayer (HUD, help, buttons)
    // -> HUDDisplay panels -> AfterTextLayer (CommWindow, OK buttons) -> AfterAfterTextLayer (map token)
    DrawHudBackdrop();
    DrawHudBars();
    DrawEnemyHealthBar();
    DrawControlHelp();
    DrawHudButtons();
    // RewardText (TextLayer, SF Chrome Fenders 36): scale-in 25 ticks (delay applied),
    // fade out after 100 + delay + extraLife ticks over 50 ticks, then removed.
    if (assets.fontChrome) {
        for (auto const& r : rewardTexts) {
            if (r.age<r.delay) continue;
            float t=std::min(1.f,(r.age-r.delay)/25.f);
            float alpha=1.f;
            int fadeStart=r.delay+100+r.extraLife;
            if (r.age>fadeStart) alpha=std::clamp(1.f-(r.age-fadeStart)/50.f,0.f,1.f);
            if (alpha<=0.f || t<=0.f) continue;
            auto c=r.color; c.a=uint8_t(std::lround(c.a*alpha));
            // Vertical scale-in approximated by growing the font height from 0 to 36.
            hudLabel.SetEx(assets.fontChrome,r.text,StageToWorld(r.pos),36.f*t*scale,c,{.5f,.5f});
            hudLabel.DrawCached();
        }
        // Notice strings (pickup/shop feedback) shown as a centered cyan RewardText.
        if (!notice.empty() && noticeTicks>0) {
            float alpha=std::clamp(noticeTicks/40.f,0.f,1.f);
            xx::RGBA8 noticeColor{0,253,253,uint8_t(std::lround(255*alpha))};
            hudLabel.SetEx(assets.fontChrome,notice,StageToWorld({400,300}),(noticeTicks<40?36.f*(noticeTicks/40.f):36.f)*scale,noticeColor,{.5f,.5f});
            hudLabel.DrawCached();
        }
    }
    if (screen == RoboScreen::Map || screen == RoboScreen::Inventory || screen == RoboScreen::Shop ||
        screen == RoboScreen::Paused || screen == RoboScreen::GameHelp)
        DrawHudScreen();
    if (screen == RoboScreen::LevelUp) {
        float dy=LevelUpSlideY(levelUpTicks);
        // LevelUpFrame_constructor: four additive rotating/pulsing flares plus the big
        // levelup_star2 glow attached to the frame.
        auto pulseAlpha=[&](int seed,float speed)->uint8_t {
            float p=(1.f+std::sin((levelUpTicks+seed)*2.f*speed*kPi/180.f))*.5f;
            return uint8_t(std::lround(255.f*std::clamp(p,0.f,1.f)));
        };
        if (assets.flare.tex || assets.levelStar2.tex) {
            auto previous=blend;
            BlendFunc({xx::BlendFactor::One,xx::BlendFactor::One,xx::BlendOp::Add});
            if (assets.flare.tex) {
                auto flare=[&](XY p,float sc,float rotSpeed,float pulseSpeed,int seed) {
                    float angle=float(levelUpTicks)*rotSpeed+float(seed);
                    DrawFrameStage(assets.flare,{p.x,p.y+dy},{.5f,.5f},{sc,sc},
                        {255,255,255,pulseAlpha(seed,pulseSpeed)},angle);
                };
                flare({212,226},1.f,0.2f,0.7f,17);
                flare({211,226},0.66f,0.1f,1.f,53);
                flare({436,225},0.67f,0.2f,1.f,31);
                flare({437,224},0.62f,0.3f,1.f,79);
            }
            if (assets.levelStar2.tex)
                DrawFrameStage(assets.levelStar2,{599,245+dy},{.5f,.5f},{1.04f,1.04f},
                    {255,255,255,pulseAlpha(11,1.f)});
            BlendFunc(previous);
        }
        DrawFrameStage(assets.levelFrame,{367,246+dy});
        bool okHover=levelUpTicks>=15 && HitButton({521,332},{114,39});
        DrawFrameStage(okHover?assets.levelOKOver:assets.levelOK,{524,333+dy});
        if (levelUpTicks>=20 && levelUpTicks<100) {
            float starProgress=std::clamp((levelUpTicks-20)/80.f,0.f,1.f);
            auto previous=blend;
            BlendFunc({xx::BlendFactor::One,xx::BlendFactor::One,xx::BlendOp::Add});
            for (int i=1;i<=5;++i) {
                float starScale=1.f+(std::sqrt(float(i))-1.f)*starProgress;
                DrawFrameStage(assets.levelStar,{598,244},
                    {.5f,.5f},{starScale,starScale},
                    {255,255,255,uint8_t(std::lround(128*(1-starProgress)))});
            }
            BlendFunc(previous);
        }
        labels[7].DrawCached(); labels[8].DrawCached();
        levelShieldLabel.DrawCached(); levelShieldPlus.DrawCached(); levelShieldValue.DrawCached();
        levelDamageLabel.DrawCached(); levelDamagePlus.DrawCached(); levelDamageValue.DrawCached();
        levelOkLabel.DrawCached();
    } else if (screen==RoboScreen::Complete) {
        DrawRectStage({400,300},{660,326},kPanel,8,2,kGold);
        DrawFrameStage(assets.complete,{110,172},{0,0});
        for (float x : {288.f,530.f}) DrawRectStage({x,390},{220,44},{10,48,76,255},5,1,kBlue);
        labels[8].DrawCached(); labels[9].DrawCached(); labels[12].DrawCached();
    } else if (screen == RoboScreen::GameOver) {
        DrawRectStage({ 400, 300 }, { 390, 220 }, { 0, 0, 0, 220 }, 8.f, 2.f, { 220, 65, 45, 255 });
        labels[11].DrawCached();
    }
    if (commWindow.active) DrawCommWindow();
    overlayText.DrawCached();
    if (saveError) saveErrorLabel.DrawCached();
}

void Game::VerifyRooms() {
    std::error_code ec;
    std::filesystem::create_directories(saveRoot,ec);
    std::ofstream report(saveRoot/"rooms.log");
    int tested=0, failures=VerifyCombat(report);
    std::set<int> types, attacks;
    for (episode=0; episode<10; ++episode) {
        cleared.clear(); broken.clear(); roomLoot.clear(); drops.clear();
        for (auto& room : EpisodeRooms(episode)) {
            EnterRoom(room.x,room.y);
            auto check = [&](bool ok, const char* message) {
                if (!ok) {
                    ++failures;
                    report << episode << " " << room.x << "," << room.y << " " << message << "\n";
                }
            };
            check(!IsSolidAt(player,14),"invalid starting point");
            for (auto& b : blocks) check(b.half.x>0 && b.half.y>0,"missing prop");
            for (auto& e : enemies) {
                check(e.hp>0 && e.hp==e.maxHp,"invalid initial health");
                types.insert(e.originalType);
                auto& frames=assets.bodies[e.originalType];
                check(!frames.empty() && std::ranges::all_of(frames,[](auto& f){return bool(f.tex);}),"missing sprite");
            }
            for (int tick=0; tick<300; ++tick) {
                StepCombat(.01f);
                for (auto& b : bullets) attacks.insert(b.source);
                for (auto& e : enemies) check(!IsSolidAt(e.pos,e.radius,e.flying),"enemy in wall");
            }
            ++tested;
        }
    }
    report << "rooms=" << tested << " types=" << types.size() << " attacks=" << attacks.size() << " failures=" << failures << "\n";
    ResetGame();
}

// ---------------------------------------------------------------------------
// Audio: mirrors Actionscript Audio.GameSound / GameSoundChannel / GameSoundScene.
// ---------------------------------------------------------------------------

void Game::LoadSoundBank() {
    auto add = [this](RoboSound& snd, std::string name, float volume, std::initializer_list<const char*> takes,
                      int delay = 0, bool looping = false) {
        snd.name = std::move(name);
        snd.eqVolume = volume;
        snd.minDelayMs = delay;
        snd.clips.clear();
        for (auto clip : takes)
            snd.clips.push_back(LoadSound(std::format("{0}_{0}_embed.opus", clip), looping));
    };
    // Player weapons (PlayerBase.doShoot -> index by weapon family).
    add(sndShoot, "shoot", .6f, {"shoot"});
    add(sndShotgunShoot, "shotgunShoot", .4f, {"shotgunShoot"});
    add(sndGrenadeShoot, "grenadeShoot", .3f, {"grenadeShoot"});
    add(sndLaserShoot, "laserShoot", .5f, {"laserShoot"});
    add(sndPulseShoot, "pulseShoot", .2f, {"pulseShoot"});
    // Combat feedback.
    add(sndExplosion, "explosion", .4f, {"explosion_1", "explosion_2", "explosion_3"});
    add(sndWallHit, "wallHit", .1f, {"wallHit_1", "wallHit_2", "wallHit_3"});
    add(sndObjectHit, "objectHit", .2f, {"objectHit_1", "objectHit_2", "objectHit_3"});
    add(sndRocketHit, "rocketHit", .45f, {"rocketHit_1", "rocketHit_2", "rocketHit_3"});
    add(sndRocketShoot, "rocketShoot", .5f, {"rocketShoot"});
    add(sndEnemyShoot, "enemyShoot", .2f, {"enemyShoot"});
    add(sndEnemySpawn, "enemySpawn", 1.f, {"enemySpawn"});
    add(sndGasTankDestroy, "gasTankDestroy", .4f, {"gasTankDestroy"});
    add(sndTrap, "trap", 1.f, {"trap"});
    add(sndDoorOpen, "doorOpen", .6f, {"doorOpen"}, 200);
    add(sndDoorClose, "doorClose", .4f, {"doorClose"}, 200);
    add(sndAttack[0], "hulkFire", 1.f, {"hulkFire"});
    add(sndAttack[11], "turretFire", 1.f, {"turretFire"});
    add(sndAttack[14], "hoverFire", .1f, {"hoverFire"});
    add(sndAttack[15], "spiderGunnerFire", .5f, {"spiderGunnerFire"});
    add(sndAttack[25], "hunterFire", .5f, {"hunterFire"});
    add(sndAttack[26], "bigTurretFire", .5f, {"bigTurretFire"});
    add(sndAttack[27], "shooteyGruntFire", 1.f, {"shooteyGruntFire"});
    add(sndAttack[29], "bigHoverFire", 1.f, {"bigHoverFire"});
    add(sndAttack[30], "grenadeShoot", .3f, {"grenadeShoot"});
    add(sndAttack[33], "laserEnemyFire", .5f, {"laserEnemyFire"});
    add(sndAttack[34], "sleeperFire", 1.f, {"sleeperFire"});
    add(sndAttack[38], "shieldGunnerFire", 1.f, {"shieldGunnerFire"});
    // Pickups.
    add(sndPickup, "pickup", .5f, {"pickup"});
    add(sndPickupKey, "pickupKey", 1.f, {"pickupKey"});
    add(sndPickupItem, "pickupItem", 1.f, {"pickupItem"});
    add(sndPickupWeapon, "pickupWeapon", .3f, {"pickupWeapon"});
    add(sndShieldPickup, "shieldPickup", 1.f, {"shieldPickup"});
    add(sndTreasureOpen, "treasureOpen", 1.f, {"treasureOpen"});
    // UI / player status.
    add(sndInvPickup, "invPickup", 1.f, {"invPickup"});
    add(sndInvPlace, "invPlace", .7f, {"invPlace"});
    add(sndSlide, "slide", .6f, {"slide"});
    add(sndLevelUp, "levelUp", 1.f, {"levelUp"});
    add(sndMissionComplete, "missionComplete", 1.f, {"missionComplete"});
    add(sndTeleport, "teleport", 1.f, {"teleport"}, 100);
    add(sndTextPrint, "textPrint", .6f, {"textPrint"});
    add(sndTextPrintLoop, "textPrintRobot", .12f, {"textPrint"}, 0, true);
    add(sndShieldsLow, "shieldsLow", 1.f, {"shieldsLow"});
    add(sndShieldsCritical, "shieldsCritical", 1.f, {"shieldsCritical"});
    add(sndMedkit, "medkit", 1.f, {"medkit"});
    add(sndExperienceTick, "experienceTick", .6f, {"experienceTick"});
    // Voices.
    for (int i = 0; i < 10; ++i)
        add(sndQuest[i], std::format("Quest_{}", i + 1), 1.f, {std::format("Quest_{}", i + 1).c_str()});
    for (int i = 0; i < 4; ++i)
        add(sndAlienTalk[i], std::format("alienTalk_{}", i + 1), 1.f, {std::format("alienTalk_{}", i + 1).c_str()});
    // Floor hazards and animated props (LaserTile / FlameThrowerTile / FloorProp).
    add(sndLaserBeam, "laserBeam", .7f, {"laserBeam"}, 100);
    add(sndPlayerLaserHit, "playerLaserHit", .6f, {"playerLaserHit"});
    add(sndFlameTurretFire, "flameTurretFire", 1.f, {"flameTurretFire"}, 250);
    for (auto [frame, clip] : std::initializer_list<std::pair<int, const char*>>{
        {4, "propSounds_5"}, {8, "propSounds_9"}, {12, "propSounds_13"},
        {13, "propSounds_14"}, {17, "propSounds_18"}, {21, "propSounds_22"}})
        add(sndPropSounds[frame], clip, .6f, {clip}, 500, true);
    // Music and ambience (GameSound.isMusic / Sounds.cavern).
    add(sndIntroTrack, "introTrack", 1.f, {"introTrack"});
    add(sndMenuTrack, "menuTrack", 1.f, {"menuTrack"}, 0, true);
    add(sndDroneBig, "droneBig", .4f, {"droneBig_1"}, 0, true);
    add(sndCavern, "cavern", 1.f, {"cavern"}, 0, true);
}

RoboSound* Game::AttackSound(int type, bool missile) {
    if (missile) return &sndRocketShoot;
    if (type >= 0 && type < int(sndAttack.size()) && sndAttack[type].Ready()) return &sndAttack[type];
    return &sndEnemyShoot;
}

void Game::AudioLog(std::string const& event) {
    if (!traceInput) return;
    std::ofstream(saveRoot / "audio.log", std::ios::app)
        << std::format("t={:.2f} tick={} screen={} {}\n", time, gameTicks, int(screen), event);
}

xx::SoundHandle Game::PlaySfx(RoboSound& snd, int specific) {
    if (!snd.Ready()) return 0;
    int nowMs = int(time * 1000.0);
    if (nowMs - snd.lastPlayedMs < snd.minDelayMs) return 0;
    snd.lastPlayedMs = nowMs;
    int index = specific >= 0 ? specific : (snd.clips.size() > 1 ? Roll(0, int(snd.clips.size()) - 1) : 0);
    if (index < 0 || index >= int(snd.clips.size()) || !snd.clips[index]) return 0;
    AudioLog(std::format("play {} vol={:.3f}", snd.name, snd.eqVolume));
    if (headless) return ++fakeAudioHandle;
    return PlayAudio(snd.clips[index], snd.eqVolume);
}

void Game::StopVoice(xx::SoundHandle& handle, char const* name) {
    if (!handle) return;
    AudioLog(std::format("stop {}", name));
    if (handle < 0x40000000) sound.Stop(handle);
    handle = 0;
}

void Game::SetMainMusic(RoboSound& snd, RoboMusicKind kind, int fadeMs, bool loop) {
    if (!snd.Ready()) return;
    auto clip = snd.clips[0];
    if (musicKind == kind && musicClip == clip && !musicStopping) {
        // GameSoundScene.setBackgroundMusic on the same track only refreshes the target.
        musicTarget = 1.f;
        return;
    }
    if (traceInput) AudioLog(std::format("music {} fade={}", snd.name, fadeMs));
    if (!headless) {
        PlayMusic(clip, 1.f, 0.f, 1.f, loop);
        sound.SetBGMVolume(0.f);
    }
    musicKind = kind;
    musicClip = clip;
    musicEq = snd.eqVolume;
    musicTarget = 1.f;
    musicFadeMs = std::max(0, fadeMs);
    musicFadeElapsedMs = 0;
    musicStopping = false;
    musicStopElapsedMs = 0;
}

void Game::DuckMainMusic() {
    // MainScene.init: GameSoundScene.forName("Main").volumeTarget = 0.4
    if (musicKind == RoboMusicKind::Menu) musicTarget = .4f;
}

void Game::FadeOutMainMusic(int ms) {
    if (musicKind == RoboMusicKind::None || musicStopping) return;
    if (traceInput) AudioLog(std::format("music fadeout ms={}", ms));
    musicStopping = true;
    musicStopMs = std::max(1, ms);
    musicStopElapsedMs = 0;
}

void Game::UpdateAudio(float dt) {
    if (musicKind == RoboMusicKind::None) return;
    float gain = musicOn ? 1.f : 0.f;
    if (musicStopping) {
        musicStopElapsedMs += int(dt * 1000.f + .5f);
        float left = 1.f - float(musicStopElapsedMs) / float(musicStopMs);
        if (left <= 0.f) {
            if (!headless) sound.StopBGM();
            AudioLog("music stopped");
            musicStopping = false;
            musicKind = RoboMusicKind::None;
            musicClip = {};
            musicFadeMs = 0;
            return;
        }
        if (!headless) sound.SetBGMVolume(std::max(0.f, left) * musicEq * musicCurrent * gain);
        return;
    }
    // GameSoundScene.update: volumeCurrent tends 0.01 per tick toward volumeTarget.
    constexpr float kTendPerSecond = 1.f;
    if (musicCurrent < musicTarget) musicCurrent = std::min(musicTarget, musicCurrent + kTendPerSecond * dt);
    else if (musicCurrent > musicTarget) musicCurrent = std::max(musicTarget, musicCurrent - kTendPerSecond * dt);
    if (musicFadeMs > 0 && musicFadeElapsedMs < musicFadeMs)
        musicFadeElapsedMs = std::min(musicFadeMs, musicFadeElapsedMs + int(dt * 1000.f + .5f));
    float fadeIn = musicFadeMs > 0 ? float(musicFadeElapsedMs) / float(musicFadeMs) : 1.f;
    // fadeIn maps to the channel volume ramp (1.f == full equalization volume while fading).
    float vol = (musicFadeMs > 0 ? fadeIn : 1.f) * musicCurrent * musicEq * gain;
    if (!headless) sound.SetBGMVolume(std::max(0.f, vol));
}

void Game::PlayShopVoice(int index) {
    StopVoice(shopVoice, "alienTalk");
    if (index >= 0 && index < int(sndAlienTalk.size())) shopVoice = PlaySfx(sndAlienTalk[index], 0);
}

void Game::StopCommVoice() {
    if (questVoice) StopVoice(questVoice, "Quest");
}

void Game::UpdateCavernAmbient() {
    // GameLevel._update: small rooms (fewer than 100 floor tiles) loop the cavern ambience.
    if (tiles.size() < 100) {
        if (!cavernHandle) cavernHandle = PlaySfx(sndCavern);
    } else if (cavernHandle) {
        StopVoice(cavernHandle, "cavern");
    }
}

void Game::StartPropAmbient() {
    // FloorProp._update: the first update loops propSounds_sparse[animFrame] while the prop lives.
    for (auto& block : blocks) {
        if (block.frame<0 || block.frame>=int(sndPropSounds.size())) continue;
        auto& snd=sndPropSounds[block.frame];
        if (!snd.Ready()) continue;
        block.ambient=PlaySfx(snd, 0);
    }
}

void Game::StopPropAmbient() {
    for (auto& block : blocks) if (block.ambient) StopVoice(block.ambient, "propSounds");
}
