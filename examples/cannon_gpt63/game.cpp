#include "pch.h"
#include "game.h"

Game gg;

XY Game::StageOrigin() {
    return { (gg.windowSize.x - cStageW * gg.scale) * 0.5f,
        (gg.windowSize.y - cStageH * gg.scale) * 0.5f };
}

XY Game::StageToWorld(float x, float y) {
    auto o = StageOrigin();
    return { o.x + x * gg.scale, o.y + y * gg.scale };
}

XY Game::WorldToStage(XY p) {
    auto o = StageOrigin();
    float inv = gg.scale > 0.f ? 1.f / gg.scale : 1.f;
    return { (p.x - o.x) * inv, (p.y - o.y) * inv };
}

void Game::DrawRectStage(float x, float y, float w, float h, xx::RGBA8 c, float radius, float border, xx::RGBA8 borderColor) {
    Quad().DrawRoundRect(StageToWorld(x, y), { w * scale, h * scale }, radius * scale, c, border * scale, borderColor, { 0.f, 0.f });
}

void Game::DrawFrameStage(xx::Frame& f, float x, float y, XY anchor, XY s, xx::RGBA8 c, float rot) {
    if (!f.tex) return;
    Quad().Draw(f.tex, f.uvRect, StageToWorld(x, y), anchor, { s.x * scale, s.y * scale }, rot, 1.f, c);
}

void Game::DrawLineStage(float x0, float y0, float x1, float y1, float thickness, xx::RGBA8 c) {
    float dx = x1 - x0, dy = y1 - y0;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.001f) return;
    Quad().DrawRoundRect(StageToWorld((x0 + x1) * 0.5f, (y0 + y1) * 0.5f),
        { len * scale, thickness * scale }, 0.f, c, 0.f, {}, { 0.5f, 0.5f }, std::atan2(dy, dx));
}

void Game::Init() {
    title = "Cannon - C++ port";
    designSize = { cStageW, cStageH };
    windowSize = { 1100, 760 };
    minSize = { 833, 607 };
}

void Game::GfxInit() {
    sound.Init(headless);
    std::filesystem::path base = "assets/gfx";
    if (!std::filesystem::exists(base)) base = "examples/cannon_gpt63/assets/gfx";
    assets.terrain = TryLoadFrame((base / "terrain.jpg").string());
    assets.terrainGrass = TryLoadFrame((base / "terrain_grass.jpg").string());
    assets.tower = TryLoadFrame((base / "tower_cannon.png").string());
    assets.towerIcon = TryLoadFrame((base / "tower_cannon_icon.png").string());
    assets.enemyGround = TryLoadFrame((base / "enemy_ground.png").string());
    assets.enemyAir = TryLoadFrame((base / "enemy_air.png").string());
    assets.enemyBoss = TryLoadFrame((base / "enemy_boss.png").string());
    assets.bullet = TryLoadFrame((base / "bullet.png").string());
    assets.smoke = TryLoadFrame((base / "smoke.png").string());
    assets.shrapnel = TryLoadFrame((base / "shrapnel.png").string());
    assets.glow = TryLoadFrame((base / "glow.png").string());
    std::fill(occupied.begin(), occupied.end(), false);
    txtTitle.SetEx(uiDefaults.font, "CANNON DEFENSE", StageToWorld(16.f, 24.f), 18.f * scale, { 225, 244, 255, 255 }, { 0.f, 0.5f });
    txtHelp.SetEx(uiDefaults.font, "CLICK A GRID CELL TO BUILD  |  SPACE SENDS A WAVE  |  R RESTARTS", StageToWorld(16.f, 584.f), 9.f * scale, { 175, 205, 220, 255 }, { 0.f, 0.5f });
    txtPanelTitle.SetEx(uiDefaults.font, "CANNON TOWER", StageToWorld(748.f, 70.f), 11.f * scale, { 180, 230, 238, 255 }, { 0.5f, 0.5f });
    txtPanelCost.SetEx(uiDefaults.font, "BUILD COST  $40", StageToWorld(748.f, 169.f), 9.f * scale, { 240, 225, 150, 255 }, { 0.5f, 0.5f });
    txtPanelRange.SetEx(uiDefaults.font, "RANGE  190 px", StageToWorld(748.f, 216.f), 9.f * scale, { 175, 205, 220, 255 }, { 0.5f, 0.5f });
}

void Game::SpawnWave() {
    ++wave;
    runningWave = true;
    spawnLeft = 5 + wave * 2;
    spawnTimer = 0.f;
    waveTimer = 28.f;
}

void Game::BuildAt(XY p) {
    int col = (int)std::floor((p.x - cGridX) / cCell);
    int row = (int)std::floor((p.y - cGridY) / cCell);
    if (col < 0 || col >= cCols || row < 0 || row >= cRows) return;
    int idx = GridIndex(col, row);
    if (occupied[(size_t)idx] || gold < 40) return;
    occupied[(size_t)idx] = true;
    towers.push_back({ { cGridX + (col + 0.5f) * cCell, cGridY + (row + 0.5f) * cCell }, 0.f, 1 });
    gold -= 40;
}

void Game::Update() {
    if (!runClockStarted) { runClockStarted = true; runStartTime = time; }
    if (runSeconds > 0.0 && time - runStartTime >= runSeconds) { running = false; return; }
    float dt = std::min(delta, 0.05f);
    bool mouseDown = bool(mouse[GLFW_MOUSE_BUTTON_LEFT]);
    if (mouseDown && !mousePrev) BuildAt(WorldToStage(mousePos));
    mousePrev = mouseDown;
    if (keyboard[GLFW_KEY_SPACE] && !runningWave) SpawnWave();
    if (keyboard[GLFW_KEY_R]) {
        enemies.clear(); towers.clear(); projectiles.clear(); wave = 0; gold = 180; score = 0; lives = 20; runningWave = false;
        std::fill(occupied.begin(), occupied.end(), false);
    }
    effects.clear();

    if (runningWave) {
        waveTimer -= dt;
        spawnTimer -= dt;
        if (spawnLeft > 0 && spawnTimer <= 0.f) {
            bool air = (spawnLeft + wave) % 4 == 0;
            bool boss = wave >= 3 && spawnLeft == 1;
            float hp = boss ? 260.f + wave * 40.f : 70.f + wave * 18.f;
            enemies.push_back({ { cGridX - 24.f, cGridY + 5.5f * cCell }, hp, hp, boss ? 14.f : 22.f + wave * 1.5f, air, boss, false });
            --spawnLeft;
            spawnTimer = 0.75f;
        }
        if (spawnLeft == 0 && enemies.empty()) { runningWave = false; gold += 55 + wave * 10; }
        if (waveTimer <= 0.f && spawnLeft > 0) spawnLeft = 0;
    }

    for (auto& e : enemies) {
        if (e.dead) continue;
        e.pos.x += e.speed * dt;
        e.pos.y = cGridY + (5.5f + std::sin(e.pos.x * 0.018f) * 1.8f) * cCell;
        if (e.pos.x > cGridX + cCols * cCell + 18.f) { e.dead = true; lives = std::max(0, lives - (e.boss ? 3 : 1)); }
    }

    for (auto& t : towers) {
        t.cooldown -= dt;
        if (t.cooldown > 0.f) continue;
        int target = -1;
        float best = 190.f * 190.f;
        for (int i = 0; i < (int)enemies.size(); ++i) {
            auto const& e = enemies[(size_t)i];
            if (e.dead) continue;
            float dx = e.pos.x - t.pos.x, dy = e.pos.y - t.pos.y, d2 = dx * dx + dy * dy;
            if (d2 < best) { best = d2; target = i; }
        }
        if (target >= 0) {
            t.cooldown = 0.62f;
            auto& e = enemies[(size_t)target];
            projectiles.push_back({ t.pos, e.pos, target, 360.f, 34.f + t.level * 12.f });
        }
    }

    for (auto& p : projectiles) {
        if (p.targetIndex < 0 || p.targetIndex >= (int)enemies.size() || enemies[(size_t)p.targetIndex].dead) { p.targetIndex = -1; continue; }
        p.target = enemies[(size_t)p.targetIndex].pos;
        XY d{ p.target.x - p.pos.x, p.target.y - p.pos.y };
        float len = std::sqrt(d.x * d.x + d.y * d.y);
        if (len <= p.speed * dt || len < 0.001f) {
            auto& e = enemies[(size_t)p.targetIndex];
            e.hp -= p.damage;
            effects.push_back(e.pos);
            if (e.hp <= 0.f) { e.dead = true; ++score; gold += e.boss ? 30 : 8; }
            p.targetIndex = -1;
        } else { p.pos.x += d.x / len * p.speed * dt; p.pos.y += d.y / len * p.speed * dt; }
    }
    projectiles.erase(std::remove_if(projectiles.begin(), projectiles.end(), [](auto const& p) { return p.targetIndex < 0; }), projectiles.end());
    enemies.erase(std::remove_if(enemies.begin(), enemies.end(), [](auto const& e) { return e.dead; }), enemies.end());
    txtHud.SetEx(uiDefaults.font, std::format("WAVE {:02d}   CORE {:02d}   SCORE {:04d}   CREDITS ${}", wave, lives, score, gold), StageToWorld(490.f, 24.f), 11.f * scale, { 255, 225, 125, 255 }, { 1.f, 0.5f });
    txtPanelWave.SetEx(uiDefaults.font, runningWave ? "WAVE IN PROGRESS" : "PRESS SPACE TO SEND", StageToWorld(748.f, 270.f), 9.f * scale, { 255, 205, 120, 255 }, { 0.5f, 0.5f });
}

void Game::Draw() {
    DrawRectStage(0.f, 0.f, cStageW, cStageH, { 8, 14, 22, 255 });
    DrawFrameStage(assets.terrainGrass, 14.f, 52.f, { 0.f, 0.f }, { 0.74f, 0.97f }, { 175, 190, 198, 255 });
    DrawRectStage(666.f, 42.f, 159.f, 520.f, { 11, 28, 43, 245 }, 5.f, 1.f, { 54, 112, 140, 255 });
    DrawRectStage(cGridX, cGridY, cCols * cCell, cRows * cCell, { 0, 0, 0, 0 }, 0.f, 1.f, { 90, 150, 170, 130 });
    for (int r = 0; r <= cRows; ++r) DrawLineStage(cGridX, cGridY + r * cCell, cGridX + cCols * cCell, cGridY + r * cCell, 1.f, { 86, 130, 140, 70 });
    for (int c = 0; c <= cCols; ++c) DrawLineStage(cGridX + c * cCell, cGridY, cGridX + c * cCell, cGridY + cRows * cCell, 1.f, { 86, 130, 140, 70 });
    DrawLineStage(cGridX, cGridY + 5.5f * cCell, cGridX + cCols * cCell, cGridY + 5.5f * cCell, 8.f, { 126, 105, 68, 150 });
    for (auto const& t : towers) {
        DrawRectStage(t.pos.x - 14.f, t.pos.y - 14.f, 28.f, 28.f, { 15, 32, 40, 220 }, 4.f, 1.f, { 93, 177, 183, 220 });
        DrawFrameStage(assets.tower, t.pos.x, t.pos.y, { 0.5f, 0.5f }, { 1.4f, 1.4f });
    }
    for (auto const& e : enemies) {
        auto& f = e.boss ? assets.enemyBoss : (e.air ? assets.enemyAir : assets.enemyGround);
        DrawFrameStage(f, e.pos.x, e.pos.y, { 0.5f, 0.5f }, { e.boss ? 1.2f : 1.f, e.boss ? 1.2f : 1.f });
        float ratio = std::clamp(e.hp / e.maxHp, 0.f, 1.f);
        DrawRectStage(e.pos.x - 13.f, e.pos.y - 16.f, 26.f, 3.f, { 35, 15, 18, 230 });
        DrawRectStage(e.pos.x - 13.f, e.pos.y - 16.f, 26.f * ratio, 3.f, e.boss ? xx::RGBA8{ 255, 170, 70, 255 } : xx::RGBA8{ 100, 240, 125, 255 });
    }
    for (auto const& p : projectiles) DrawFrameStage(assets.bullet, p.pos.x, p.pos.y, { 0.5f, 0.5f }, { 0.9f, 0.9f });
    for (auto const& p : effects) DrawFrameStage(assets.smoke, p.x, p.y, { 0.5f, 0.5f }, { 1.2f, 1.2f }, { 255, 220, 150, 220 });
    DrawFrameStage(assets.towerIcon, 748.f, 106.f, { 0.5f, 0.5f }, { 2.f, 2.f });
    DrawRectStage(690.f, 152.f, 110.f, 34.f, { 24, 57, 68, 255 }, 4.f, 1.f, { 90, 180, 180, 255 });
    DrawRectStage(690.f, 199.f, 110.f, 34.f, { 24, 57, 68, 255 }, 4.f, 1.f, { 90, 180, 180, 255 });
    txtPanelTitle.DrawCached();
    txtPanelCost.DrawCached();
    txtPanelRange.DrawCached();
    txtPanelWave.DrawCached();
    txtTitle.DrawCached();
    txtHud.DrawCached();
    txtHelp.DrawCached();
}

void Game::OnExit() {
    sound.Shutdown();
    delayUpdates.Clear();
    ShaderEnd();
}
