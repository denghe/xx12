#pragma once
#include "pch.h"

struct SceneUIBasic : xx::SceneBase {
	xx::Shared<xx::Node> ui;
	int32_t clicks{};
	xx::Weak<xx::Label> statusLabel;
	xx::Weak<xx::Label> sliderLabel;
	xx::Weak<xx::Label> ddLabel;
	xx::Weak<xx::Label> inputLabel;

	void Init();
	void Draw() override;
	void OnResize(bool modeChanged_) override;
};
