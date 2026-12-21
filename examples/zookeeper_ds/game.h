#pragma once
#include "pch.h"

struct Game : xx::GameBaseEx {
	double runSeconds{};
	float runStartTime{};
	bool runClockStarted{}, escapeDown{};

	// automation / debugging
	std::string shotPath;      // --shot <png>: save one backbuffer capture and exit
	int shotFrame{ 12 };       // --shot-frame N
	std::string startState;    // --state <name>
	uint32_t seed{ 0x12345678u };
	bool autoplay{};           // --autoplay: scripted AI plays the game (logic verification)
	bool tour{};                // --tour: walk through all screens & pause/quit (verification)
	double shotTime{ -1.0 };   // --shot-time S: capture at wall time S instead of frame count
	float debugXWidth{ -1.f }; // --xwidth N: override timer gauge at game start (debug)
	std::string debugBoard;    // --board 8x8 digits separated by '/': override board at game start (debug)
	float debugMouseX{ -1.f }, debugMouseY{ -1.f }; // --mouse x,y: virtual cursor position (debug)
	bool captured{};
	double shotWaitUntil{};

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
