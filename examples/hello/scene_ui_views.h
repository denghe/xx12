#pragma once
#include "pch.h"

struct SceneUIViews : xx::SceneBase {
	int32_t logSeq{};
	xx::Weak<xx::LogView> logView;
	xx::Weak<xx::Label> colorLabel;

	void Init();
};
