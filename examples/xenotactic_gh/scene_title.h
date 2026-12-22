#pragma once
#include "pch.h"

struct SceneTitle : xx::SceneBase {
	enum class Mode : int32_t {
		Title = 0,
		Missions,
		Help,
	};

	static constexpr int32_t cMissionCount{ 6 };

	Mode mode{ Mode::Title };
	int32_t hoveredMission{ -1 };
	int32_t hoveredButton{ -1 };   // 0..2 = title buttons, 3 = back
	float animTime{};

	// Cached single-line texts (rebuilt on mode change / resize only).
	xx::BMText txtVersion;
	std::array<xx::BMText, 3> btnTitle;
	xx::BMText txtHeader;
	std::array<xx::BMText, cMissionCount> txtInfo1;
	std::array<xx::BMText, cMissionCount> txtInfo2;
	std::array<xx::BMText, cMissionCount> txtInfo3;
	std::array<std::array<xx::BMText, 3>, cMissionCount> txtLock;
	xx::BMText txtBack;

	bool mouseLeftPrev{};
	std::array<bool, GLFW_KEY_LAST + 1> keyPrev{};
	bool KeyJustPressed(int key);

	void Init();
	void Update() override;
	void Draw() override;
	void OnResize(bool modeChanged_) override;

	void SetMode(Mode m);
	void SyncTexts();

	// Card grid: 2 columns x 3 rows.
	static void GetMissionCardRect(int32_t idx, float& x, float& y, float& w, float& h);
	static void GetTitleButtonRect(int32_t idx, float& x, float& y, float& w, float& h);
	static void GetBackRect(float& x, float& y, float& w, float& h);

	void DrawHoverFrame(float x, float y, float w, float h);
	void DrawLockIcon(float x, float y, xx::RGBA8 col);
};
