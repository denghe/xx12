#pragma once
#include "pch.h"

struct SceneUIViews : xx::SceneBase {
	xx::Shared<xx::Node> ui;
	int32_t logSeq{};
	xx::Weak<xx::LogView> logView;
	xx::Weak<xx::Label> colorLabel;

	void Init();
	void Draw() override;
	void OnResize(bool modeChanged_) override;
};
