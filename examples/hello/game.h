#pragma once
#include "pch.h"

struct Game : xx::GameBaseEx {
	static constexpr float cFps{ 120 };
	static constexpr float cDelta{ 1.f / cFps };

	double runSeconds{};
	float runStartTime{};
	bool runClockStarted{}, escapeDown{}, benchMode{}, benchMT{}, benchCrossover{}, bmtextBenchMode{};
	int32_t benchThreads{ 0 }; // 0 = auto (capped by Shader_Quad::cMaxParallelWorkers)
	int32_t benchQuads{ 100000 };
	float benchQuadSize{ 2.f };
	int32_t uiTheme{}; // Keep the gallery selection across scenes.
	std::filesystem::path uiCaptureDir;
	int32_t uiCaptureIndex{};
	bool uiCaptureFailed{};

	void Init() override;
	void GfxInit() override;
	void Update() override;
	void Draw() override;
	void Delay() override;
	void Stat() override;
	void OnFocus(bool focused_) override;
	void OnMouseWheel(double xoffset, double yoffset) override;
	void OnExit() override;
};
extern Game gg;
