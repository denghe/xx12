#include "pch.h"
#include "game.h"
#include "crashlog.h"
#include "xx_capture.h"
#include <cstdlib>

Game gg;

namespace {
constexpr xx::RGBA8 kGold{ 255, 205, 70, 255 };
constexpr xx::RGBA8 kBlue{ 40, 145, 220, 255 };
constexpr xx::RGBA8 kPanel{ 5, 13, 28, 235 };
constexpr float kPi = 3.14159265358979323846f;

#if defined(_WIN32)
std::wstring AmdCacheRandomName() {
    constexpr char chars[] = "0123456789abcdefghijklmnopqrstuvwxyz";
    std::wstring result;
    result.reserve(16);
    std::random_device random;
    for (int i = 0; i < 16; ++i) {
        auto value = random();
        result.push_back(wchar_t(chars[value % (sizeof(chars) - 1)]));
    }
    wchar_t module[32768]{};
    auto length = GetModuleFileNameW(nullptr, module, std::size(module));
    auto process = length ? std::filesystem::path(module).stem().wstring() : L"robokill";
    return process + L"-amd-cache-" + result;
}
#endif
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
#if defined(_WIN32)
    if (isolatedAmdCache) {
        auto cache = saveRoot.parent_path() / AmdCacheRandomName();
        std::error_code cacheError;
        std::filesystem::create_directories(cache, cacheError);
        SetEnvironmentVariableW(L"AMD_SHADER_DISK_CACHE_PATH", cache.wstring().c_str());
        RoboCrashCheckpoint(std::format("AMD shader cache isolated path={} error={}", cache.string(), cacheError.value()));
    }
#endif
    RoboSetCrashDirectory(saveRoot);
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
    assets.menu = LoadFrame("menu.jpg");
    assets.logo = LoadFrame("logo_glow.png");
    if (startupProbe.find("menu-only") != std::string::npos) return;
    assets.story1 = LoadFrame("story_1.jpg");
    assets.story2 = LoadFrame("story_2.jpg");
    assets.story3 = LoadFrame("story_3.jpg");
    LoadCombatAssets();
    LoadInventoryAssets();
    for (int i=0;i<6;++i) assets.playerHead[i]=LoadFrame(std::format("player_head{:03}.png",i+1));
    for (int i=0;i<20;++i) assets.playerLegs[i]=LoadFrame(std::format("player_legs{:03}.png",i+1));
    assets.riot=LoadFrame("riotshield.png");
    assets.levelFrame=LoadFrame("levelup_frame.png");
    assets.levelOK=LoadFrame("levelup_ok.png");
    assets.levelStar=LoadFrame("levelup_star.png");
    assets.levelStar2=LoadFrame("levelup_star2.png");
    assets.uncommonGlow=LoadFrame("uncommon_glow.png");
    assets.rareGlow=LoadFrame("rare_glow.png");
    assets.levelSound=LoadSound("levelUp_levelUp_embed.opus");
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
    assets.explosion = LoadSound("explosion_1_explosion_1_embed.opus");
    assets.enemyShoot = LoadSound("enemyShoot_enemyShoot_embed.opus");
    assets.menuMusic = LoadSound("menuTrack_menuTrack_embed.opus", true);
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
        if (screen==RoboScreen::Map) LayoutMap();
    }
    RefreshTextLayout();
    if (musicOn && assets.menuMusic && !headless) PlayMusic(assets.menuMusic, .3f);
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

void RoboText::SetEx(xx::Shared<xx::BMFont> font, std::string_view text, XY pos, float size, xx::RGBA8 color, XY anchor) {
    float height=size*1.35f;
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
}

void Game::RefreshDynamicText() {
    if (scale <= 0.f) return;
    if (screen==RoboScreen::Map) {
        DrawText(labels[6],"MAP DISPLAY",{400,75},22,kGold,{.5f,.5f});
        DrawText(labels[7],std::format("{}\nKEYS {}    /    CLICK SHOP OR ACTIVE TELEPORTER TO TRAVEL    /    ESC TO CLOSE",ObjectiveText(),keys),
                 {400,493},13,{210,225,245,255},{.5f,.5f});
    }
    if (screen==RoboScreen::Inventory || screen==RoboScreen::Shop) RefreshInventory();
    if (screen==RoboScreen::LevelUp) {
        DrawText(labels[8],std::format("{:02}",level),{601,247},25,kGold,{.5f,.5f});
        DrawText(labels[9],std::format("SHIELDS +{}        DAMAGE +{}%",levelUpShieldCount,levelUpDamageCount),{338,295},14,kGold,{.5f,.5f});
        std::string available;
        if (levelUpTicks>=140) {
            constexpr std::pair<int,std::string_view> unlocked[]{
                {1,"Light Blaster"},{2,"Light Shotgun"},{3,"Medium Blaster"},
                {5,"Light Grenade"},{6,"Medium Shotgun"},{8,"Heavy Blaster"},
                {10,"Medium Grenade"},{12,"Heavy Shotgun"},{15,"Heavy Grenade"},
                {16,"Light Laser"},{20,"Light Pulse Gun"},{21,"Medium Laser"},
                {25,"Medium Pulse Gun"},{26,"Heavy Laser"},{30,"Heavy Pulse Gun"}
            };
            for (auto [required,name] : unlocked) if (required==level)
                available=std::format("{} NOW AVAILABLE",name);
        }
        DrawText(labels[7],available,{400,349},15,{215,236,255,255},{.5f,.5f});
        DrawText(labels[12],"OK   /   ENTER",{388,400},12,kGold,{.5f,.5f});
    }
    if (screen==RoboScreen::Complete) {
        DrawText(labels[8],std::format("{}\n{}\nLV {}     CASH ${}     KILLS {}",
            episode==9?"CAMPAIGN COMPLETE":std::format("MISSION {:02}",episode+1),ObjectiveText(),level,credits,score),
            {400,285},16,{216,238,255,255},{.5f,.5f});
        DrawText(labels[9],episode==9?"REPLAY   /   ENTER":"NEXT MISSION   /   ENTER",{288,390},13,kGold,{.5f,.5f});
        DrawText(labels[12],"PROFILES   /   ESC",{530,390},13,kGold,{.5f,.5f});
    }
    if (screen == RoboScreen::GameOver) labels[11].SetEx(uiDefaults.font, std::format("MISSION FAILED\n\nSCORE {:05d}\nENTER RETRY    ESC PROFILES", score), StageToWorld({ 400, 300 }), 20.f * scale, { 255, 210, 120, 255 }, { .5f, .5f });
    if (screen==RoboScreen::Game) {
        auto status=finalWave>0?std::format("INCOMING  {}/10",finalWave/100):roomCleared?"DOORS OPEN":"CLEAR ROOM";
        DrawText(overlayText,noticeTicks>0?notice:std::format("EPISODE {}  ROOM {},{}   {}",episode+1,roomX,roomY,status),
                 {430,22},11,{180,210,235,255},{.5f,.5f});
        DrawText(hudText,std::format("LV {:02d}   SCORE {:05d}   CREDITS {:04d}   KEYS {}",level,score,credits,keys),
                 {10,10},10,{235,240,255,255},{0,0});
    }
    if (screen == RoboScreen::SaveSlots && slotsDirty) RefreshSlots();
}

void Game::ResetGame() {
    enemies.clear();
    bullets.clear();
    pickups.clear();
    drops.clear();
    dropCount=0;
    roomLoot.clear(); broken.clear();
    xp=queuedXP=levelPause=stride=playerFlash=0;
    levelUpTicks=levelUpShieldCount=levelUpDamageCount=0;
    legTarget=legRotation=bodyRotation=0;
    unlocked.clear();
    effects.clear();
    player = { 400.f, 300.f };
    aim = player;
    shield = 1.f;
    experience = 0.f;
    credits = 0;
    keys = 0;
    score = 0;
    level = 1;
    dragSlot=hoverSlot=-1;
    completed=false;
    objectives.clear();
    collected.clear();
    cleared.clear();
    stockTicks=noticeTicks=gameTicks=0;
    tickRemainder=0;
    lastMedkit=-101;
    notice.clear();
    gear={};
    gear[0]=gear[1]=Item{1};
    episode = requestedEpisode >= 0 ? std::clamp(requestedEpisode, 0, 9) : 0;
    roomX = roomY = -1000;
    roomCleared = false;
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
    started = true;
    screen = completed?RoboScreen::Complete:RoboScreen::Game;
    runStartTime = time;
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

    if (screen == RoboScreen::Title) {
        if (keyboard[GLFW_KEY_ENTER].Once() || (click && HitButton({ 400, 245 }, { 245, 48 }))) screen = RoboScreen::SaveSlots;
        else if (click && HitButton({ 400, 305 }, { 245, 48 })) screen = RoboScreen::Help;
        else if (click && HitButton({ 400, 365 }, { 245, 48 })) screen = RoboScreen::Credits;
        else if (keyboard[GLFW_KEY_H].Once()) screen = RoboScreen::Help;
        else if (keyboard[GLFW_KEY_C].Once()) screen = RoboScreen::Credits;
        else if (keyboard[GLFW_KEY_ESCAPE].Once()) running = false;
        return;
    }
    if (screen == RoboScreen::SaveSlots) {
        if (deleteConfirm) {
            if (keyboard[GLFW_KEY_ESCAPE].Once() || keyboard[GLFW_KEY_N].Once() || (click && HitButton({ 505, 365 }, { 180, 42 }))) { deleteConfirm = saveError = false; return; }
            if (keyboard[GLFW_KEY_ENTER].Once() || keyboard[GLFW_KEY_Y].Once() || (click && HitButton({ 295, 365 }, { 180, 42 }))) { ResetSave(); deleteConfirm = false; return; }
            return;
        }
        if (editingSaveName) {
            if (keyboard[GLFW_KEY_ENTER].Once() || (click && HitButton({295,365},{180,42}))) { CommitSaveNameEdit(); return; }
            if (keyboard[GLFW_KEY_ESCAPE].Once() || (click && HitButton({505,365},{180,42}))) { CancelSaveNameEdit(); return; }
            if (keyboard[GLFW_KEY_BACKSPACE].Once()) { if (!saveNameDraft.empty()) saveNameDraft.pop_back(); slotsDirty = true; return; }
            if (keyboard[GLFW_KEY_SPACE].Once() && saveNameDraft.size() < 20) { saveNameDraft.push_back(' '); slotsDirty = true; return; }
            for (int i = 0; i < 26 && saveNameDraft.size() < 20; ++i) if (keyboard[GLFW_KEY_A + i].Once()) { saveNameDraft.push_back(char('A' + i)); slotsDirty = true; return; }
            for (int i = 0; i < 10 && saveNameDraft.size() < 20; ++i) if (keyboard[GLFW_KEY_0 + i].Once()) { saveNameDraft.push_back(char('0' + i)); slotsDirty = true; return; }
            return;
        }
        if (keyboard[GLFW_KEY_ESCAPE].Once()) { screen = RoboScreen::Title; return; }
        for (int i = 0; i < 5; ++i) if (keyboard[GLFW_KEY_1 + i].Once()) { SelectSaveSlot(i); BeginGame(); return; }
        if (keyboard[GLFW_KEY_UP].Once()) SelectSaveSlot((saveSlot + 4) % 5);
        if (keyboard[GLFW_KEY_DOWN].Once()) SelectSaveSlot((saveSlot + 1) % 5);
        if (keyboard[GLFW_KEY_DELETE].Once() && occupied[saveSlot]) { slotsDirty = deleteConfirm = true; return; }
        if (click) for (int i=0; i<5; ++i) {
            float y = 155.f+i*62;
            if (HitButton({565,y},{68,36})) { SelectSaveSlot(i); BeginSaveNameEdit(); return; }
            if (HitButton({645,y},{78,36})) {
                if (occupied[i]) { SelectSaveSlot(i); deleteConfirm = true; }
                return;
            }
        }
        if (keyboard[GLFW_KEY_F2].Once() || keyboard[GLFW_KEY_N].Once()) { BeginSaveNameEdit(); return; }
        if (keyboard[GLFW_KEY_ENTER].Once()) { BeginGame(); return; }
        for (int i = 0; i < 5; ++i) if (click && HitButton({ 320, 155.f + i * 62.f }, { 408, 54 })) { SelectSaveSlot(i); BeginGame(); return; }
        return;
    }
    if (screen == RoboScreen::Story) {
        if (keyboard[GLFW_KEY_ESCAPE].Once() || keyboard[GLFW_KEY_ENTER].Once() || click) screen = RoboScreen::Title;
        return;
    }
    if (screen == RoboScreen::Help || screen == RoboScreen::Credits) {
        if (keyboard[GLFW_KEY_ESCAPE].Once() || keyboard[GLFW_KEY_ENTER].Once() || click) screen = RoboScreen::Title;
        return;
    }
    if (screen==RoboScreen::Inventory || screen==RoboScreen::Shop) {
        UpdateInventory(click);
        return;
    }
    if (screen==RoboScreen::LevelUp) {
        if (keyboard[GLFW_KEY_ENTER].Once() || (click && HitButton({400,400},{120,42}))) ConfirmLevelUp();
        return;
    }
    if (screen==RoboScreen::Complete) {
        if (keyboard[GLFW_KEY_ENTER].Once() || (click && HitButton({288,390},{220,44}))) NextMission();
        else if (keyboard[GLFW_KEY_ESCAPE].Once() || (click && HitButton({530,390},{220,44}))) LeaveGame();
        return;
    }
    if (screen == RoboScreen::Map) {
        if (click && roomCleared) for (auto& cell : mapCells) {
            if (cell.portal && HitButton(cell.pos,{37*mapScale.x,27*mapScale.y})) {
                EnterRoom(cell.x,cell.y);
                screen=RoboScreen::Game;
                CheckLevelUp();
                return;
            }
        }
        if (keyboard[GLFW_KEY_ESCAPE].Once() || keyboard[GLFW_KEY_M].Once() || keyboard[GLFW_KEY_I].Once() || click) screen = RoboScreen::Game;
        return;
    }
    if (screen == RoboScreen::Paused) {
        if (keyboard[GLFW_KEY_S].Once() || (click && HitButton({400,340},{320,44}))) { LeaveGame(); return; }
        if (keyboard[GLFW_KEY_ESCAPE].Once() || keyboard[GLFW_KEY_P].Once() || keyboard[GLFW_KEY_ENTER].Once() || click) screen = RoboScreen::Game;
        return;
    }
    if (screen == RoboScreen::GameOver) {
        if (keyboard[GLFW_KEY_ENTER].Once() || click) BeginGame();
        else if (keyboard[GLFW_KEY_ESCAPE].Once()) LeaveGame();
        return;
    }
    if (click && HitButton({752,568},{38,40})) { screen = RoboScreen::Map; return; }
    if (click && HitButton({712,568},{38,40})) { if (CollectLoot()) SaveGame(); screen = RoboScreen::Inventory; return; }
    if (click && HitButton({788,568},{34,40})) { screen = RoboScreen::Paused; return; }
    if (keyboard[GLFW_KEY_ESCAPE].Once() || keyboard[GLFW_KEY_P].Once()) { screen = RoboScreen::Paused; return; }
    if (keyboard[GLFW_KEY_M].Once()) { screen = RoboScreen::Map; return; }
    if (keyboard[GLFW_KEY_I].Once()) { if (CollectLoot()) SaveGame(); screen = RoboScreen::Inventory; return; }
    for (int i=0;i<5;++i) if (keyboard[GLFW_KEY_1+i].Once()) QuickEquip(i);
    int step=keyboard[GLFW_KEY_Q].Once()?-1:keyboard[GLFW_KEY_E].Once()?1:0;
    if (step) {
        int family=gear[0].Family();
        for (int i=1;i<=4;++i) {
            QuickEquip((family+step*i+5)%5);
            if (gear[0].Family()!=family) break;
        }
    }
}

void Game::UpdateGame(float dt) {
    float dx = float(bool(keyboard[GLFW_KEY_D]) || bool(keyboard[GLFW_KEY_RIGHT])) - float(bool(keyboard[GLFW_KEY_A]) || bool(keyboard[GLFW_KEY_LEFT]));
    float dy = float(bool(keyboard[GLFW_KEY_S]) || bool(keyboard[GLFW_KEY_DOWN])) - float(bool(keyboard[GLFW_KEY_W]) || bool(keyboard[GLFW_KEY_UP]));
    StepGame({{dx,dy},WorldToStage(mousePos),!awaitRelease && mouse[GLFW_MOUSE_BUTTON_LEFT]});
}

void Game::StepGame(Controls input) {
    aim=input.target;
    ++gameTicks;
    ++roomTicks;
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
    float dx=input.move.x, dy=input.move.y;
    UpdatePlayerMotion(input.move);
    UpdateMounts();
    if (input.fire) FirePlayer();
    StepCombat(.01f);
    if (shield<.1f && Bonus(19)) {
        for (auto& e : enemies) if (std::hypot(player.x-e.pos.x,player.y-e.pos.y)<200) e.hp-=Bonus(19);
        for (int i=4;i<bagStart;++i) if (gear[i].id==19) gear[i]={};
        effects.push_back({RoboEffect::Kind::Explosion,player,.45f,.45f,400});
    }
    if (shield<.25f && gameTicks-lastMedkit>100) {
        for (int i=4;i<bagStart;++i) if (gear[i].id==21) {
            shield+=gear[i].attribute/Capacity();
            lastMedkit=gameTicks;
            gear[i]={};
            break;
        }
    }
    if (autoplayCheat && shield < .25f) {
        shield=1.f;
        RoboCrashCheckpoint(std::format("autoplay shield refill tick={} room={},{}",gameTicks,roomX,roomY));
    }
    UpdateExperience();
    shield = std::clamp(shield, 0.f, 1.f);
    if (shield <= 0.f) { queuedXP=0; screen = RoboScreen::GameOver; SaveGame(); return; }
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
    auto before = screen;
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
    if (screen==RoboScreen::Map && before!=screen) LayoutMap();
    if (screen!=before && (screen==RoboScreen::Inventory || screen==RoboScreen::Shop)) {
        dragSlot=hoverSlot=-1;
        noticeTicks=0;
        notice.clear();
    }
    if (screen == RoboScreen::Title && keyboard[GLFW_KEY_S].Once()) screen = RoboScreen::Story;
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
        if (keyboard[GLFW_KEY_F10].Once()) delayUpdates.Emplace([this] {
            xx::CaptureBackbuffer(true,saveRoot/"backbuffer.png",true,false);
        });
    }
}

void Game::Draw() {
    if (probeClearOnly) return;
    if (screen == RoboScreen::Title || screen == RoboScreen::Help || screen == RoboScreen::Credits || screen == RoboScreen::Story || screen == RoboScreen::SaveSlots) {
        if (screen == RoboScreen::Story) {
            auto& story = assets.story1;
            DrawFrameStage(story, { 0, 0 }, { 0, 0 });
            DrawRectStage({ 400, 478 }, { 760, 125 }, { 0, 0, 0, 165 }, 4.f);
            labels[0].DrawCached();
            return;
        }
        if (!probeNoImages) DrawFrameStage(assets.menu, { 0, 0 }, { 0, 0 });
        if (!probeNoSdf && screen != RoboScreen::SaveSlots) DrawRectStage({ 400, 310 }, screen == RoboScreen::Title ? XY{300,220} : XY{590,245}, { 0, 0, 0, 130 }, 8.f, 1.f, { 180, 130, 40, 180 });
        if (!probeNoImages && screen != RoboScreen::SaveSlots) DrawFrameStage(assets.logo, { 400, 82 }, { .5f, .5f }, { 1.0f, 1.0f });
        if (screen == RoboScreen::SaveSlots) {
            DrawRectStage({ 400, 300 }, { 610, 470 }, kPanel, 8.f, 2.f, { 45, 120, 180, 255 });
            labels[13].DrawCached();
            for (int i = 0; i < 5; ++i) {
                DrawRectStage({ 400, 155.f + i * 62.f }, { 580, 54 }, i == saveSlot ? xx::RGBA8{ 16, 63, 92, 245 } : xx::RGBA8{ 8, 30, 52, 235 }, 4.f, 1.f, i == saveSlot ? kGold : xx::RGBA8{ 35, 100, 150, 220 });
                DrawRectStage({565,155.f+i*62},{68,36},{19,60,87,255},4);
                DrawRectStage({645,155.f+i*62},{78,36},{46,29,36,255},4);
                slotLabels[i].DrawCached();
                editLabels[i].DrawCached();
                deleteLabels[i].DrawCached();
            }
            labels[14].DrawCached();
            if (saveError) saveErrorLabel.DrawCached();
            if (editingSaveName || deleteConfirm) {
                DrawRectStage({400,300},{600,410},{3,9,19,195},5);
                DrawRectStage({400,300},{500,220},{5,16,28,255},8,2,kGold);
                DrawRectStage({295,365},{180,42},{69,39,23,255},4,1,kGold);
                DrawRectStage({505,365},{180,42},{15,55,80,255},4,1,kBlue);
                acceptLabel.DrawCached(); cancelLabel.DrawCached();
                labels[15].DrawCached();
            }
        } else if (screen == RoboScreen::Title) {
            if (!probeNoText) { titleText.DrawCached(); subtitleText.DrawCached(); }
            for (int i = 0; i < 3; ++i) {
                if (!probeNoSdf) DrawRectStage({ 400.f, 245.f + i * 60.f }, { 245, 42 }, { 7, 25, 54, 230 }, 4.f, 1.f, { 211, 160, 57, 220 });
                if (!probeNoText) labels[i + 1].DrawCached();
            }
        } else if (screen == RoboScreen::Help) {
            labels[4].DrawCached();
        } else {
            creditsText.DrawCached();
            labels[5].DrawCached();
        }
        return;
    }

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
    }
    for (auto const& p : pickups) {
        if (p.kind==RoboPickup::Kind::Chest) { DrawFrameStage(assets.chest,p.pos); continue; }
        xx::RGBA8 c = p.kind == RoboPickup::Kind::Key ? xx::RGBA8{ 255, 200, 50, 255 } : p.kind == RoboPickup::Kind::Cash ? xx::RGBA8{ 80, 230, 150, 255 } : xx::RGBA8{ 60, 160, 255, 255 };
        DrawRectStage(p.pos, { 16, 16 }, c, 5.f, 1.f, { 220, 245, 255, 220 });
    }
    auto tint=playerFlash?xx::RGBA8{255,116,110,255}:xx::RGBA8_White;
    if (Bonus(16)) DrawFrameStage(assets.riot,player,{.5f,.5f},{1,1},tint,bodyRotation);
    DrawFrameStage(assets.playerLegs[stride/3],legPosition,{.5f,.5f},{1,1},tint,legRotation);
    DrawFrameStage(assets.playerHead[std::min(5,(level-1)/5)],player,{.5f,.5f},{1,1},tint,bodyRotation);
    // Weapon children are submitted after the player bitmap in the original
    // Player layer, so their barrels remain visible where they overlap it.
    for (int i=0;i<4;++i) if (gear[i].Gun())
        DrawFrameStage(assets.guns[gear[i].id],gunPositions[i],{.5f,1},
            {(i==0 || i==2) ? -1.f : 1.f,1.f},tint,bodyRotation);
    DrawRectStage({ 85, 42 }, { 150, 12 }, { 7, 14, 29, 220 }, 3.f, 1.f, { 50, 130, 180, 200 });
    DrawRectStage({ 13 + 72.f * shield, 42 }, { 144.f * shield, 5 }, { 54, 175, 255, 235 }, 2.f);
    DrawRectStage({ 85, 54 }, { 150, 8 }, { 7, 14, 29, 220 }, 2.f);
    DrawRectStage({ 12 + 72.f * std::clamp(experience / 100.f, 0.f, 1.f), 54 }, { 144.f * std::clamp(experience / 100.f, 0.f, 1.f), 3 }, { 255, 165, 50, 240 }, 1.f);
    DrawFrameStage(assets.invButton, { 712, 568 }, { .5f, .5f }, { .9f, .9f });
    DrawFrameStage(assets.mapButton, { 752, 568 }, { .5f, .5f }, { .9f, .9f });
    DrawFrameStage(assets.menuButton, { 785, 568 }, { .5f, .5f }, { .9f, .9f });
    hudText.DrawCached();
    overlayText.DrawCached();

    if (screen == RoboScreen::Map) {
        DrawRectStage({ 400, 300 }, { 720, 500 }, kPanel, 8.f, 2.f, { 45, 120, 180, 255 });
        labels[6].DrawCached();
        for (auto& cell : mapCells) {
            DrawFrameStage(cell.base,cell.pos,{.5f,.5f},mapScale);
            if (cell.marker.tex) DrawFrameStage(cell.marker,cell.pos,{.5f,.5f},mapScale);
        }
        labels[7].DrawCached();
    } else if (screen==RoboScreen::Inventory || screen==RoboScreen::Shop) {
        DrawInventory();
    } else if (screen==RoboScreen::LevelUp) {
        DrawRectStage({400,300},{680,302},kPanel,8,2,kGold);
        DrawFrameStage(assets.levelFrame,{367,246});
        DrawFrameStage(assets.levelOK,{400,400});
        if (levelUpTicks>=20 && levelUpTicks<100) {
            float starProgress=std::clamp((levelUpTicks-20)/80.f,0.f,1.f);
            for (int i=1;i<=5;++i) {
                float starScale=1.f+(std::sqrt(float(i))-1.f)*starProgress;
                DrawFrameStage(i&1?assets.levelStar:assets.levelStar2,{608,244},
                    {.5f,.5f},{starScale,starScale},{255,255,255,uint8_t(128*(1-starProgress))});
            }
        }
        for (int i : {7,8,9,12}) labels[i].DrawCached();
    } else if (screen==RoboScreen::Complete) {
        DrawRectStage({400,300},{660,326},kPanel,8,2,kGold);
        DrawFrameStage(assets.complete,{110,172},{0,0});
        for (float x : {288.f,530.f}) DrawRectStage({x,390},{220,44},{10,48,76,255},5,1,kBlue);
        labels[8].DrawCached(); labels[9].DrawCached(); labels[12].DrawCached();
        if (saveError) saveErrorLabel.DrawCached();
    } else if (screen == RoboScreen::Paused) {
        DrawRectStage({ 400, 300 }, { 330, 180 }, { 0, 0, 0, 205 }, 8.f, 2.f, kGold);
        labels[10].DrawCached();
        if (saveError) saveErrorLabel.DrawCached();
    } else if (screen == RoboScreen::GameOver) {
        DrawRectStage({ 400, 300 }, { 390, 220 }, { 0, 0, 0, 220 }, 8.f, 2.f, { 220, 65, 45, 255 });
        labels[11].DrawCached();
    }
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
