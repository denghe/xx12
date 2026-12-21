#pragma once
#include "pch.h"

struct ZooAssets {
	xx::Frame bgTitle;
	xx::Frame bgGame;
	xx::Frame frameGame;
	xx::Frame scoreLabel;
	xx::Frame levelUp;
	xx::Frame vanish;

	// Index 1..8 (0 unused)
	std::array<xx::Frame, 9> animalNom{};
	std::array<xx::Frame, 9> animalSup{};
	std::array<xx::Frame, 9> animalBlink{};
	std::array<xx::Frame, 9> animalMad{};

	// Special tile 9 (manager / bomb)
	xx::Frame bomFace;
	xx::Frame bomVanish;
	std::array<xx::Frame, 7> bomIcons{};

	// Quota checker icons 1..8
	std::array<xx::Frame, 9> checkerOff{};
	std::array<xx::Frame, 9> checkerOn{};

	// Sound effects (Ogg Opus 48 kHz)
	xx::Shared<xx::SoundSource> sndOpening;
	xx::Shared<xx::SoundSource> sndGame;
	xx::Shared<xx::SoundSource> sndSelect;
	xx::Shared<xx::SoundSource> sndClick;
	xx::Shared<xx::SoundSource> sndCatch;
	xx::Shared<xx::SoundSource> sndCatch1;
	xx::Shared<xx::SoundSource> sndFallEnd;
	xx::Shared<xx::SoundSource> sndFall;
	xx::Shared<xx::SoundSource> sndBuu;
	xx::Shared<xx::SoundSource> sndBom;
	xx::Shared<xx::SoundSource> sndSpVanish;
	xx::Shared<xx::SoundSource> sndVanish[4]; // vanish1, vanish2, vanish3, vanish6
	xx::Shared<xx::SoundSource> sndClear;
	xx::Shared<xx::SoundSource> sndBepBeep;
	xx::Shared<xx::SoundSource> sndBounce;
	xx::Shared<xx::SoundSource> sndPiyo1;
	xx::Shared<xx::SoundSource> sndPiyo2;
	xx::Shared<xx::SoundSource> sndPiyo3;
	xx::Shared<xx::SoundSource> sndPipo1;
	xx::Shared<xx::SoundSource> sndPipo2;
	xx::Shared<xx::SoundSource> sndPyoyon;
	xx::Shared<xx::SoundSource> sndBeep;
	xx::Shared<xx::SoundSource> sndNoTime;
	xx::Shared<xx::SoundSource> sndCurtain;
	xx::Shared<xx::SoundSource> sndUp[4];
};

struct Game : xx::GameBaseEx {
	static constexpr float cStageW{ 350.f };
	static constexpr float cStageH{ 360.f };
	static constexpr int32_t cBoardN{ 8 };
	static constexpr float cBoardX{ 38.f };
	static constexpr float cBoardY{ 55.f };
	static constexpr float cCellSize{ 34.f };

	ZooAssets assets;
	bool soundOn{ true };
	bool headless{};
	int32_t highScore{ 0 };
	int32_t lastScore{ 0 };
	int32_t lastLevel{ 1 };
	double runSeconds{};
	float runStartTime{};
	bool runClockStarted{};

	void Init() override;
	void GfxInit() override;
	void Update() override;
	void Draw() override;
	void OnExit() override;

	void PlaySfx(xx::Shared<xx::SoundSource> const& s, float vol = 0.8f);
	void PlayBgm(xx::Shared<xx::SoundSource> const& s, float vol = 0.45f);
	void StopBgm();
	void ToggleSound();
	void SaveHighScore();
	void LoadHighScore();

	// Flash stage (0..350, 0..360) top-left <-> physical window pixels (centered & scaled by gg.scale)
	static XY StageOrigin();
	static XY StageToWorld(float sx, float sy);
	static XY WorldToStage(XY wp);

	void DrawRectStage(float x, float y, float w, float h, xx::RGBA8 col, float radius = 0.f, float border = 0.f, xx::RGBA8 borderCol = {});
	void DrawFrameStage(xx::Frame& f, float x, float y, XY anchor = { 0.f, 0.f }, XY scale = { 1.f, 1.f }, xx::RGBA8 col = xx::RGBA8_White, float rot = 0.f);
};

extern Game gg;
