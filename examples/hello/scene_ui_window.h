#pragma once
#include "pch.h"

struct SceneUIWindow : xx::SceneBase {
	xx::Shared<xx::Node> ui;
	int32_t winSeq{};

	void Init();
	void Draw() override;
	void OnResize(bool modeChanged_) override;
};
