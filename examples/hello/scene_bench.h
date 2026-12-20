#pragma once
#include "pch.h"
#include <TaskScheduler.h>

struct SceneBench : xx::SceneBase {
	static constexpr int32_t cTexCount{ 256 };
	int32_t quadCount{ 100000 };
	float quadScale{ 0.25f };
	int32_t warmupFrames{ 20 };
	int32_t measureFrames{ 120 };

	struct PhaseStats {
		const char* name{};
		int32_t quads{};
		std::vector<double> submitMs;
		std::vector<double> frameMs;
		void Print() const;
	};

	std::vector<xx::Shared<xx::Texture>> textures;
	std::vector<xx::XY> positions;
	std::vector<xx::DX12BindlessIndices> cachedBindless;
	enki::TaskScheduler scheduler;
	PhaseStats stats[4];
	int32_t phaseCount{ 2 };
	int32_t phase{};
	int32_t frameInPhase{};
	std::chrono::steady_clock::time_point lastFrameTime{};
	bool hasLastFrame{};
	bool testMT{};
	bool testCrossover{};
	int32_t crossIdx{};
	int32_t crossSubPhase{};
	std::vector<double> crossStMs, crossMtMs;

	void Init();
	void Draw() override;
};
