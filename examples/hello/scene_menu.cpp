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
	auto addButton = [&](float offsetX, float offsetY, std::string_view text, auto&& onClick) {
		auto& btn = *ui->Make<xx::LabelButton>();
		btn.screenAnchor = xx::ScreenAnchor::Center;
		btn.Init(2, { offsetX, offsetY }, 0.5f, 20, { 330, 50 }, text).onClicked = std::forward<decltype(onClick)>(onClick);
	};

	// Column 1: UI & Bench
	addHeader(-360, "UI Gallery & Stress Tests");
	addButton(-360, -135, "UI Basic Controls", [] { gg.SwitchScene<SceneUIBasic>(); });
	addButton(-360, -69, "UI Views (Scroll/Log/Color)", [] { gg.SwitchScene<SceneUIViews>(); });
	addButton(-360, -3, "UI Windows (Inventory)", [] { gg.SwitchScene<SceneUIWindow>(); });
	addButton(-360, 63, "UI Settings", [] { gg.SwitchScene<SceneUISettings>(); });
	addButton(-360, 129, "BMText Stress (x100)", [] { gg.SwitchScene<SceneBMTextBench>(); });

	// Column 2: Shaders (1-7)
	addHeader(0, "Shader Tests (1-7)");
	addButton(0, -135, "Shader: Quad", [] { gg.SwitchScene<SceneShaderQuad>(); });
	addButton(0, -69, "Shader: QuadSimple", [] { gg.SwitchScene<SceneShaderQuadSimple>(); });
	addButton(0, -3, "Shader: QuadGray", [] { gg.SwitchScene<SceneShaderQuadGray>(); });
	addButton(0, 63, "Shader: QuadOutline", [] { gg.SwitchScene<SceneShaderQuadOutline>(); });
	addButton(0, 129, "Shader: QuadLight", [] { gg.SwitchScene<SceneShaderQuadLight>(); });
	addButton(0, 195, "Shader: QuadTilingOffset", [] { gg.SwitchScene<SceneShaderQuadTilingOffset>(); });
	addButton(0, 261, "Shader: Line", [] { gg.SwitchScene<SceneShaderLine>(); });

	// Column 3: Shaders (8-14)
	addHeader(360, "Shader Tests (8-14)");
	addButton(360, -135, "Shader: HPBar", [] { gg.SwitchScene<SceneShaderHPBar>(); });
	addButton(360, -69, "Shader: Numbers", [] { gg.SwitchScene<SceneShaderNumbers>(); });
	addButton(360, -3, "Shader: Tiled", [] { gg.SwitchScene<SceneShaderTiled>(); });
	addButton(360, 63, "Shader: TexVert", [] { gg.SwitchScene<SceneShaderTexVert>(); });
	addButton(360, 129, "Shader: Spine", [] { gg.SwitchScene<SceneShaderSpine>(); });
	addButton(360, 195, "Shader: QuadSDF (Uber)", [] { gg.SwitchScene<SceneShaderQuadSDF>(); });
	addButton(360, 261, "Shader: QuadGoldenRays", [] { gg.SwitchScene<SceneShaderQuadGoldenRays>(); });

	auto& hint = *ui->Make<xx::Label>();
	hint.screenAnchor = xx::ScreenAnchor::BottomCenter;
	hint.Init(1, { 0, -40 }, 0.5f, 17).SetText("Esc Exit  |  F7 VSync  |  F8 Screenshot  |  F9 Status  |  F10 120 FPS cap  |  F11 HDR");
}
