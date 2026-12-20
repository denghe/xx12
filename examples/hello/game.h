#pragma once
#include "pch.h"

struct Game : xx::GameBaseEx {
	static constexpr float cFps{ 120 };
	static constexpr float cDelta{ 1.f / cFps };

	double runSeconds{};
	float runStartTime{};
	bool runClockStarted{}, escapeDown{};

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
