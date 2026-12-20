#pragma once
#include "pch.h"

struct SceneTitle : xx::SceneBase {
	enum class Mode : int32_t {
		Title = 0,
		Missions,
		Help,
	};

	Mode mode{ Mode::Title };
	int32_t hoveredMission{ -1 };
	float animTime{};

	xx::BMText txtHeader;
	xx::BMText txtHiScore;
	xx::BMText txtMissionTitle;
	xx::BMText txtMissionInfo;

	bool mouseLeftPrev{};
	std::array<bool, GLFW_KEY_LAST + 1> keyPrev{};
	bool KeyJustPressed(int key);

	void Init();
	void Update() override;
	void Draw() override;
	void OnResize(bool modeChanged_) override;

	void SetMode(Mode m);
	void RebuildUI();
	void SyncTexts();

	static constexpr int32_t cCardCount{ 6 };
	static void GetMissionCardRect(int32_t idx, float& x, float& y, float& w, float& h);
};
