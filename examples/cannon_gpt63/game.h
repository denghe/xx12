#pragma once
#include "pch.h"

struct CannonAssets {
    xx::Frame terrain;
    xx::Frame terrainGrass;
    xx::Frame tower;
    xx::Frame towerIcon;
    xx::Frame enemyGround;
    xx::Frame enemyAir;
    xx::Frame enemyBoss;
    xx::Frame bullet;
    xx::Frame smoke;
    xx::Frame shrapnel;
    xx::Frame glow;
};

struct CannonEnemy {
    XY pos{};
    float hp{ 100.f };
    float maxHp{ 100.f };
    float speed{ 26.f };
    bool air{};
    bool boss{};
    bool dead{};
};

struct CannonTower {
    XY pos{};
    float cooldown{};
    int level{ 1 };
};

struct CannonProjectile {
    XY pos{};
    XY target{};
    int targetIndex{ -1 };
    float speed{ 360.f };
    float damage{ 34.f };
};

struct Game : xx::GameBaseEx {
    static constexpr float cStageW{ 833.f };
    static constexpr float cStageH{ 607.f };
    static constexpr float cGridX{ 18.f };
    static constexpr float cGridY{ 76.f };
    static constexpr float cCell{ 32.f };
    static constexpr int cCols{ 20 };
    static constexpr int cRows{ 14 };

    CannonAssets assets;
    std::vector<CannonEnemy> enemies;
    std::vector<CannonTower> towers;
    std::vector<CannonProjectile> projectiles;
    std::vector<XY> effects;
    xx::BMText txtTitle, txtHud, txtHelp, txtPanelTitle, txtPanelCost, txtPanelRange, txtPanelWave;
    bool headless{};
    bool runningWave{};
    int wave{ 0 };
    int gold{ 180 };
    int score{};
    int lives{ 20 };
    float waveTimer{};
    float spawnTimer{};
    int spawnLeft{};
    float runStartTime{};
    double runSeconds{};
    bool runClockStarted{};
    bool mousePrev{};
    std::array<bool, cCols * cRows> occupied{};

    void Init() override;
    void GfxInit() override;
    void Update() override;
    void Draw() override;
    void OnExit() override;

    static XY StageOrigin();
    static XY StageToWorld(float x, float y);
    static XY WorldToStage(XY p);
    void DrawRectStage(float x, float y, float w, float h, xx::RGBA8 c, float radius = 0.f, float border = 0.f, xx::RGBA8 borderColor = {});
    void DrawFrameStage(xx::Frame& f, float x, float y, XY anchor = { 0.5f, 0.5f }, XY s = { 1.f, 1.f }, xx::RGBA8 c = xx::RGBA8_White, float rot = 0.f);
    void DrawLineStage(float x0, float y0, float x1, float y1, float thickness, xx::RGBA8 c);
    void SpawnWave();
    void BuildAt(XY stagePos);
    int GridIndex(int col, int row) const { return row * cCols + col; }
};

extern Game gg;
