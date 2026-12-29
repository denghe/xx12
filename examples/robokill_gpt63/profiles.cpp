#include "game.h"
#include "crashlog.h"
#include <sstream>

namespace {
std::string DefaultName(int slot) { return std::format("PROFILE {}",slot+1); }

// Write beside the destination. A failed flush or rename leaves the old slot intact.
bool ReplaceFileData(std::filesystem::path const& path, std::string const& data) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(),ec);
    if (ec) return false;
    auto temp = path;
    temp += ".tmp";
    std::ofstream stream(temp,std::ios::binary|std::ios::trunc);
    stream << data;
    stream.close();
    if (!stream) return false;
    std::filesystem::rename(temp,path,ec);
    return !ec;
}
}

// Keep the stored name (and its editable ASCII form) identical across locales.
std::string Game::ProfileLabel(int slot, std::string const& name) const {
    if (chinese && name==DefaultName(slot)) return std::format("档案 {}",slot+1);
    return name;
}

std::filesystem::path Game::SaveSlotPath(int slot) const {
    return saveRoot / std::format("profile{}.sav",slot);
}

std::string Game::ReadSaveName(int slot) const {
    std::ifstream in(SaveSlotPath(slot));
    for (std::string line; std::getline(in,line);)
        if (line.starts_with("name=") && line.size()>5) return line.substr(5,20);
    return DefaultName(slot);
}

bool Game::AnyProfileExists() const {
    for (int i = 0; i < 5; ++i) {
        std::error_code ec;
        if (std::filesystem::exists(SaveSlotPath(i), ec)) return true;
    }
    return false;
}

int Game::ReadCurrentMission(int slot) const {
    int unlocked = -1, episodeIndex = 0, done = 0;
    std::ifstream in(SaveSlotPath(slot));
    for (std::string line; std::getline(in, line);) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        auto key = line.substr(0, eq);
        int value = 0;
        if (!(std::istringstream(line.substr(eq + 1)) >> value)) continue;
        if (key == "currentmission") unlocked = std::clamp(value, 0, 10);
        else if (key == "episode") episodeIndex = std::clamp(value, 0, 9);
        else if (key == "completed") done = value != 0;
    }
    if (unlocked < 0) unlocked = done ? std::min(10, episodeIndex + 1) : episodeIndex;
    return std::clamp(unlocked, 0, 10);
}

void Game::ReadSaveTotals(int slot, int& cash, int& kills) const {
    // End.as reads Profile "cash" and "totalkills" from the selected slot file.
    cash = kills = 0;
    std::ifstream in(SaveSlotPath(slot));
    for (std::string line; std::getline(in, line);) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        auto key = line.substr(0, eq);
        int value = 0;
        if (!(std::istringstream(line.substr(eq + 1)) >> value)) continue;
        if (key == "credits") cash = value;
        else if (key == "totalkills") kills = std::max(0, value);
    }
}

void Game::CreateProfileWithName(int slot, std::string const& name) {
    SelectSaveSlot(slot);
    std::error_code ec;
    auto exists = std::filesystem::exists(savePath, ec);
    std::string data;
    if (exists) {
        std::ifstream in(savePath, std::ios::binary);
        std::ostringstream content;
        content << in.rdbuf();
        if (!in || !content) { saveError = true; return; }
        data = content.str();
    } else if (ec) {
        saveError = true;
        return;
    } else {
        ResetGame();
        episode = 0;
        currentMission = 0;
        auto start = std::find_if(roboEpisode0.begin(), roboEpisode0.end(), [](auto& room){ return room.Has(0); });
        roomX = start->x; roomY = start->y;
        saveName = name;
        data = SerializeProgress();
    }
    if (exists) {
        auto pos = data.starts_with("name=") ? size_t(0) : data.find("\nname=");
        if (pos == std::string::npos) data = "name=" + name + "\n" + data;
        else {
            if (data[pos] == '\n') ++pos;
            auto end = data.find_first_of("\r\n", pos);
            data.replace(pos, end - pos, "name=" + name);
        }
    }
    saveError = !ReplaceFileData(savePath, data);
    if (saveError) return;
    saveName = name;
    slotsDirty = true;
    RefreshSlots();
}

void Game::StartMission(int mission) {
    mission = std::clamp(mission, 0, 9);
    SelectSaveSlot(saveSlot);
    started = false;
    ResetGame();
    LoadSave();
    episode = mission;
    completed = false;
    unlocked.clear(); objectives.clear(); collected.clear();
    roomLoot.clear(); broken.clear(); drops.clear(); cleared.clear();
    stockTicks = keys = noticeTicks = 0;
    dropCount = 0; finalWave = 0; lastMedkit = -101; shopReady = false;
    notice.clear();
    std::fill(gear.begin() + stockStart, gear.end(), Item{});
    shield = 1.f;
    BuildEpisodeMap();
    screen = RoboScreen::Game;
    started = true;
    for (auto coord : roomCoords) {
        int x = int(coord.x), y = int(coord.y);
        auto* room = FindRoom(x, y);
        if (room && room->Has(0)) { EnterRoom(x, y); break; }
    }
    teleportDelta = -80;
    StartCommWindow();
    DuckMainMusic();
    SaveGame();
}

void Game::SelectSaveSlot(int slot) {
    saveSlot = std::clamp(slot,0,4);
    savePath = SaveSlotPath(saveSlot);
    saveName = ReadSaveName(saveSlot);
    slotsDirty = true;
    saveError = false;
}

void Game::BeginSaveNameEdit() {
    saveNameDraft = saveName;
    editingSaveName = slotsDirty = true;
    saveError = false;
}

void Game::CommitSaveNameEdit() {
    auto name = saveNameDraft;
    name.erase(0,name.find_first_not_of(' '));
    name.erase(name.find_last_not_of(' ')+1);
    if (name.empty()) name = DefaultName(saveSlot);

    // A menu operation must never serialize another slot's live game state.
    std::error_code ec;
    auto exists = std::filesystem::exists(savePath,ec);
    std::string data;
    if (exists) {
        std::ifstream in(savePath,std::ios::binary);
        std::ostringstream content;
        content << in.rdbuf();
        if (!in || !content) { saveError = true; return; }
        data = content.str();
    } else if (ec || occupied[saveSlot]) {
        saveError = true;
        return;
    } else {
        ResetGame();
        auto start = std::find_if(roboEpisode0.begin(),roboEpisode0.end(),[](auto& room){ return room.Has(0); });
        episode = 0;
        roomX = start->x; roomY = start->y;
        data = SerializeProgress();
    }
    auto pos = data.starts_with("name=") ? size_t(0) : data.find("\nname=");
    if (pos == std::string::npos) data = "name=" + name + "\n" + data;
    else {
        if (data[pos]=='\n') ++pos;
        auto end = data.find_first_of("\r\n",pos);
        data.replace(pos,end-pos,"name="+name);
    }
    saveError = !ReplaceFileData(savePath,data);
    if (saveError) return;
    saveName = name;
    CancelSaveNameEdit();
}

void Game::CancelSaveNameEdit() {
    editingSaveName = saveError = false;
    saveNameDraft.clear();
    slotsDirty = true;
}

void Game::ResetSave() {
    std::error_code ec;
    std::filesystem::remove(savePath,ec);
    saveError = bool(ec);
    if (!ec) saveName = DefaultName(saveSlot);
    slotsDirty = true;
}

std::string Game::SerializeProgress() const {
    std::ostringstream f;
    f << "version=3\nname=" << saveName << "\nepisode=" << episode << "\ncurrentmission=" << currentMission << "\nroomX=" << roomX << "\nroomY=" << roomY
      << "\nlevel=" << level << "\nexperience=" << experience << "\ncredits=" << credits
      << "\nscore=" << score << "\ntotalkills=" << totalKills << "\nkeys=" << keys << "\nshield=" << shield << "\ncompleted=" << completed
      << "\nstockTicks=" << stockTicks << "\n";
    for (int i=0;i<slotCount;++i) if (auto it=gear[i]; it.id) {
        f << "item=" << i << " " << it.id << " " << it.attribute << " " << it.mods
          << " " << it.rapid << " " << it.boost << "\n";
    }
    f << "dropCount=" << dropCount << "\n";
    for (auto& drop : drops) {
        auto& it=drop.item;
        f << "drop=" << drop.x << " " << drop.y << " " << drop.pos.x << " " << drop.pos.y << " "
          << it.id << " " << it.attribute << " " << it.mods << " " << it.rapid << " " << it.boost
          << " " << (drop.tutorial?1:0) << "\n";
    }
    f<<"xp="<<xp<<"\npendingXP="<<queuedXP<<"\n";
    if (spawnRoomX>-999) f<<"spawn="<<spawnRoomX<<" "<<spawnRoomY<<"\n";
    f<<"hasHadTrap="<<(hasHadTrap?1:0)<<"\nweaponPickup="<<(hadWeaponPickup?1:0)<<"\nitemPickup="<<(hadItemPickup?1:0)<<"\n";
    for (auto [x,y,i] : roomLoot) f<<"loot="<<x<<" "<<y<<" "<<i<<"\n";
    for (auto [x,y,i] : broken) f<<"broken="<<x<<" "<<y<<" "<<i<<"\n";
    for (auto [x,y] : cleared) f << "clear=" << x << " " << y << "\n";
    for (auto [x,y] : objectives) f << "goal=" << x << " " << y << "\n";
    for (auto [x,y,i] : collected) f << "taken=" << x << " " << y << " " << i << "\n";
    for (auto [x,y] : unlocked) f << "open=" << x << " " << y << "\n";
    return f.str();
}

void Game::SaveGame() {
    if (!started) return;
    RoboCrashCheckpoint(std::format("save begin slot={} screen={} mission={} room={},{} tick={} items={} drops={}",
        saveSlot,int(screen),episode,roomX,roomY,gameTicks,gear.size(),drops.size()));
    saveError = !ReplaceFileData(savePath,SerializeProgress());
    slotsDirty = true;
    std::error_code sizeError;
    auto bytes=std::filesystem::file_size(savePath,sizeError);
    RoboCrashCheckpoint(std::format("save end ok={} bytes={} path={}",int(!saveError),sizeError?0ull:bytes,savePath.string()));
}

void Game::LoadSave() {
    int legacyWeapon=0, points=-1, unlockedMission=-1;
    bool legacy=true;
    std::ifstream f(savePath);
    for (std::string line; std::getline(f,line);) {
        auto p = line.find('=');
        if (p==std::string::npos) continue;
        auto key=line.substr(0,p), value=line.substr(p+1);
        std::istringstream in(value);
        if (key=="shield") { float v; if (in>>v) shield=std::clamp(v,0.f,1.f); continue; }
        if (key=="experience") { float v; if (in>>v) experience=std::clamp(v,0.f,100.f); continue; }
        if (key=="spawn") { int x=0,y=0; if (in>>x>>y && x>=-999) { spawnRoomX=x; spawnRoomY=y; } continue; }
        int v;
        if (!(in>>v)) continue;
        if (key=="open") { int y; if (in>>y) unlocked.emplace(v,y); }
        else if (key=="episode") episode=std::clamp(v,0,9);
        else if (key=="roomX") roomX=v;
        else if (key=="roomY") roomY=v;
        else if (key=="level") level=std::clamp(v,1,999);
        else if (key=="credits") credits=v;
        else if (key=="score") score=v;
        else if (key=="totalkills") totalKills=std::max(0,v);
        else if (key=="keys") keys=std::max(0,v);
        else if (key=="version" && v>=2) { gear={}; legacy=false; }
        else if (key=="completed") completed=v!=0;
        else if (key=="currentmission") unlockedMission=std::clamp(v,0,10);
        else if (key=="xp") points=std::max(0,v);
        else if (key=="pendingXP") queuedXP=std::clamp(v,0,500000000);
        else if (key=="hasHadTrap") hasHadTrap=v!=0;
        else if (key=="weaponPickup") hadWeaponPickup=v!=0;
        else if (key=="itemPickup") hadItemPickup=v!=0;
        else if (key=="loot" || key=="broken") {
            int y,i;
            if (in>>y>>i) (key=="loot"?roomLoot:broken).emplace(v,y,i);
        }
        else if (key=="dropCount") dropCount=std::clamp(v,0,7);
        else if (key=="drop") {
            Drop drop{v};
            auto& it=drop.item;
            if (in>>drop.y>>drop.pos.x>>drop.pos.y>>it.id>>it.attribute>>it.mods>>it.rapid>>it.boost) {
                int tutorial=0;
                if (in>>tutorial) drop.tutorial=tutorial!=0;
                if (it.id>=-1 && it.id<=21 && it.rapid>=0 && it.rapid<=20 && it.boost>=0 && it.boost<=75 &&
                    it.attribute>=0 && it.attribute<=1000 && it.mods>=0 && it.mods<=31) drops.push_back(drop);
            }
        }
        else if (key=="stockTicks") stockTicks=std::clamp(v,0,6000);
        else if (key=="clear" || key=="goal" || key=="taken") {
            int y,index;
            if (!(in>>y)) continue;
            if (key=="clear") cleared.emplace(v,y);
            if (key=="goal") objectives.emplace(v,y);
            if (key=="taken" && in>>index) collected.emplace(v,y,index);
        } else if (key=="item" && v>=0 && v<slotCount) {
            Item it;
            if (!(in>>it.id>>it.attribute>>it.mods>>it.rapid>>it.boost)) continue;
            if (it.id<1 || it.id>21 || (v<bagStart && it.Gun()!=(v<4))) continue;
            it.attribute=std::clamp(it.attribute,0,300);
            it.mods&=31;
            it.rapid=std::clamp(it.rapid,0,20);
            it.boost=std::clamp(it.boost,0,75);
            gear[v]=it;
        } else if (legacy && key=="activeWeapon") legacyWeapon=std::clamp(v,0,4);
        else if (legacy && key.starts_with("weapon") && key.ends_with("Unlocked") && v && key[6]>='1' && key[6]<='4') {
            int family=key[6]-'0';
            gear[bagStart+family-1]={family*3+1};
        }
    }
    currentMission = unlockedMission>=0 ? unlockedMission : (completed ? std::min(10, episode+1) : episode);
    xp=points<0?int(experience*.01f*XPForLevel()):std::min(points,500000000);
    if (legacy && legacyWeapon) QuickEquip(legacyWeapon);
    if (std::none_of(gear.begin(),gear.begin()+stockStart,[](auto& it){ return it.Gun(); }))
        gear[0]=gear[1]=Item{1};
    // Original levelgrid keeps "Explored" across save/load; cleared rooms were explored,
    // so seed the runtime visited set (map tiles, connectors and teleport targets).
    for (auto const& room : cleared) visited.insert(room);
}

void Game::LeaveGame() {
    SaveGame();
    if (saveError) return;
    started = false;
    StopCommVoice();
    StopVoice(shopVoice, "alienTalk");
    StopVoice(expVoice, "experienceTick");
    StopVoice(cavernHandle, "cavern");
    StopVoice(inventoryTextVoice, "textPrintRobot");
    StopPropAmbient();
    // Back in the MainMenu scene: GameSoundScene.setBackgroundMusic(menuTrack, 0).
    SetMainMusic(sndMenuTrack, RoboMusicKind::Menu, 0, true);
    screen = RoboScreen::SaveSlots;
    menuFromPage = menuToPage = 3;
    menuAnimTicks = 0;
    menuPageHover = -1;
    titleHoverBtn = -1;
    slotsDirty = true;
    RefreshSlots();
}

std::string Game::SaveSlotSummary(int slot) const {
    if (!occupied[slot]) return TrFmt("{:02}    EMPTY    /    NEW GAME", "{:02}    空档案    /    新游戏",slot+1);
    int lv=1, ep=0, x=0, y=0, cash=0, kills=0;
    std::ifstream in(SaveSlotPath(slot));
    for (std::string line; std::getline(in,line);) {
        auto p=line.find('=');
        if (p==std::string::npos) continue;
        auto key=line.substr(0,p);
        std::istringstream value(line.substr(p+1));
        if (key=="episode") value>>ep;
        if (key=="roomX") value>>x;
        if (key=="roomY") value>>y;
        if (key=="level") value>>lv;
        if (key=="credits") value>>cash;
        if (key=="score") value>>kills;
        if (key=="totalkills") value>>kills;
    }
    return TrFmt("{:02}    {}    /    LV {}\nEP {}   ROOM {},{}    CASH {}   KILLS {}", "{:02}    {}    /    等级 {}\n任务 {}   房间 {},{}    现金 {}   击杀 {}",slot+1,ProfileLabel(slot,ReadSaveName(slot)),lv,ep+1,x,y,cash,kills);
}

void Game::RefreshSlots() {
    constexpr xx::RGBA8 gold{255,205,70,255}, normal{205,224,241,255};
    for (int i=0;i<5;++i) {
        std::error_code ec;
        occupied[i]=std::filesystem::exists(SaveSlotPath(i),ec);
    }
    if (editingSaveName || deleteConfirm) {
        auto msg = editingSaveName ? TrFmt("EDIT PROFILE {:02}\n\n{}_\n\nA-Z   0-9   SPACE   /   20 MAX", "修改档案 {:02} 的名字\n\n{}_\n\n可用英文字母、数字和空格，最多 20 个字符",saveSlot+1,saveNameDraft)
            : TrFmt("DELETE PROFILE {:02}?\n\n{}\n\nTHIS CANNOT BE UNDONE", "删除档案 {:02}？\n\n{}\n\n删除后无法恢复",saveSlot+1,ProfileLabel(saveSlot,saveName));
        DrawText(labels[15],msg,{400,270},15,gold,{.5f,.5f});
        DrawText(acceptLabel,editingSaveName?Tr("SAVE  /  ENTER", "回车  保存"):Tr("DELETE  /  Y", "Y  删除"),{295,365},13,gold,{.5f,.5f});
        DrawText(cancelLabel,Tr("CANCEL  /  ESC", "Esc  取消"),{505,365},13,normal,{.5f,.5f});
    }
    slotsDirty = false;
    ++slotTextRevision;
    RefreshMenuText();
}

void Game::TraceState() {
    constexpr const char* names[]{"title","story","help","credits","slots","name","missions","game","map","inventory","paused","failed","shop","complete","levelup","help","end"};
    auto state = std::format("{} {} {}",names[int(screen)],saveSlot+1,
        editingSaveName ? "edit "+saveNameDraft+"|" : deleteConfirm ? "confirm" : "idle");
    if (screen==RoboScreen::Game)
        state += std::format(" {} {} {:.0f} {:.0f} {} {} {} {}",roomX,roomY,player.x,player.y,blocks.size(),enemies.size(),bullets.size(),effects.size()+particles.size());
    if (screen==RoboScreen::Game && !blocks.empty())
        state+=std::format(" hp={} aim={:.0f},{:.0f} firing={}",blocks.front().hp,aim.x,aim.y,int(mousePrev));
    if (screen==RoboScreen::Shop || screen==RoboScreen::Inventory)
        state+=std::format(" drag={} hover={} cash={} {}",dragSlot,hoverSlot,credits,notice);
    if (screen==RoboScreen::Complete || screen==RoboScreen::Game)
        state+=std::format(" episode={} goals={} wave={}",episode,objectives.size(),finalWave/100);
    if (screen == RoboScreen::EnterName)
        state += " input=" + enterNameDraft + "|";
    if (screen == RoboScreen::Missions)
        state += std::format(" unlock={}", currentMission);
    if (screen==RoboScreen::Game && !enemies.empty()) {
        auto nearest=std::ranges::min_element(enemies,{},[&](auto& e){
            return std::hypot(player.x-e.pos.x,player.y-e.pos.y);
        });
        state+=std::format(" target={:.0f},{:.0f}",nearest->pos.x,nearest->pos.y);
    }
    if (screen==RoboScreen::Game)
        state+=std::format(" legs={:.2f},{} body={:.2f} level={} xp={}/{}",legRotation,stride/3,bodyRotation,level,xp,queuedXP);
    if (screen==RoboScreen::Game) {
        state += " mounts=";
        for (int i=0;i<4;++i)
            state += std::format("{:.1f},{:.1f}{}",gunPositions[i].x,gunPositions[i].y,i==3?"":"|");
        state += " enemyAudit=";
        for (auto const& e : enemies)
            state += std::format("{}:{},{:.2f},{:.2f},{:.1f},{:.1f},{:.1f},{:.1f};",
                e.originalType,e.frame,e.legPhase,e.angle,e.pos.x,e.pos.y,e.spritePos.x,e.spritePos.y);
        state += std::format(" pickups={} drops={} credits={} keys={} tick={} instance={} tp={}",
            pickups.size(),drops.size(),credits,keys,gameTicks,testInstance,teleportDelta);
    }
    if (state==traceLast) return;
    traceLast=state;
    RoboCrashCheckpoint(std::format("state {}",state));
    auto screenEnd = state.find(' ');
    auto screenName = state.substr(0, screenEnd);
    bool screenChanged = screenName != traceFileScreen;
    traceFileScreen = std::string(screenName);
    // Gameplay telemetry changes every tick, so it stays sampled. Menu and
    // profile states only change on input and must be visible immediately.
    if (!screenChanged && screenName == "game" && (++traceFileCounter % 6)) return;
    std::error_code ec;
    std::filesystem::create_directories(saveRoot,ec);
    xx::LogChannelWrite(traceChannel, xx::LogSeverity::Info, state,
        ++traceBufferedLines >= 32 || screenChanged);
    if (traceBufferedLines >= 32 || screenChanged) traceBufferedLines = 0;
}
