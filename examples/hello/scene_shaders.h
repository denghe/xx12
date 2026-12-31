#pragma once
#include "pch.h"
#include "xx_framebuffer.h"
#include <array>

struct SceneShaderQuad : xx::SceneBase {
	xx::Shared<xx::Texture> tex;
	float t{};
	void Init();
	void Update() override;
	void Draw() override;
};

struct SceneShaderQuadGray : xx::SceneBase {
	xx::Shared<xx::Texture> tex;
	float t{};
	void Init();
	void Update() override;
	void Draw() override;
};

struct SceneShaderQuadOutline : xx::SceneBase {
	xx::Shared<xx::Texture> tex;
	float t{};
	void Init();
	void Update() override;
	void Draw() override;
};

struct SceneShaderQuadLight : xx::SceneBase {
	xx::Shared<xx::Texture> tex;
	xx::Shared<xx::Texture> lightTex;
	float t{};
	void Init();
	void Update() override;
	void Draw() override;
};

struct SceneShaderQuadSimple : xx::SceneBase {
	xx::Shared<xx::Texture> tex;
	float t{};
	void Init();
	void Update() override;
	void Draw() override;
};

struct SceneShaderQuadTilingOffset : xx::SceneBase {
	xx::Shared<xx::Texture> tex;
	float t{};
	void Init();
	void Update() override;
	void Draw() override;
};

struct SceneShaderQuadGoldenRays : xx::SceneBase {
	float t{};
	void Init();
	void Update() override;
	void Draw() override;
};

struct SceneShaderLine : xx::SceneBase {
	float t{};
	void Init();
	void Update() override;
	void Draw() override;
};

struct SceneShaderHPBar : xx::SceneBase {
	float t{};
	void Init();
	void Update() override;
	void Draw() override;
};

struct SceneShaderNumbers : xx::SceneBase {
	float t{};
	void Init();
	void Update() override;
	void Draw() override;
};

struct SceneShaderTiled : xx::SceneBase {
	xx::Shared<xx::Texture> tilesTex;
	xx::Shared<xx::TiledTexture> mapTex;
	float t{};
	void Init();
	void Update() override;
	void Draw() override;
};

struct SceneShaderTiledEx : xx::SceneBase {
	static constexpr int cols = 22, rows = 16;
	static constexpr XY tileSize{ 40, 31 };
	xx::Frame background, atlas;
	xx::TiledTexture mapTex;
	std::array<uint16_t, cols * rows> cells{};
	xx::Shared<xx::Label> info;
	float t{}, scale{};
	XY center{}, highlight{};
	int split{}, hovered{ -1 }, shownId{ -1 };
	void Init();
	void SetSplit(int step);
	void Update() override;
	void Draw() override;
};

struct SceneShaderTexVert : xx::SceneBase {
	xx::Shared<xx::Texture> tex;
	xx::Shared<xx::VertTexture> vertTex;
	float t{};
	void Init();
	void Update() override;
	void Draw() override;
};

struct SceneShaderSpine : xx::SceneBase {
	xx::Shared<xx::Texture> tex;
	float t{};
	void Init();
	void Update() override;
	void Draw() override;
};

struct SceneShaderQuadSDF : xx::SceneBase {
	float t{};
	void Init();
	void Update() override;
	void Draw() override;
};

// 320x240 in-game pipeline: a 320x240 surface goes through FillGap -> ShockWave,
// is drawn at an integer scale inside tiled border/frame sprites, and is wrapped by
// Shader_CRT when isFilter is on, with u_resolution = (320 * scale, 240 * scale).
struct SceneCRTGame : xx::SceneBase {
	// Shockwave state; durations are in seconds.
	struct ShockState {
		float posX{}, posY{};
		float amount{}, spread{}, width{};
		float time{}, maxTime{ 2.f }, maxAmount{}, maxSpread{}, maxWidth{};
		bool ticking{};
		void Trigger(float x, float y, float startTime, float maxTime_, float maxAmount_, float maxSpread_, float maxWidth_);
		void Update(float dt);
		void Compute();
		void Reset();
	};
	xx::FrameBuffer fb;
	xx::Shared<xx::Texture> sourceTexture;
	XY restoreSize{};
	xx::Shared<xx::Texture> appSurface;
	xx::Shared<xx::Texture> gapSurface;
	xx::Shared<xx::Texture> finalSurface;
	xx::Shared<xx::Label> status;
	ShockState shock;
	float t{};
	int32_t frameNo{};
	float shakeAmp{}, shakeX{}, shakeY{};
	bool filter{ true };
	bool spaceWasDown{}, clickWasDown{};
	bool statusShown{};
	bool shownFilter{ true };
	int32_t shownScale{}, shownW{}, shownH{};
	~SceneCRTGame() override;
	void Init();
	void Update() override;
	void Draw() override;
	void EnsureSurfaces();
	void DrawRoom();
	void Present(int32_t scale, int32_t xx, int32_t yy);
	void PlayAreaRect(int32_t& scale, int32_t& xx, int32_t& yy) const;
	void RefreshStatus(int32_t scale);
};
