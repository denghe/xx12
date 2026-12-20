#pragma once
#include "pch.h"

struct SceneBMTextBench : xx::SceneBase {
	static constexpr int32_t cCopiesPerChar{ 100 };

	int32_t lineCount{};
	int32_t uniqueChars{};
	int32_t totalGlyphs{};
	xx::Weak<xx::Label> infoLabel;
	xx::Weak<xx::Image> infoBg;
	double statAccum{};
	int32_t statFrames{};

	void Init();
	void Update() override;
};
