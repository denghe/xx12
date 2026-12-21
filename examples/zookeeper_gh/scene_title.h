#pragma once
#include "pch.h"

struct SceneTitle : xx::SceneBase {
	enum class Mode { Title, HowTo, Story, Credit };
	Mode mode{ Mode::Title };
	float animTime{};

	xx::BMText txtTitle;
	xx::BMText txtSub;
	xx::BMText txtHighScore;
	xx::BMText txtInfoTitle;
	std::vector<xx::BMText> txtInfoLines;

	void Init();
	void Update() override;
	void Draw() override;
	void OnResize(bool modeChanged_) override;

private:
	void RebuildUI();
	void RefreshTexts();
	void SetMode(Mode m);
};
