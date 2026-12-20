#include "pch.h"
#include "game.h"
#include "scene_menu.h"
#include "scene_bmtext_bench.h"

void SceneBMTextBench::Init() {
	ui.Emplace()->InitRoot(gg.scale);

	auto& back = *ui->Make<xx::LabelButton>();
	back.screenAnchor = xx::ScreenAnchor::TopRight;
	back.Init(10, { -20, 20 }, { 1, 0 }, 20, "Back").onClicked = [] { gg.SwitchScene<SceneMenu>(); };

	constexpr xx::RGBA8 cHudBg{ 16, 18, 26, 225 };

	auto escBg = ui->Make<xx::Image>();
	escBg->screenAnchor = xx::ScreenAnchor::BottomLeft;
	auto& escHint = *ui->Make<xx::Label>();
	escHint.screenAnchor = xx::ScreenAnchor::BottomLeft;
	escHint.Init(11, { 20, -24 }, 0, 16).SetText("Esc: Back to Main Menu");
	escBg->Init(10, { 12, -20 }, 0, gg.whiteTex, { escHint.size.x + 16.f, escHint.size.y + 8.f }, false, xx::ImageRadians::Zero, cHudBg);

	auto bg = ui->Make<xx::Image>();
	bg->screenAnchor = xx::ScreenAnchor::TopLeft;
	bg->Init(10, { 12, 14 }, 0, gg.whiteTex, { 420.f, 30.f }, false, xx::ImageRadians::Zero, cHudBg);
	infoBg = bg;

	auto info = ui->Make<xx::Label>();
	info->screenAnchor = xx::ScreenAnchor::TopLeft;
	info->Init(11, { 20, 20 }, 0, 18);
	infoLabel = info;

	auto const& bmf = gg.uiDefaults.font;
	std::vector<char32_t> codepoints;
	if (bmf) {
		codepoints.reserve(256 + bmf->charMap.size());
		for (uint32_t c = 0; c < 256; ++c) {
			auto const& ch = bmf->charArray[c];
			if (ch.tex && ch.width > 0 && ch.height > 0) {
				codepoints.push_back(static_cast<char32_t>(c));
			}
		}
		for (auto const& [code, ch] : bmf->charMap) {
			if (code >= 256 && ch.tex && ch.width > 0 && ch.height > 0) {
				codepoints.push_back(static_cast<char32_t>(code));
			}
		}
		std::sort(codepoints.begin(), codepoints.end());
	}
	uniqueChars = static_cast<int32_t>(codepoints.size());

	// Pack every baked glyph cCopiesPerChar times tightly across the logical screen.
	constexpr float cFontSize = 14.f;
	constexpr float cLineStep = 14.f;
	constexpr int32_t cCharsPerLine = 92; // ~1280 / 14
	const float maxY = std::max(cLineStep, gg.size.y - cLineStep);
	const int32_t rowsPerLayer = std::max(1, static_cast<int32_t>(maxY / cLineStep));

	std::u32string all;
	all.reserve(codepoints.size() * cCopiesPerChar);
	for (auto cp : codepoints) {
		all.append(cCopiesPerChar, cp);
	}
	totalGlyphs = static_cast<int32_t>(all.size());

	lineCount = (totalGlyphs + cCharsPerLine - 1) / cCharsPerLine;
	for (int32_t li = 0; li < lineCount; ++li) {
		int32_t start = li * cCharsPerLine;
		int32_t len = std::min(cCharsPerLine, totalGlyphs - start);
		int32_t layer = li / rowsPerLayer;
		int32_t row = li % rowsPerLayer;
		float ox = static_cast<float>((layer * 5) % 14);
		float oy = static_cast<float>((layer * 3) % 14);
		xx::RGBA8 color{
			static_cast<uint8_t>(140 + (layer * 37) % 116),
			static_cast<uint8_t>(140 + (layer * 71) % 116),
			static_cast<uint8_t>(160 + (layer * 113) % 96),
			255
		};

		ui->Make<xx::Label>()->Init(1, { ox, row * cLineStep + oy }, { 0.f, 0.f }, cFontSize, color, 1.f, bmf)
			.SetText(all.data() + start, static_cast<size_t>(len), sizeof(char32_t));
	}

	info->SetText(std::format("Label: {} chars x {} = {} glyphs | {} lines",
		uniqueChars, cCopiesPerChar, totalGlyphs, lineCount));
	bg->Init(10, { 12, 14 }, 0, gg.whiteTex, { info->size.x + 16.f, info->size.y + 8.f }, false, xx::ImageRadians::Zero, cHudBg);
	bg->FillTrans();
}

void SceneBMTextBench::Update() {
	statAccum += gg.delta;
	++statFrames;
	if (statAccum >= 0.5) {
		double fps = statAccum > 0.0 ? double(statFrames) / statAccum : 0.0;
		if (auto l = infoLabel.Lock()) {
			l->SetText(std::format("Label: {} chars x {} = {} glyphs | {} lines | fps={:.1f}",
				uniqueChars, cCopiesPerChar, totalGlyphs, lineCount, fps));
			if (auto b = infoBg.Lock()) {
				b->Init(10, { 12, 14 }, 0, gg.whiteTex, { l->size.x + 16.f, l->size.y + 8.f }, false, xx::ImageRadians::Zero, xx::RGBA8{ 16, 18, 26, 225 });
				b->FillTrans();
			}
		}
		statAccum = 0.0;
		statFrames = 0;
	}
}
