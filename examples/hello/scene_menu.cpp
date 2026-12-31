#include "pch.h"
#include "game.h"
#include "scene_menu.h"
#include "scene_ui_basic.h"
#include "scene_ui_views.h"
#include "scene_ui_window.h"
#include "scene_ui_settings.h"
#include "scene_bmtext_bench.h"
#include "scene_shaders.h"

void SceneMenu::Init() {
	ui.Emplace()->InitRoot();
	auto& title = *ui->Make<xx::Label>();
	title.screenAnchor = xx::ScreenAnchor::Center;
	title.Init(1, { 0, -270 }, 0.5f, 44).SetText("Main Menu");

	auto addHeader = [&](float offsetX, std::string_view text) {
		auto& lbl = *ui->Make<xx::Label>();
		lbl.screenAnchor = xx::ScreenAnchor::Center;
		lbl.Init(1, { offsetX, -195 }, 0.5f, 20, xx::RGBA8{ 160, 190, 230, 255 }).SetText(text);
	};
	auto addButton = [&](float offsetX, int row, std::string_view text, auto&& onClick) {
		auto& btn = *ui->Make<xx::LabelButton>();
		btn.screenAnchor = xx::ScreenAnchor::Center;
		btn.Init(2, { offsetX, -135.f + row * 60.f }, 0.5f, 20, { 330, 50 }, text).onClicked = std::forward<decltype(onClick)>(onClick);
	};

	// Column 1: UI & Bench
	addHeader(-360, "UI Gallery & Stress Tests");
	addButton(-360, 0, "UI Basic Controls", [] { gg.SwitchScene<SceneUIBasic>(); });
	addButton(-360, 1, "UI Views (Scroll/Log/Color)", [] { gg.SwitchScene<SceneUIViews>(); });
	addButton(-360, 2, "UI Windows (Inventory)", [] { gg.SwitchScene<SceneUIWindow>(); });
	addButton(-360, 3, "UI Settings", [] { gg.SwitchScene<SceneUISettings>(); });
	addButton(-360, 4, "BMText Stress (x100)", [] { gg.SwitchScene<SceneBMTextBench>(); });
	addButton(-360, 5, "CRT: In-Game Pipeline", [] { gg.SwitchScene<SceneCRTGame>(); });

	// Column 2: Shaders (1-8)
	addHeader(0, "Shader Tests (1-8)");
	addButton(0, 0, "Shader: Quad", [] { gg.SwitchScene<SceneShaderQuad>(); });
	addButton(0, 1, "Shader: QuadSimple", [] { gg.SwitchScene<SceneShaderQuadSimple>(); });
	addButton(0, 2, "Shader: QuadGray", [] { gg.SwitchScene<SceneShaderQuadGray>(); });
	addButton(0, 3, "Shader: QuadOutline", [] { gg.SwitchScene<SceneShaderQuadOutline>(); });
	addButton(0, 4, "Shader: QuadLight", [] { gg.SwitchScene<SceneShaderQuadLight>(); });
	addButton(0, 5, "Shader: QuadTilingOffset", [] { gg.SwitchScene<SceneShaderQuadTilingOffset>(); });
	addButton(0, 6, "Shader: Line", [] { gg.SwitchScene<SceneShaderLine>(); });
	addButton(0, 7, "Shader: HPBar", [] { gg.SwitchScene<SceneShaderHPBar>(); });

	// Column 3: Shaders (9-16)
	addHeader(360, "Shader Tests (9-15)");
	addButton(360, 0, "Shader: Numbers", [] { gg.SwitchScene<SceneShaderNumbers>(); });
	addButton(360, 1, "Shader: Tiled", [] { gg.SwitchScene<SceneShaderTiled>(); });
	addButton(360, 2, "Shader: TiledEx", [] { gg.SwitchScene<SceneShaderTiledEx>(); });
	addButton(360, 3, "Shader: TexVert", [] { gg.SwitchScene<SceneShaderTexVert>(); });
	addButton(360, 4, "Shader: Spine", [] { gg.SwitchScene<SceneShaderSpine>(); });
	addButton(360, 5, "Shader: QuadSDF (Uber)", [] { gg.SwitchScene<SceneShaderQuadSDF>(); });
	addButton(360, 6, "Shader: QuadGoldenRays", [] { gg.SwitchScene<SceneShaderQuadGoldenRays>(); });

	auto& hint = *ui->Make<xx::Label>();
	hint.screenAnchor = xx::ScreenAnchor::BottomCenter;
	hint.Init(1, { 0, -40 }, 0.5f, 17).SetText("Esc Exit  |  F7 VSync  |  F8 Screenshot  |  F9 Status  |  F10 120 FPS cap  |  F11 HDR");
}
