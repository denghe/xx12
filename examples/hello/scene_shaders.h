#pragma once
#include "pch.h"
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
