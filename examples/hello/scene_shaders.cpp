#include "pch.h"
#include "game.h"
#include "scene_menu.h"
#include "scene_shaders.h"
#include "ui_gallery.h"
#include <cmath>

namespace {

constexpr float cPi = 3.14159265359f;
constexpr float cTwoPi = 6.28318530718f;

void SetupShaderHud(xx::Shared<xx::Node>& ui, std::string_view title, std::string_view desc) {
	ui.Emplace()->InitRoot(gg.scale);
	auto& back = *ui->Make<xx::LabelButton>();
	back.screenAnchor = xx::ScreenAnchor::TopRight;
	back.Init(10, { -24, 20 }, { 1, 0 }, 20, "Back").onClicked = [] { gg.SwitchScene<SceneMenu>(); };

	auto& t = *ui->Make<xx::Label>();
	t.screenAnchor = xx::ScreenAnchor::TopLeft;
	t.Init(10, { 24, 20 }, 0, 28).SetText(title);

	auto& d = *ui->Make<xx::Label>();
	d.screenAnchor = xx::ScreenAnchor::TopLeft;
	d.Init(10, { 24, 56 }, 0, 16, xx::RGBA8{ 180, 195, 220, 255 }).SetText(desc);

	auto& esc = *ui->Make<xx::Label>();
	esc.screenAnchor = xx::ScreenAnchor::BottomLeft;
	esc.Init(10, { 24, -28 }, 0, 16, xx::RGBA8{ 170, 180, 200, 255 }).SetText("Esc Main Menu  |  F7 VSync  |  F8 Screenshot  |  F9 Status  |  F10 120 FPS cap  |  F11 HDR");
}

xx::Shared<xx::Texture> MakeBadgeTexture(int size = 128, int pad = 16) {
	std::vector<uint32_t> px(size_t(size) * size, 0);
	float cx = (size - 1) * 0.5f;
	float cy = (size - 1) * 0.5f;
	float maxR = (size * 0.5f) - float(pad);
	for (int y = 0; y < size; ++y) {
		for (int x = 0; x < size; ++x) {
			float dx = x - cx;
			float dy = y - cy;
			float r = std::sqrt(dx * dx + dy * dy);
			float ang = std::atan2(dy, dx);
			// 5-pointed star / flower badge
			float starR = maxR * (0.72f + 0.28f * std::cos(ang * 5.f));
			if (r <= starR) {
				float u = r / starR;
				uint8_t R = uint8_t(std::clamp(255.f * (1.f - 0.15f * u), 0.f, 255.f));
				uint8_t G = uint8_t(std::clamp(180.f + 75.f * std::sin(ang * 2.f + 0.5f) * (1.f - 0.5f * u), 0.f, 255.f));
				uint8_t B = uint8_t(std::clamp(120.f + 135.f * u, 0.f, 255.f));
				float edge = std::clamp((starR - r) * 0.8f, 0.f, 1.f);
				uint8_t A = uint8_t(edge * 255.f);
				// Premultiplied RGBA
				R = uint8_t(R * edge);
				G = uint8_t(G * edge);
				B = uint8_t(B * edge);
				px[size_t(y) * size + x] = (uint32_t(A) << 24) | (uint32_t(B) << 16) | (uint32_t(G) << 8) | uint32_t(R);
			}
		}
	}
	return xx::MakeShared<xx::Texture>(xx::LoadTexture(px.data(), size, size, xx::TextureFormat::RGBA8));
}

xx::Shared<xx::Texture> MakeCheckerTexture(int size = 128) {
	std::vector<uint32_t> px(size_t(size) * size, 0);
	for (int y = 0; y < size; ++y) {
		for (int x = 0; x < size; ++x) {
			bool a = ((x / 16) + (y / 16)) & 1;
			uint8_t u = uint8_t((x * 255) / size);
			uint8_t v = uint8_t((y * 255) / size);
			uint8_t R = a ? uint8_t(60 + u * 0.7f) : uint8_t(30 + v * 0.3f);
			uint8_t G = a ? uint8_t(120 + v * 0.5f) : uint8_t(60 + u * 0.3f);
			uint8_t B = a ? uint8_t(220) : uint8_t(110);
			px[size_t(y) * size + x] = 0xFF000000u | (uint32_t(B) << 16) | (uint32_t(G) << 8) | uint32_t(R);
		}
	}
	return xx::MakeShared<xx::Texture>(xx::LoadTexture(px.data(), size, size, xx::TextureFormat::RGBA8));
}

xx::Shared<xx::Texture> MakeLightTexture(int size = 256) {
	std::vector<uint32_t> px(size_t(size) * size, 0);
	float cx = (size - 1) * 0.5f;
	float cy = (size - 1) * 0.5f;
	float maxR = size * 0.5f;
	for (int y = 0; y < size; ++y) {
		for (int x = 0; x < size; ++x) {
			float dx = (x - cx) / maxR;
			float dy = (y - cy) / maxR;
			float d = std::sqrt(dx * dx + dy * dy);
			float intensity = std::clamp(1.f - d, 0.f, 1.f);
			intensity = intensity * intensity;
			uint8_t R = uint8_t(std::clamp(255.f * (0.25f + 1.0f * intensity), 0.f, 255.f));
			uint8_t G = uint8_t(std::clamp(255.f * (0.22f + 0.90f * intensity), 0.f, 255.f));
			uint8_t B = uint8_t(std::clamp(255.f * (0.30f + 0.65f * intensity), 0.f, 255.f));
			px[size_t(y) * size + x] = 0xFF000000u | (uint32_t(B) << 16) | (uint32_t(G) << 8) | uint32_t(R);
		}
	}
	return xx::MakeShared<xx::Texture>(xx::LoadTexture(px.data(), size, size, xx::TextureFormat::RGBA8));
}

xx::Shared<xx::Texture> MakeTileAtlasTexture(int tileSize = 32) {
	constexpr int numTiles = 4;
	int w = tileSize * numTiles;
	int h = tileSize;
	std::vector<uint32_t> px(size_t(w) * h, 0);
	for (int tile = 0; tile < numTiles; ++tile) {
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < tileSize; ++x) {
				uint8_t R = 0, G = 0, B = 0;
				bool border = (x == 0 || y == 0 || x == tileSize - 1 || y == tileSize - 1);
				if (tile == 0) { // grass
					R = 55; G = uint8_t(130 + ((x * 3 + y * 7) % 30)); B = 65;
				} else if (tile == 1) { // brick
					bool mortar = (y % 8 == 0) || (((x + (y / 8) * 8) % 16) == 0);
					R = mortar ? 150 : 185; G = mortar ? 145 : 75; B = mortar ? 140 : 60;
				} else if (tile == 2) { // water
					R = 35; G = uint8_t(100 + ((x + y) % 16) * 2); B = 205;
				} else { // gold block
					R = border ? 190 : 245; G = border ? 140 : 205; B = border ? 40 : 75;
				}
				if (border && tile != 1) { R = uint8_t(R * 0.7f); G = uint8_t(G * 0.7f); B = uint8_t(B * 0.7f); }
				px[size_t(y) * w + (tile * tileSize + x)] = 0xFF000000u | (uint32_t(B) << 16) | (uint32_t(G) << 8) | uint32_t(R);
			}
		}
	}
	return xx::MakeShared<xx::Texture>(xx::LoadTexture(px.data(), w, h, xx::TextureFormat::RGBA8));
}

xx::RGBA8 LerpColor(xx::RGBA8 a, xx::RGBA8 b, float t) {
	auto ch = [t](uint8_t x, uint8_t y) {
		return uint8_t(std::clamp(float(x) + (float(y) - float(x)) * t + 0.5f, 0.f, 255.f));
	};
	return { ch(a.r, b.r), ch(a.g, b.g), ch(a.b, b.b), ch(a.a, b.a) };
}

float Hash01(int i) {
	float v = std::sin(float(i) * 127.1f + 13.7f) * 43758.5453f;
	return v - std::floor(v);
}

// Procedural sunset disc with horizontal cutouts, premultiplied RGBA8 for the sprite quad.
xx::Shared<xx::Texture> MakeCrtSunTexture(int size = 384) {
	std::vector<uint32_t> px(size_t(size) * size, 0);
	constexpr float cutY[]{ 0.50f, 0.57f, 0.64f, 0.71f, 0.775f, 0.835f, 0.895f, 0.945f };
	constexpr float cutH[]{ 0.008f, 0.012f, 0.017f, 0.023f, 0.030f, 0.038f, 0.047f, 0.058f };
	auto mixf = [](float a, float b, float k) { return a + (b - a) * k; };
	for (int y = 0; y < size; ++y) {
		for (int x = 0; x < size; ++x) {
			float nx = ((x + 0.5f) / size) * 2.f - 1.f;
			float ny = ((y + 0.5f) / size) * 2.f - 1.f;
			float dist = std::sqrt(nx * nx + ny * ny);
			float aa = 1.6f / (size * 0.5f);
			float alpha = std::clamp((1.f - dist) / aa + 0.5f, 0.f, 1.f);
			if (alpha <= 0.f) continue;
			float t = (ny + 1.f) * 0.5f;
			float r{}, g{}, b{};
			if (t < 0.55f) {
				float k = t / 0.55f;
				r = 255.f;
				g = mixf(244.f, 156.f, k);
				b = mixf(122.f, 78.f, k);
			}
			else {
				float k = (t - 0.55f) / 0.45f;
				r = 255.f;
				g = mixf(156.f, 52.f, k);
				b = mixf(78.f, 122.f, k);
			}
			float edge = 1.3f / size;
			for (int i = 0; i < int(std::size(cutY)); ++i) {
				alpha *= std::clamp((std::abs(t - cutY[i]) - cutH[i]) / edge + 0.5f, 0.f, 1.f);
			}
			if (alpha <= 0.f) continue;
			uint8_t R = uint8_t(std::clamp(r * alpha + 0.5f, 0.f, 255.f));
			uint8_t G = uint8_t(std::clamp(g * alpha + 0.5f, 0.f, 255.f));
			uint8_t B = uint8_t(std::clamp(b * alpha + 0.5f, 0.f, 255.f));
			uint8_t A = uint8_t(std::clamp(alpha * 255.f + 0.5f, 0.f, 255.f));
			px[size_t(y) * size + x] = (uint32_t(A) << 24) | (uint32_t(B) << 16) | (uint32_t(G) << 8) | uint32_t(R);
		}
	}
	auto tex = xx::MakeShared<xx::Texture>(xx::LoadTexture(px.data(), size, size, xx::TextureFormat::RGBA8));
	tex->SetParm(xx::TextureFilter::Linear, xx::TextureWrap::Clamp);
	return tex;
}

} // namespace

// -----------------------------------------------------------------------------
// 1. Shader_Quad
// -----------------------------------------------------------------------------
void SceneShaderQuad::Init() {
	SetupShaderHud(ui, "Shader_Quad", "Instanced sprite batching: scale, rotation, anchor, tint, HDR colorMult");
	tex = MakeBadgeTexture();
}
void SceneShaderQuad::Update() { t += gg.delta; }
void SceneShaderQuad::Draw() {
	auto& q = gg.Quad();
	float s = gg.scale;
	xx::UVRect uv{ 0, 0, uint16_t(tex->size.x), uint16_t(tex->size.y) };
	constexpr int cols = 7, rows = 4;
	float spacingX = 140.f, spacingY = 120.f;
	float startX = (gg.size.x - (cols - 1) * spacingX) * 0.5f;
	float startY = (gg.size.y - (rows - 1) * spacingY) * 0.5f + 24.f;
	for (int r = 0; r < rows; ++r) {
		for (int c = 0; c < cols; ++c) {
			float phase = t * 1.6f + (r * 0.5f + c * 0.35f);
			float sc = (0.65f + 0.25f * std::sin(phase)) * s;
			float rot = t * (0.4f + 0.1f * r) * ((c & 1) ? 1.f : -1.f);
			float cm = (r == 0) ? (1.f + 0.8f * (0.5f + 0.5f * std::sin(phase * 1.5f))) : 1.f;
			xx::RGBA8 col{
				uint8_t(120 + (c * 20) % 136),
				uint8_t(130 + (r * 35) % 126),
				uint8_t(180 + ((c + r) * 18) % 76),
				uint8_t(r == rows - 1 ? 140 : 255)
			};
			q.Draw(tex.pointer, uv, xx::XY{ startX + c * spacingX, startY + r * spacingY } * s, 0.5f, sc, rot, cm, col);
		}
	}
	SceneBase::Draw();
}

// -----------------------------------------------------------------------------
// 2. Quad Gray Mode
// -----------------------------------------------------------------------------
void SceneShaderQuadGray::Init() {
	SetupShaderHud(ui, "Quad Gray Mode", "Top row: Quad (color)  |  Bottom row: Quad Gray (desaturated)");
	tex = MakeBadgeTexture();
}
void SceneShaderQuadGray::Update() { t += gg.delta; }
void SceneShaderQuadGray::Draw() {
	float s = gg.scale;
	xx::UVRect uv{ 0, 0, uint16_t(tex->size.x), uint16_t(tex->size.y) };
	constexpr int cols = 5;
	float spacing = 190.f;
	float startX = (gg.size.x - (cols - 1) * spacing) * 0.5f;
	float yTop = gg.size.y * 0.38f;
	float yBot = gg.size.y * 0.68f;
	xx::RGBA8 tints[cols]{
		{ 255, 255, 255, 255 },
		{ 255, 110, 110, 255 },
		{ 110, 255, 140, 255 },
		{ 120, 170, 255, 255 },
		{ 255, 220, 100, 255 }
	};
	for (int c = 0; c < cols; ++c) {
		float rot = t * 0.7f + c * 0.5f;
		float cm = 0.8f + 0.5f * (0.5f + 0.5f * std::sin(t * 2.f + c));
		gg.Quad().Draw(tex.pointer, uv, xx::XY{ startX + c * spacing, yTop } * s, 0.5f, s, rot, cm, tints[c]);
	}
	for (int c = 0; c < cols; ++c) {
		float rot = t * 0.7f + c * 0.5f;
		float cm = 0.8f + 0.5f * (0.5f + 0.5f * std::sin(t * 2.f + c));
		gg.Quad().DrawGray(tex.pointer, uv, xx::XY{ startX + c * spacing, yBot } * s, 0.5f, s, rot, cm, tints[c]);
	}
	SceneBase::Draw();
}

// -----------------------------------------------------------------------------
// 3. Quad Outline Mode
// -----------------------------------------------------------------------------
void SceneShaderQuadOutline::Init() {
	SetupShaderHud(ui, "Quad Outline Mode", "8-tap alpha silhouette outline with customizable thickness & color");
	tex = MakeBadgeTexture(128, 18);
}
void SceneShaderQuadOutline::Update() { t += gg.delta; }
void SceneShaderQuadOutline::Draw() {
	auto& sh = gg.Quad();
	float s = gg.scale;
	// Reserve padding in texRect so uv.x - thickness - 1 stays >= 0
	xx::UVRect uv{ 14, 14, uint16_t(tex->size.x - 28), uint16_t(tex->size.y - 28) };
	struct Preset { float baseThick; xx::RGBA8 color; float scale; };
	Preset presets[5]{
		{ 1.5f, { 255, 255, 255, 255 }, 1.05f },
		{ 3.0f, { 255, 70, 90, 255 }, 1.05f },
		{ 4.5f, { 60, 235, 255, 255 }, 1.05f },
		{ 6.0f, { 255, 215, 40, 255 }, 1.05f },
		{ 2.5f, { 120, 255, 110, 255 }, 1.45f },
	};
	float spacing = 210.f;
	float startX = (gg.size.x - 4 * spacing) * 0.5f;
	float cy = gg.size.y * 0.54f;
	for (int i = 0; i < 5; ++i) {
		float thick = presets[i].baseThick + 1.2f * std::sin(t * 2.5f + i * 0.9f);
		sh.DrawOutline(tex.pointer, uv, xx::XY{ startX + i * spacing, cy } * s, 0.5f, presets[i].scale * s,
			std::sin(t * 1.1f + i) * 0.35f, 1.f, xx::RGBA8_White, presets[i].color, std::max(1.f, thick));
	}
	SceneBase::Draw();
}

// -----------------------------------------------------------------------------
// 4. Shader_QuadLight
// -----------------------------------------------------------------------------
void SceneShaderQuadLight::Init() {
	SetupShaderHud(ui, "Shader_QuadLight", "Dual-texture lighting: sprite multiplied by animated radial lightmap");
	tex = MakeCheckerTexture(256);
	lightTex = MakeLightTexture(256);
}
void SceneShaderQuadLight::Update() { t += gg.delta; }
void SceneShaderQuadLight::Draw() {
	float s = gg.scale;
	// Draw lit quad centered and scaled with the window
	auto& sh = gg.QuadLight();
	float cm = 1.2f + 0.5f * std::sin(t * 2.f);
	sh.Alloc(tex.pointer, lightTex.pointer, 1)->Fill(tex->Rect(), gg.size * 0.5f * s, 0.5f, 1.6f * s, 0.f, cm, xx::RGBA8{ 255, 255, 255, 255 });
	// Overlay rotating light preview with normal Quad so lighting contrast is easy to see
	auto& q = gg.Quad();
	xx::UVRect uv{ 0, 0, uint16_t(tex->size.x), uint16_t(tex->size.y) };
	float rx = gg.size.x * 0.5f + std::cos(t * 1.3f) * 260.f;
	float ry = gg.size.y * 0.55f + std::sin(t * 1.3f) * 140.f;
	q.Draw(lightTex.pointer, uv, xx::XY{ rx, ry } * s, 0.5f, 0.55f * s, 0.f, 1.3f, xx::RGBA8{ 255, 220, 160, 120 });
	SceneBase::Draw();
}

// -----------------------------------------------------------------------------
// 5. Quad TilingOffset Mode
// -----------------------------------------------------------------------------
void SceneShaderQuadTilingOffset::Init() {
	SetupShaderHud(ui, "Quad TilingOffset Mode", "UV tiling & scrolling offset per quad instance");
	tex = MakeCheckerTexture(128);
	tex->SetParm(xx::TextureFilter::Linear, xx::TextureWrap::Repeat);
}
void SceneShaderQuadTilingOffset::Update() { t += gg.delta; }
void SceneShaderQuadTilingOffset::Draw() {
	auto& q = gg.Quad();
	float s = gg.scale;
	xx::UVRect uv{ 0, 0, uint16_t(tex->size.x), uint16_t(tex->size.y) };
	struct TileDemo { xx::XY tiling; xx::XY speed; float scale; xx::RGBA8 color; };
	TileDemo demos[4]{
		{ { 2.f, 2.f }, { 0.4f, 0.2f }, 1.6f, xx::RGBA8_White },
		{ { 4.f, 4.f }, { -0.8f, 0.5f }, 1.6f, { 255, 200, 180, 255 } },
		{ { 8.f, 2.f }, { 1.5f, 0.0f }, 1.6f, { 180, 255, 220, 255 } },
		{ { 3.f, 6.f }, { 0.0f, -1.2f }, 1.6f, { 200, 210, 255, 255 } },
	};
	float spacing = 260.f;
	float startX = (gg.size.x - 3 * spacing) * 0.5f;
	float cy = gg.size.y * 0.54f;
	for (int i = 0; i < 4; ++i) {
		xx::XY offset{ t * demos[i].speed.x, t * demos[i].speed.y };
		q.DrawTilingOffset(tex.pointer, uv, xx::XY{ startX + i * spacing, cy } * s, 0.5f, demos[i].scale * s, demos[i].tiling, offset, 0.f, 1.f, demos[i].color);
	}
	SceneBase::Draw();
}

// -----------------------------------------------------------------------------
// 6. Shader_Line
// -----------------------------------------------------------------------------
void SceneShaderLine::Init() {
	SetupShaderHud(ui, "Shader_Line", "Primitive line-strip batching: circles, rectangles, starburst, sine wave");
}
void SceneShaderLine::Update() { t += gg.delta; }
void SceneShaderLine::Draw() {
	auto& line = gg.Line();
	float s = gg.scale;
	// Nested rotating circles
	xx::XY center{ gg.size.x * 0.3f, gg.size.y * 0.54f };
	for (int i = 0; i < 6; ++i) {
		float r = (40.f + i * 28.f) * s;
		int segs = 6 + i * 6;
		xx::RGBA8 col{ uint8_t(80 + i * 30), uint8_t(220 - i * 25), 255, 255 };
		line.DrawCircle(center * s, r, t * (i % 2 ? 0.6f : -0.6f), segs, col);
	}
	// Rectangles
	xx::XY rectBase{ gg.size.x * 0.54f, gg.size.y * 0.30f };
	for (int i = 0; i < 5; ++i) {
		float pad = i * 20.f;
		xx::RGBA8 col{ 255, uint8_t(100 + i * 35), uint8_t(200 - i * 30), 255 };
		line.DrawRect(xx::XY{ rectBase.x + pad, rectBase.y + pad } * s, xx::XY{ 340.f - pad * 2.f, 220.f - pad * 2.f } * s, col);
	}
	// Animated sine wave polyline
	constexpr int N = 120;
	auto* pts = line.Alloc(N);
	float x0 = gg.size.x * 0.10f * s;
	float w = gg.size.x * 0.80f * s;
	float y0 = gg.size.y * 0.80f * s;
	for (int i = 0; i < N; ++i) {
		float u = float(i) / float(N - 1);
		pts[i].x = x0 + u * w;
		pts[i].y = y0 + (std::sin(u * 12.f + t * 4.f) * 32.f + std::cos(u * 27.f - t * 2.3f) * 10.f) * s;
		pts[i].r = uint8_t(120 + 135 * u);
		pts[i].g = uint8_t(255 - 100 * u);
		pts[i].b = 255;
		pts[i].a = 255;
	}
	SceneBase::Draw();
}

// -----------------------------------------------------------------------------
// 7. Shader_HPBar
// -----------------------------------------------------------------------------
void SceneShaderHPBar::Init() {
	SetupShaderHud(ui, "Shader_HPBar", "Procedural GPU health/progress bars: border, background, foreground, value");
}
void SceneShaderHPBar::Update() { t += gg.delta; }
void SceneShaderHPBar::Draw() {
	auto& sh = gg.HPBar();
	float s = gg.scale;
	xx::RGBA8 fgColors[6]{
		{ 235, 65, 65, 255 },
		{ 70, 210, 95, 255 },
		{ 65, 165, 250, 255 },
		{ 250, 200, 50, 255 },
		{ 210, 95, 245, 255 },
		{ 65, 235, 215, 255 }
	};
	constexpr int cols = 3, rows = 6;
	float startX = (gg.size.x - (cols * 280.f + (cols - 1) * 40.f)) * 0.5f;
	float startY = 170.f;
	for (int r = 0; r < rows; ++r) {
		for (int c = 0; c < cols; ++c) {
			float phase = t * (0.9f + 0.18f * c) + r * 0.7f;
			float v = 0.5f + 0.5f * std::sin(phase);
			float w = 220.f + c * 35.f;
			float h = 14.f + r * 5.f;
			sh.Alloc()->Fill(
				xx::XY{ startX + c * 320.f, startY + r * 78.f } * s,
				xx::XY{ w, h } * s,
				{ 220, 225, 235, 255 },
				{ 25, 28, 38, 230 },
				fgColors[r],
				v
			);
		}
	}
	SceneBase::Draw();
}

// -----------------------------------------------------------------------------
// 8. Shader_Numbers
// -----------------------------------------------------------------------------
void SceneShaderNumbers::Init() {
	SetupShaderHud(ui, "Shader_Numbers", "Ultra-fast GPU-decoded bitmap numbers (integers, signed, string formatted)");
}
void SceneShaderNumbers::Update() { t += gg.delta; }
void SceneShaderNumbers::Draw() {
	auto& sh = gg.Numbers();
	float s = gg.scale;
	int32_t counter = static_cast<int32_t>(t * 1234.f);
	sh.Alloc()->Fill(xx::XY{ gg.size.x * 0.15f, 190.f } * s, 4.0f * s, { 255, 235, 90, 255 }, counter);
	sh.Alloc()->Fill(xx::XY{ gg.size.x * 0.15f, 275.f } * s, 3.2f * s, { 255, 110, 110, 255 }, -counter, true);
	sh.Alloc()->Fill(xx::XY{ gg.size.x * 0.15f, 350.f } * s, 2.6f * s, { 110, 240, 255, 255 }, "3.1415926");
	sh.Alloc()->Fill(xx::XY{ gg.size.x * 0.15f, 415.f } * s, 2.6f * s, { 140, 255, 150, 255 }, "+999999");

	// Floating damage numbers grid
	constexpr int cols = 8, rows = 4;
	float startX = gg.size.x * 0.12f;
	float startY = 500.f;
	for (int r = 0; r < rows; ++r) {
		for (int c = 0; c < cols; ++c) {
			int32_t val = (r * 1000 + c * 137 + static_cast<int32_t>(t * 60.f)) % 99999;
			float yOff = std::sin(t * 3.f + c * 0.8f + r * 1.1f) * 12.f;
			xx::RGBA8 col{ uint8_t(150 + (c * 13) % 106), uint8_t(150 + (r * 25) % 106), 255, 255 };
			sh.Alloc()->Fill(xx::XY{ startX + c * 130.f, startY + r * 52.f + yOff } * s, 1.8f * s, col, val);
		}
	}
	SceneBase::Draw();
}

// -----------------------------------------------------------------------------
// 9. Shader_Tiled
// -----------------------------------------------------------------------------
void SceneShaderTiled::Init() {
	SetupShaderHud(ui, "Shader_Tiled", "Single-quad GPU tilemap renderer (4-tile atlas + per-tile brightness)");
	constexpr int tilePx = 32;
	constexpr int mapW = 24, mapH = 14;
	tilesTex = MakeTileAtlasTexture(tilePx);
	std::vector<std::array<uint8_t, 2>> cells(size_t(mapW) * mapH);
	for (int y = 0; y < mapH; ++y) {
		for (int x = 0; x < mapW; ++x) {
			uint8_t tileIdx = 0;
			if (x == 0 || y == 0 || x == mapW - 1 || y == mapH - 1) tileIdx = 1;
			else if (x >= 8 && x <= 15 && y >= 5 && y <= 8) tileIdx = 2;
			else if (((x + y) % 7 == 0) && (x % 3 == 0)) tileIdx = 3;
			uint8_t mul = uint8_t(160 + ((x * 13 + y * 29) % 96));
			cells[size_t(y) * mapW + x] = { tileIdx, mul };
		}
	}
	mapTex = xx::MakeShared<xx::TiledTexture>(xx::LoadTiledTexture(cells.data(), mapW, mapH, { mapW, mapH }));
}
void SceneShaderTiled::Update() { t += gg.delta; }
void SceneShaderTiled::Draw() {
	float s = gg.scale;
	float tileSize = 32.f;
	float scale = (1.15f + 0.12f * std::sin(t * 1.2f)) * s;
	// tiled.vs.hlsl centers the map at pos and multiplies (pos + uv - size*0.5) * scale
	xx::XY pos = (gg.windowSize * 0.5f + xx::XY{ 0.f, 24.f * s }) / scale;
	gg.Tiled().Alloc(tilesTex, mapTex)->Fill(pos, scale, tileSize, { float(mapTex->mapSize.x), float(mapTex->mapSize.y) });
	SceneBase::Draw();
}

// -----------------------------------------------------------------------------
// 10. Shader_TexVert
// -----------------------------------------------------------------------------
void SceneShaderTexVert::Init() {
	SetupShaderHud(ui, "Shader_TexVert", "Instanced vertex-texture animation (16 baked frames, 1 draw call)");
	tex = MakeCheckerTexture(128);

	constexpr int32_t numVerts = 6; // 2 triangles = 1 quad
	constexpr int32_t numFrames = 16;
	int texW = numVerts * 2;
	int texH = numFrames;
	// Each vertex has 2 RGBA32F texels: (x, y, u_px, v_px), (r, g, b, a)
	std::vector<float> buf(size_t(texW) * texH * 4, 0.f);
	float tw = float(tex->size.x), th = float(tex->size.y);
	for (int f = 0; f < numFrames; ++f) {
		float phase = (float(f) / float(numFrames)) * cTwoPi;
		float sx = 1.0f + 0.25f * std::sin(phase);
		float sy = 1.0f - 0.20f * std::sin(phase);
		float skew = 18.f * std::cos(phase);
		float r = 0.65f + 0.35f * std::sin(phase);
		float g = 0.65f + 0.35f * std::sin(phase + 2.094f);
		float b = 0.65f + 0.35f * std::sin(phase + 4.188f);
		float x0 = -45.f * sx + skew, y0 = -45.f * sy;
		float x1 =  45.f * sx + skew, y1 = -45.f * sy;
		float x2 = -45.f * sx - skew, y2 =  45.f * sy;
		float x3 =  45.f * sx - skew, y3 =  45.f * sy;
		struct V { float x, y, u, v; };
		V verts[6]{
			{ x0, y0, 0, 0 }, { x1, y1, tw, 0 }, { x2, y2, 0, th },
			{ x2, y2, 0, th }, { x1, y1, tw, 0 }, { x3, y3, tw, th }
		};
		for (int v = 0; v < numVerts; ++v) {
			size_t idx = (size_t(f) * texW + v * 2) * 4;
			buf[idx + 0] = verts[v].x;
			buf[idx + 1] = verts[v].y;
			buf[idx + 2] = verts[v].u;
			buf[idx + 3] = verts[v].v;
			buf[idx + 4] = r;
			buf[idx + 5] = g;
			buf[idx + 6] = b;
			buf[idx + 7] = 1.f;
		}
	}
	vertTex = xx::MakeShared<xx::VertTexture>(xx::LoadVertTexture(buf.data(), texW, texH, numVerts, numFrames));
}
void SceneShaderTexVert::Update() { t += gg.delta; }
void SceneShaderTexVert::Draw() {
	constexpr int cols = 8, rows = 4;
	float s = gg.scale;
	auto* inst = gg.TexVert().Alloc(tex, vertTex, cols * rows);
	float spacingX = 128.f, spacingY = 120.f;
	float startX = (gg.size.x - (cols - 1) * spacingX) * 0.5f;
	float startY = (gg.size.y - (rows - 1) * spacingY) * 0.5f + 24.f;
	int i = 0;
	for (int r = 0; r < rows; ++r) {
		for (int c = 0; c < cols; ++c, ++i) {
			inst[i].pos = xx::XY{ startX + c * spacingX, startY + r * spacingY } * s;
			inst[i].scale = 0.85f * s;
			inst[i].frameIndex = (static_cast<int>(t * 14.f) + c + r * 3) % vertTex->numFrames;
		}
	}
	SceneBase::Draw();
}

// -----------------------------------------------------------------------------
// 11. Shader_Spine
// -----------------------------------------------------------------------------
void SceneShaderSpine::Init() {
	SetupShaderHud(ui, "Shader_Spine", "Direct textured triangle-list mesh (animated wave ribbon via Alloc)");
	tex = MakeCheckerTexture(128);
}
void SceneShaderSpine::Update() { t += gg.delta; }
void SceneShaderSpine::Draw() {
	constexpr int segs = 28;
	float s = gg.scale;
	auto* v = gg.Spine().Alloc(tex.pointer, segs * 6);
	float x0 = gg.size.x * 0.12f;
	float w = gg.size.x * 0.76f;
	float cy = gg.size.y * 0.54f;
	float halfH = 85.f;
	auto makeVert = [&](int i, float ySign) {
		float u = float(i) / float(segs);
		float x = x0 + u * w;
		float wave = std::sin(u * 8.f + t * 3.f) * 65.f;
		float thick = halfH * (0.55f + 0.45f * std::cos(u * 5.f - t * 2.f));
		xx::Shader_SpineData d{};
		d.pos = xx::XY{ x, cy + wave + ySign * thick } * s;
		d.uv = { u * float(tex->size.x) * 2.f, (ySign < 0 ? 0.f : float(tex->size.y)) };
		d.color = {
			uint8_t(120 + 135 * (0.5f + 0.5f * std::sin(u * 6.f + t * 2.f))),
			uint8_t(120 + 135 * (0.5f + 0.5f * std::sin(u * 6.f + t * 2.f + 2.094f))),
			uint8_t(120 + 135 * (0.5f + 0.5f * std::sin(u * 6.f + t * 2.f + 4.188f))),
			255
		};
		return d;
	};
	int k = 0;
	for (int i = 0; i < segs; ++i) {
		auto a = makeVert(i, -1.f);
		auto b = makeVert(i + 1, -1.f);
		auto c = makeVert(i, +1.f);
		auto d = makeVert(i + 1, +1.f);
		v[k++] = a; v[k++] = b; v[k++] = c;
		v[k++] = c; v[k++] = b; v[k++] = d;
	}
	SceneBase::Draw();
}

// -----------------------------------------------------------------------------
// 12. Shader_Quad SDF Uber (Ring / Sector / RoundRect / Glow)
// -----------------------------------------------------------------------------
void SceneShaderQuadSDF::Init() {
	SetupShaderHud(ui, "Shader_Quad SDF Uber", "Single-batch procedural Ring, Sector, RoundRect, and Glow");
}
void SceneShaderQuadSDF::Update() { t += gg.delta; }
void SceneShaderQuadSDF::Draw() {
	float s = gg.scale;
	auto& q = gg.Quad();

	float yTop = gg.size.y * 0.38f;
	float yBot = gg.size.y * 0.72f;
	float cx[4]{
		gg.size.x * 0.16f,
		gg.size.x * 0.385f,
		gg.size.x * 0.615f,
		gg.size.x * 0.84f,
	};

	// Row 1: Ring (radial-fill AoE ring, thin ring, dashed rotating attack range, soft HDR pulse)
	q.DrawRing(xx::XY{ cx[0], yTop } * s, 90.f * s, 0.90f, { 70, 180, 255, 220 }, 0.f, 0.f, 0.5f, 0.f, 1.f, {}, 0.6f);
	q.DrawRing(xx::XY{ cx[1], yTop } * s, 90.f * s, 0.88f, { 90, 255, 160, 255 });
	q.DrawRing(xx::XY{ cx[2], yTop } * s, 95.f * s, 0.86f, { 255, 210, 70, 255 }, 0.f, 16.f, 0.55f, t * 0.6f, 1.3f);
	float pulse = 0.75f + 0.25f * std::sin(t * 3.f);
	q.DrawRing(xx::XY{ cx[3], yTop } * s, (70.f + 22.f * pulse) * s, 0.78f, { 255, 85, 110, 230 }, 0.10f, 0.f, 0.5f, 0.f, 1.5f);

	// Row 2: Sector (cone warning + cooldown sweep), RoundRect (filled & bordered), Glow (soft HDR halo)
	float sweep = (0.35f + 0.65f * (0.5f + 0.5f * std::sin(t * 1.4f))) * 1.2f;
	q.DrawSector(xx::XY{ cx[0], yBot } * s, 100.f * s, 0.0f, t * 0.7f, sweep, { 255, 75, 75, 140 }, 0.03f, { 255, 180, 120, 255 });
	float cd = std::fmod(t * 0.35f, 1.f) * cPi;
	q.DrawSector(xx::XY{ cx[1], yBot } * s, 95.f * s, 0.55f, -cPi * 0.5f + cd, cd, { 70, 220, 255, 200 }, 0.025f, { 220, 245, 255, 255 });
	q.DrawRoundRect(xx::XY{ cx[2], yBot } * s, xx::XY{ 230.f, 110.f } * s, 24.f * s, { 35, 50, 80, 235 }, 4.f * s, { 110, 195, 255, 255 }, 0.5f, std::sin(t * 0.9f) * 0.12f);
	float glowPulse = 1.1f + 0.5f * std::sin(t * 2.4f);
	q.DrawGlow(xx::XY{ cx[3], yBot } * s, 125.f * s, { 255, 190, 90, 255 }, 2.2f, 0.08f, glowPulse);
	q.DrawGlow(xx::XY{ cx[3], yBot } * s, 65.f * s, { 120, 220, 255, 220 }, 3.0f, 0.12f, 1.4f);

	SceneBase::Draw();
}

// -----------------------------------------------------------------------------
// 13. Shader_QuadSimple (Non-Uber Normal-only)
// -----------------------------------------------------------------------------
void SceneShaderQuadSimple::Init() {
	SetupShaderHud(ui, "Shader_QuadSimple", "Dedicated non-Uber Normal-only sprite batching: scale, rotation, anchor, tint, HDR colorMult, addColor");
	tex = MakeBadgeTexture();
}
void SceneShaderQuadSimple::Update() { t += gg.delta; }
void SceneShaderQuadSimple::Draw() {
	auto& q = gg.QuadSimple();
	float s = gg.scale;
	xx::UVRect uv{ 0, 0, uint16_t(tex->size.x), uint16_t(tex->size.y) };
	constexpr int cols = 7, rows = 4;
	float spacingX = 140.f, spacingY = 120.f;
	float startX = (gg.size.x - (cols - 1) * spacingX) * 0.5f;
	float startY = (gg.size.y - (rows - 1) * spacingY) * 0.5f + 24.f;
	for (int r = 0; r < rows; ++r) {
		for (int c = 0; c < cols; ++c) {
			float phase = t * 1.6f + (r * 0.5f + c * 0.35f);
			float sc = (0.65f + 0.25f * std::sin(phase)) * s;
			float rot = t * (0.4f + 0.1f * r) * ((c & 1) ? 1.f : -1.f);
			float cm = (r == 0) ? (1.f + 0.8f * (0.5f + 0.5f * std::sin(phase * 1.5f))) : 1.f;
			xx::RGBA8 col{
				uint8_t(120 + (c * 20) % 136),
				uint8_t(130 + (r * 35) % 126),
				uint8_t(180 + ((c + r) * 18) % 76),
				uint8_t(r == rows - 1 ? 140 : 255)
			};
			xx::RGBA8 add = (r == 1) ? xx::RGBA8{ uint8_t(60 * (0.5f + 0.5f * std::sin(phase))), 30, 0, 0 } : xx::RGBA8{};
			q.Draw(tex.pointer, uv, xx::XY{ startX + c * spacingX, startY + r * spacingY } * s, 0.5f, sc, rot, cm, col, add);
		}
	}
	SceneBase::Draw();
}

// -----------------------------------------------------------------------------
// 14. Shader_QuadGoldenRays (Standalone)
// -----------------------------------------------------------------------------
void SceneShaderQuadGoldenRays::Init() {
	SetupShaderHud(ui, "Shader_QuadGoldenRays", "Standalone procedural radiating golden rays + center glow + per-ray flicker");
}
void SceneShaderQuadGoldenRays::Update() { t += gg.delta; }
void SceneShaderQuadGoldenRays::Draw() {
	auto& rays = gg.QuadGoldenRays();
	float s = gg.scale;
	xx::XY center = xx::XY{ gg.size.x * 0.5f, gg.size.y * 0.54f } * s;
	float r = gg.size.y * 0.42f * s;
	rays.Draw(center, -t, r,
		{ 255, 255, 250, 255 }, { 255, 224, 112, 255 },
		12.f, 2.f, 1.1f, 0.5f, 0.1f, 2.0f, 1.0f, 1.0f);
	rays.Draw(center, t, r,
		{ 255, 255, 250, 255 }, { 255, 224, 112, 255 },
		24.f, 2.f, 1.1f, 0.1f, 0.1f, 2.0f, 1.0f, 1.0f);
	SceneBase::Draw();
}

// -----------------------------------------------------------------------------
// 15. Shader_TiledEx
// -----------------------------------------------------------------------------
constexpr std::string_view cTileLegend = "Alpine: IDs 0-351   |   ID 65535: transparent, showing Orbit";

void SceneShaderTiledEx::Init() {
	SetupShaderHud(ui, "Shader_TiledEx", "16-bit tile IDs  |  22 x 16 grid, 40 x 31 px per tile  |  Hover to inspect  |  Hold Space to pause");
	background = gallery::Resource(L"ORBIT");
	// Read the existing 880 x 496 illustration as a grid. TiledEx clamps samples inside each cell.
	atlas = gallery::Resource(L"ALPINE");
	SetSplit(cols);
	info = ui->Make<xx::Label>();
	info->screenAnchor = xx::ScreenAnchor::Center;
	info->Init(10, { 0, 322 }, .5f, 20, 0xBCD9FF_rgb).SetText(cTileLegend);
}

void SceneShaderTiledEx::SetSplit(int step) {
	split = step;
	for (int y = 0; y < rows; ++y) {
		// Offset the wipe by up to two tiles per row, in half-tile steps.
		int stagger = y * 7 % 9 - 4;
		for (int x = 0; x < cols; ++x) {
			int id = y * cols + x;
			// IDs 0..351 restore the original image. An out-of-range ID lets the background show through.
			cells[id] = 2 * x + stagger < split ? uint16_t(id) : UINT16_MAX;
		}
	}
	if (!mapTex.texture) mapTex = xx::LoadTiledTextureEx(cells.data(), cols, rows);
	else mapTex.texture.Upload(cells.data(), cols * sizeof(uint16_t));
}

void SceneShaderTiledEx::Update() {
	if (!gg.keyboard[GLFW_KEY_SPACE]) t += gg.delta;
	int step = cols + int(std::round((cols + 4) * std::sin(t * .55f)));
	if (step != split) SetSplit(step);

	center = gg.windowSize * .5f;
	scale = gg.scale * 1.15f;
	auto origin = center - atlas.Size() * (.5f * scale);
	auto cell = ((gg.mousePos - origin) / (tileSize * scale)).Floor();
	bool inside = gg.mouseInWindow && !gg.GameInputBlocked() && !cell.IsOutOfEdge(mapTex.mapSize);
	int index = inside ? int(cell.y) * cols + int(cell.x) : -1;
	int id = inside ? cells[index] : -1;
	highlight = origin + cell * tileSize * scale;
	if (index == hovered && id == shownId) return;
	hovered = index;
	shownId = id;
	if (!inside) info->SetText(cTileLegend);
	else info->SetText(std::format("Cell ({}, {})   |   ID {}   |   {}", index % cols, index / cols, id,
		id == UINT16_MAX ? "Transparent: Orbit" : "Alpine"));
}

void SceneShaderTiledEx::Draw() {
	gg.Quad().DrawFrame(background, center, scale);
	gg.TiledEx().Alloc(atlas, &mapTex)->Fill(center / scale, scale, tileSize);
	if (hovered >= 0) gg.Quad().DrawRoundRect(highlight, tileSize * scale, 0, {}, 2.f * gg.scale, xx::RGBA8_White, 0);
	SceneBase::Draw();
}

// -----------------------------------------------------------------------------
// 16. Shader_CRT (extracted from Ooo / shLoopHeroCRT)
// -----------------------------------------------------------------------------
void SceneShaderCRT::Init() {
	SetupShaderHud(ui, "Shader_CRT",
		"Extracted from Ooo shLoopHeroCRT: G *= sin(v * u_resolution.y) * 0.2 + 1, R/B *= cos(...) * 0.2 + 1  |  Hold Space: raw");
	status = ui->Make<xx::Label>();
	status->screenAnchor = xx::ScreenAnchor::BottomRight;
	status->Init(10, { -24, -28 }, { 1, 0 }, 16, xx::RGBA8{ 255, 224, 130, 255 }).SetText("");
	fb.Init();
	sunTex = MakeCrtSunTexture(384);
}

void SceneShaderCRT::Update() {
	t += gg.delta;
	raw = bool(gg.keyboard[GLFW_KEY_SPACE]);
	int32_t w = std::max(1, int32_t(gg.windowSize.x + 0.5f));
	int32_t h = std::max(1, int32_t(gg.windowSize.y + 0.5f));
	EnsureCanvas(w, h);
	RefreshStatus(w, h);
}

void SceneShaderCRT::EnsureCanvas(int32_t w, int32_t h) {
	if (canvas && canvas->size.x == float(w) && canvas->size.y == float(h)) return;
	canvas = xx::MakeShared<xx::Texture>();
	canvas->Make({ float(w), float(h) }, false);
}

void SceneShaderCRT::RefreshStatus(int32_t w, int32_t h) {
	if (raw == statusRaw && w == shownW && h == shownH) return;
	statusRaw = raw;
	shownW = w;
	shownH = h;
	if (raw) status->SetText(std::format("CRT OFF  |  raw source  |  {} x {}", w, h));
	else status->SetText(std::format("CRT ON  |  Shader_CRT  |  u_resolution = {} x {}", w, h));
}

void SceneShaderCRT::Draw() {
	fb.DrawTo(canvas, xx::RGBA8{ 7, 8, 22, 255 }, [&] { DrawSource(); });
	if (raw) {
		gg.Quad().Draw(canvas.pointer, canvas->Rect(), {}, { 0.f, 0.f }, { 1.f, 1.f }, 0.f, 1.f, xx::RGBA8_White);
	}
	else {
		gg.CRT().Draw(canvas.pointer, canvas->size);
	}
	SceneBase::Draw();
}

void SceneShaderCRT::DrawSource() {
	auto& q = gg.Quad();
	float s = gg.scale;
	float W = gg.size.x, H = gg.size.y;
	float cx = W * 0.5f;
	float horizonY = H * 0.60f;
	auto whiteTex = gg.whiteTex.tex.pointer;
	auto whiteRect = gg.whiteTex.uvRect;
	// Solid rectangle. Vertex colour is premultiplied because the engine blends with (One, OneMinusSrcAlpha).
	auto rect = [&](float x, float y, float w, float h, xx::RGBA8 c, float alpha = 1.f) {
		float a = alpha * float(c.a) / 255.f;
		xx::RGBA8 pc{
			uint8_t(std::clamp(float(c.r) * a + 0.5f, 0.f, 255.f)),
			uint8_t(std::clamp(float(c.g) * a + 0.5f, 0.f, 255.f)),
			uint8_t(std::clamp(float(c.b) * a + 0.5f, 0.f, 255.f)),
			uint8_t(std::clamp(a * 255.f + 0.5f, 0.f, 255.f)) };
		q.Draw(whiteTex, whiteRect, { x * s, y * s }, { 0.f, 0.f }, { w * s, h * s }, 0.f, 1.f, pc);
	};
	auto circle = [&](float x, float y, float r, xx::RGBA8 c, float cm = 1.f) {
		q.DrawRoundRect({ x * s, y * s }, { r * 2.f * s, r * 2.f * s }, r * s, c, 0.f, {}, { 0.5f, 0.5f }, 0.f, cm);
	};
	auto bar = [&](float x, float y, float w, float h, float radians, xx::RGBA8 c, float cm = 1.f) {
		q.DrawRoundRect({ x * s, y * s }, { w * s, h * s }, h * 0.5f * s, c, 0.f, {}, { 0.5f, 0.5f }, radians, cm);
	};

	// ---- sky gradient ----
	static constexpr xx::RGBA8 skyStops[]{
		{ 7, 9, 28, 255 }, { 22, 16, 58, 255 }, { 60, 26, 96, 255 },
		{ 128, 42, 112, 255 }, { 214, 76, 108, 255 }, { 255, 134, 86, 255 } };
	auto skyAt = [&](float t) {
		t = std::clamp(t, 0.f, 1.f) * float(std::size(skyStops) - 1);
		int i = std::min(int(t), int(std::size(skyStops)) - 2);
		return LerpColor(skyStops[i], skyStops[i + 1], t - float(i));
	};
	constexpr int skyBands = 24;
	for (int i = 0; i < skyBands; ++i) {
		float t0 = float(i) / skyBands, t1 = float(i + 1) / skyBands;
		float y0 = t0 * horizonY;
		float y1 = t1 * horizonY + (i + 1 < skyBands ? 1.f : 0.f);
		rect(0.f, y0, W, y1 - y0, skyAt((t0 + t1) * 0.5f));
	}

	// ---- twinkling stars ----
	for (int i = 0; i < 64; ++i) {
		float x = Hash01(i * 3 + 1) * W;
		float y = 14.f + Hash01(i * 3 + 2) * (horizonY * 0.62f);
		float fs = Hash01(i * 3 + 3);
		float tw = 0.30f + 0.70f * (0.5f + 0.5f * std::sin(t * (1.1f + fs * 2.4f) + float(i) * 1.7f));
		xx::RGBA8 base = (i % 5 == 0) ? xx::RGBA8{ 255, 188, 224, 255 }
			: ((i % 3 == 0) ? xx::RGBA8{ 168, 228, 255, 255 } : xx::RGBA8{ 244, 244, 255, 255 });
		float sz = 1.6f + fs * 2.2f;
		rect(x - sz * 0.5f, y - sz * 0.5f, sz, sz, base, tw);
		if (fs > 0.72f) {
			rect(x - sz * 1.9f, y - 0.5f, sz * 3.8f, 1.0f, base, tw * 0.55f);
			rect(x - 0.5f, y - sz * 1.9f, 1.0f, sz * 3.8f, base, tw * 0.55f);
		}
	}

	// ---- sun: warm halo + gradient disc with cutout bands ----
	float sunY = horizonY - H * 0.075f;
	float sunR = H * 0.165f;
	q.DrawGlow({ cx * s, sunY * s }, sunR * 2.5f * s, { 255, 120, 70, 255 }, 2.4f, 0.12f, 0.85f);
	q.Draw(sunTex.pointer, sunTex->Rect(), { cx * s, sunY * s }, 0.5f,
		{ (sunR * 2.f / sunTex->size.x) * s, (sunR * 2.f / sunTex->size.y) * s }, 0.f, 1.f, xx::RGBA8_White);

	// ---- ground ----
	xx::RGBA8 gTop{ 34, 14, 58, 255 }, gBot{ 5, 4, 14, 255 };
	constexpr int groundBands = 10;
	for (int i = 0; i < groundBands; ++i) {
		float t0 = float(i) / groundBands, t1 = float(i + 1) / groundBands;
		float y0 = horizonY + t0 * (H - horizonY);
		float y1 = horizonY + t1 * (H - horizonY);
		rect(0.f, y0, W, y1 - y0 + (i + 1 < groundBands ? 1.f : 0.f), LerpColor(gTop, gBot, (t0 + t1) * 0.5f));
	}

	// ---- horizon glow ----
	rect(0.f, horizonY - 14.f, W, 28.f, { 255, 90, 160, 255 }, 0.10f);
	rect(0.f, horizonY - 7.f, W, 14.f, { 255, 110, 170, 255 }, 0.16f);
	rect(0.f, horizonY - 3.f, W, 6.f, { 255, 150, 190, 255 }, 0.35f);
	bar(cx, horizonY, W, 2.4f, 0.f, { 255, 214, 236, 255 }, 1.25f);

	// ---- perspective floor grid ----
	constexpr int hLines = 15;
	float scroll = std::fmod(t * 0.28f, 1.f);
	for (int i = 0; i < hLines; ++i) {
		float p = (float(i) + scroll) / float(hLines);
		float y = horizonY + (H - horizonY) * p * p;
		xx::RGBA8 c = LerpColor({ 72, 236, 255, 255 }, { 255, 86, 208, 255 }, p);
		c.a = uint8_t(60.f + 195.f * p);
		float th = 1.0f + 2.6f * p;
		bar(cx, y, W, th, 0.f, c, 0.65f + 0.65f * p);
	}
	for (int k = -10; k <= 10; ++k) {
		float bx = cx + float(k) * W * 0.085f;
		float dx = bx - cx, dy = (H + 2.f) - horizonY;
		float len = std::sqrt(dx * dx + dy * dy);
		float ang = std::atan2(dy, dx);
		float mx = (cx + bx) * 0.5f, my = (horizonY + H + 2.f) * 0.5f;
		float fk = std::abs(float(k)) / 10.f;
		xx::RGBA8 c = LerpColor({ 80, 240, 255, 255 }, { 255, 96, 214, 255 }, fk);
		c.a = uint8_t(205.f - 70.f * fk);
		bar(mx, my, len, 7.f, ang, c, 0.30f);
		bar(mx, my, len, 2.0f, ang, c, 1.20f);
	}

	// ---- floating neon rings ----
	{
		xx::XY p1{ W * 0.16f, H * 0.33f };
		q.DrawRing(p1 * s, 58.f * s, 0.86f, { 120, 240, 255, 235 }, 0.02f, 14.f, 0.55f, t * 0.55f, 1.35f);
		q.DrawRing(p1 * s, 33.f * s, 0.80f, { 90, 200, 255, 210 }, 0.02f, 0.f, 0.5f, 0.f, 1.0f);
		xx::XY p2{ W * 0.84f, H * 0.30f };
		q.DrawRing(p2 * s, 46.f * s, 0.84f, { 255, 120, 220, 235 }, 0.02f, 10.f, 0.58f, -t * 0.7f, 1.4f);
		q.DrawRing(p2 * s, 26.f * s, 0.78f, { 255, 150, 230, 210 }, 0.02f, 0.f, 0.5f, 0.f, 1.0f);
	}

	// ---- bright orb with a short trail ----
	{
		float oy0 = H * 0.30f;
		float ampX = W * 0.33f;
		auto orbPos = [&](float tt) {
			return xx::XY{ cx + std::sin(tt * 0.55f) * ampX, oy0 + std::sin(tt * 1.1f) * 34.f };
		};
		auto op = orbPos(t);
		q.DrawGlow(op * s, 46.f * s, { 90, 200, 255, 200 }, 2.2f, 0.15f, 1.0f);
		for (int i = 5; i >= 1; --i) {
			auto tp = orbPos(t - float(i) * 0.045f);
			circle(tp.x, tp.y, 9.f - float(i) * 1.3f, { 140, 226, 255, uint8_t(200 - i * 30) });
		}
		circle(op.x, op.y, 11.f, { 245, 255, 255, 255 });
	}

	// ---- arcade score readout (bitmap digits) ----
	gg.Numbers().Alloc()->Fill({ (W - 320.f) * s, 102.f * s }, 2.8f * s, { 255, 232, 120, 255 }, "013370");
	gg.Numbers().Alloc()->Fill({ (W - 320.f) * s, 146.f * s }, 1.7f * s, { 150, 240, 255, 255 }, "0042");
}

