#include "pch.h"
#include "game.h"
#include "scene_menu.h"
#include "scene_ui_basic.h"
#include "scene_ui_views.h"
#include "scene_ui_window.h"
#include "ui_gallery.h"
#include "xx_capture.h"
#include <windows.h>

namespace gallery {
namespace {
	constexpr Palette themes[]{
		// Canvas, panel, field, edge, divider, text, muted, accent, accent text, secondary, selection.
		{ "Orbit", L"ORBIT", L"Bahnschrift", Icon::Planet,
			0x0C101C_rgb, 0x161D2E_rgb, 0x0F1524_rgb, 0x344058_rgb, 0x29344A_rgb,
			0xF1F5FF_rgb, 0xA0AFC9_rgb, 0x5BE3D0_rgb, 0x092627_rgb, 0xB39BFF_rgb, 0x203F47_rgb, 18, 10, 1 },
		{ "Alpine", L"ALPINE", L"Georgia", Icon::Mountain,
			0xEFECE2_rgb, 0xFFFEF8_rgb, 0xF6F4EA_rgb, 0xC7CBB9_rgb, 0xDEDFD2_rgb,
			0x193E38_rgb, 0x576B61_rgb, 0x126B57_rgb, 0xFFFFFF_rgb, 0xBB5528_rgb, 0xDFEFE2_rgb, 8, 5, 1 },
		{ "Arcade", L"ARCADE", L"Consolas", Icon::Alien,
			0x170F29_rgb, 0x2B1B46_rgb, 0x1F1435_rgb, 0x60457F_rgb, 0x48315F_rgb,
			0xFFF2E4_rgb, 0xCEB4E8_rgb, 0xFFCF55_rgb, 0x2A123C_rgb, 0xFF81BC_rgb, 0x50355A_rgb, 0, 0, 2 }
	};

	xx::Frame Resource(wchar_t const* name) {
		auto res = FindResourceW(nullptr, name, MAKEINTRESOURCEW(10));
		if (!res) throw std::runtime_error("Missing hello UI resource");
		auto bytes = LockResource(LoadResource(nullptr, res));
		auto tex = gg.LoadTextureFromData(bytes, SizeofResource(nullptr, res));
		tex->SetParm(xx::TextureFilter::Linear);
		return tex;
	}

	Font LatinFont(wchar_t const* face) {
		std::u32string chars;
		for (char32_t c = 32; c <= 126; ++c) chars += c;
		auto font = xx::MakeShared<xx::BMFont>();
		font->FillSystemFont(64, std::u32string_view(chars), face);
		return font->texs.Empty() ? gg.uiDefaults.font : font;
	}

	struct PageInfo {
		std::string_view tab, title, file;
		Icon icon;
		void (*open)();
	};
	constexpr PageInfo pages[]{
		{ "Controls", "Basic controls", "basic", Icon::Sliders, [] { gg.SwitchScene<SceneUIBasic>(); } },
		{ "Views", "Data views", "views", Icon::Grid, [] { gg.SwitchScene<SceneUIViews>(); } },
		{ "Windows", "Floating windows", "window", Icon::Windows, [] { gg.SwitchScene<SceneUIWindow>(); } }
	};
}

void Box::TransUpdate() {
	worldRadius = radius * worldScale.x;
	worldStroke = stroke * worldScale.x;
}

void Box::Draw() {
	gg.Quad().DrawRoundRect(worldMinXY, worldSize, worldRadius, fill, worldStroke, edge, 0);
}

Box& Rect(Node& parent, XY origin, XY size, Color fill, float radius, float stroke, Color edge) {
	auto& b = *parent.Make<Box>();
	b.fill = fill;
	b.radius = radius;
	b.stroke = stroke;
	b.edge = edge;
	return b.InitDerived<Box>(parent.z + 1, origin, 0, 1, size);
}

xx::Label& Text(Node& parent, XY pos, float size, std::string_view text, Color color, XY anchor, Font const& font) {
	return parent.Make<xx::Label>()->Init(parent.z + 3, pos, anchor, size, color, 1, font).SetText(text);
}

xx::Image& Image(Node& parent, XY pos, XY size, xx::Frame frame, Color tint) {
	return parent.Make<xx::Image>()->Init(parent.z + 2, pos, 0, std::move(frame), size, false, xx::ImageRadians::Zero, tint);
}

xx::Frame Gallery::Symbol(Icon icon) const {
	int id = int(icon);
	return { icons.tex, id % 8 * 64, id / 8 * 64, 64, 64 };
}

xx::Image& Gallery::Glyph(Node& parent, XY center, float size, Icon icon, Color color) {
	return Image(parent, center - size * .5f, size, Symbol(icon), color);
}

Box& Gallery::Panel(XY pos, XY size) {
	auto offset = p.panelRadius ? XY{ 0, 4 } : XY{ 5, 5 };
	Rect(*ui, pos + offset, size, theme == Alpine ? 0xDEDCD0_rgb : 0x090719_rgb, p.panelRadius);
	auto& panel = Rect(*ui, pos, size, p.panel, p.panelRadius, p.stroke, p.divider);
	panel.z += 1;
	return panel;
}

void Gallery::Section(Node& parent, XY pos, Icon icon, std::string_view name) {
	Glyph(parent, pos + XY{ 11, 0 }, 23, icon, p.accent);
	Text(parent, pos + XY{ 33, 0 }, 20, name, p.ink, { 0, .5f }, heading);
}

xx::LabelButton& Gallery::Button(Node& parent, XY origin, XY size, std::string_view caption,
	xx::LabelButtonDefaults const& style, float fontSize) {
	return parent.Make<xx::LabelButton>()->Init(parent.z + 4, origin, 0, fontSize, size, caption, style);
}

xx::Slider& Gallery::Slider(Node& parent, XY origin, float width, double value, Color color) {
	// Separate 6px track and 36px hit target. Stage thumb travel before the first layout.
	Rect(parent, origin + XY{ 0, 15 }, { width, 6 }, p.edge, p.radius ? 3.f : 0.f);
	auto& s = parent.Make<xx::Slider>()->BeginInit(parent.z + 4, origin, 0, { width, 36 }, value);
	s.SetDefaults(skin.slider);
	s.RefFill().color = color;
	s.RefFill().size.y = 6;
	s.RefThumb().color = color;
	s.RefThumb().size = theme == Arcade ? XY{ 14, 24 } : XY{ 20, 20 };
	s.insetLeft = s.insetRight = 10;
	s.callbackWhenBlockMoving = true;
	return s.Commit();
}

void Gallery::MakeSkin() {
	// Keep all overrides local. The engine defaults also serve the menu, console and shader demos.
	skin = gg.uiDefaults;
	auto field = xx::MakeRoundedS9(32, p.radius, p.stroke, p.field, p.edge);
	auto panel = xx::MakeRoundedS9(48, p.panelRadius, p.stroke, p.panel, p.edge);
	auto track = xx::MakeRoundedS9(10, p.radius ? 3.f : 0.f, 0, xx::RGBA8_White, {});
	auto thumb = xx::MakeRoundedS9(24, theme == Orbit ? 10.f : p.radius, 0, xx::RGBA8_White, {});
	skin.FillSettings<1.f, 1.14f, .55f>(gg.uiDefaults.font, p.ink, field, { 8, 14, 8, 14 },
		panel, track, thumb, {}, Symbol(Icon::Check), Symbol(Icon::Chevron), Symbol(Icon::Dot),
		p.accent, 1.f, p.edge, p.accent);
	skin.textInput.placeholderColor = p.muted;
	skin.textInput.caretColor = p.accent;
	skin.textInput.selectionColor = xx::Premultiply(p.accent, .34f);
	skin.slider.background = {};
	skin.dropDownList.paddings = skin.dropDownListItem.paddings = { 10, 14, 10, 14 };
	skin.dropDownListItem.hoverBackgroundBrightness = theme == Alpine ? -.09f : .1f;
	skin.colorPicker.paddings = {};
	skin.colorPicker.background = {};
	skin.colorPicker.borderColor = p.edge;
	skin.colorPicker.font = mono;
	auto& view = skin.scrollView;
	view.background = {};
	view.backgroundPaddings = {};
	view.scrollBarWidth = view.scrollBarHeight = 7;
	view.scrollBarTrack = view.scrollBarThumb = track;
	view.scrollBarTrack.color = p.field;
	view.scrollBarThumb.color = p.muted;
	view.scrollBarColorMult = 1;
	auto& window = skin.window;
	window.font = heading;
	window.titleHeight = 52;
	window.fontSize = 20;
	window.titlePaddings = { 6, 10, 6, 24 };
	window.buttonWidth = 40;
	window.buttonHoverColor = p.highlight;
	auto& bar = skin.taskBar;
	bar.backgroundColor = theme == Alpine ? p.ink : p.panel;
	bar.borderColor = p.divider;
	bar.accentColor = theme == Alpine ? 0xFFE2A3_rgb : p.accent;
	bar.inactiveIndicatorColor = theme == Alpine ? p.highlight : p.muted;
	bar.iconColor = p.ink;
	bar.hoverColor = bar.activeColor = theme == Alpine ? p.accent : p.highlight;
	bar.padding = 18;
	bar.height = 56;

	secondary = skin.labelButton;
	secondary.font = theme == Arcade ? mono : gg.uiDefaults.font;
	secondary.background = xx::MakeRoundedS9(32, p.radius, p.stroke, p.highlight, p.accent);
	secondary.textColor = p.accent;
	primary = secondary;
	primary.background = xx::MakeRoundedS9(32, p.radius, 0, p.accent, {});
	primary.textColor = p.onAccent;
	quiet = secondary;
	quiet.background = {};
	quiet.textColor = p.muted;
	if (theme == Alpine) {
		// A white surface needs a darker hover treatment.
		auto hover = [](auto& control, xx::UIState state) {
			control.SetColorMult(state == xx::UIState::Highlight ? .88f : 1.f);
		};
		primary.onStateChanged = secondary.onStateChanged = quiet.onStateChanged = hover;
		skin.labelButton.onStateChanged = hover;
		skin.textInput.onStateChanged = hover;
		skin.dropDownList.onStateChanged = hover;
		skin.dropDownListItem.onStateChanged = hover;
	}
}

void Gallery::Center() {
	ui->Resize((gg.size - gg.designSize) * (.5f * gg.scale), gg.scale);
}

void Gallery::OnResize(bool) {
	auto& canvas = ui->At<xx::Image>(0);
	canvas.position = (gg.designSize - gg.size) * .5f;
	canvas.size = gg.size;
	Center();
}

void Gallery::Init() {
	theme = gg.uiTheme;
	p = themes[theme];
	if (!icons) icons = Resource(L"ICONS");
	if (!mono) mono = LatinFont(themes[Arcade].face);
	heading = theme == Arcade ? mono : LatinFont(p.face);
	art = Resource(p.art);
	MakeSkin();
	ui.Emplace()->InitRoot();
	Center();
	auto& canvas = Image(*ui, (gg.designSize - gg.size) * .5f, gg.size, gg.whiteTex, p.canvas);
	canvas.z = -1;
	Build();
}

void Gallery::Update() {
	if (theme == gg.uiTheme) return;
	// Rebuild outside the input callback, retaining the scene's sample data.
	gg.SetUIKeyboardHandler({});
	gg.uiHandler.Reset();
	ui.Reset();
	Init();
}

void CaptureNext() {
	constexpr int themeCount = int(std::size(themes));
	int page = gg.uiCaptureIndex / themeCount;
	if (page >= std::size(pages)) return;
	if (!gg.scene) {
		pages[page].open();
		return;
	}
	gg.scene->Update();
	auto path = gg.uiCaptureDir / std::format("{}-{}.png", pages[page].file, themes[gg.uiTheme].name);
	// The delayed call runs after ShaderEnd and before Present. Never publish to the clipboard.
	gg.delayUpdates.Emplace([path] {
		gg.uiCaptureFailed = xx::CaptureBackbuffer(true, path, true, false).savedFile.empty();
		if (++gg.uiCaptureIndex == std::size(pages) * themeCount || gg.uiCaptureFailed) gg.running = false;
		gg.uiTheme = gg.uiCaptureIndex % themeCount;
	});
	if (gg.uiTheme + 1 == themeCount && page + 1 < std::size(pages)) {
		pages[page + 1].open();
	}
}

void Gallery::Header(Page page) {
	auto& current = pages[int(page)];
	Glyph(*ui, { 74, 44 }, 35, Icon::Layers, p.accent);
	Text(*ui, { 104, 45 }, 26, "UI Gallery", p.ink, { 0, .5f }, heading);
	Rect(*ui, { 56, 86 }, { 1168, 1 }, p.divider);
	for (int i = 0; i < std::size(pages); ++i) {
		auto active = int(page) == i;
		float x = 411.f + i * 152;
		auto cfg = quiet;
		if (active) cfg.textColor = p.accent;
		auto& tab = Button(*ui, { x, 18 }, { 144, 52 }, pages[i].tab, cfg, 18);
		// LabelButton recenters its label on every layout. Offset using the label's anchor.
		tab.RefText().anchor.x -= 15 / tab.RefText().size.x;
		tab.RefText().FillTrans();
		Glyph(tab, { 27, 26 }, 21, pages[i].icon, cfg.textColor);
		if (active) Rect(*ui, { x + 9, 84 }, { 126, 3 }, p.accent);
		else tab.onClicked = pages[i].open;
	}
	auto& back = Button(*ui, { 1070, 20 }, { 154, 48 }, "Main menu", quiet);
	Glyph(back, { 12, 24 }, 21, Icon::Back, p.muted);
	back.onClicked = [] { gg.SwitchScene<SceneMenu>(); };

	Text(*ui, { 56, 144 }, 39, current.title, p.ink, { 0, .5f }, heading);
	Text(*ui, { 769, 144 }, 16, "Theme", p.muted);
	for (int i = 0; i < std::size(themes); ++i) {
		auto cfg = i == theme ? secondary : skin.labelButton;
		auto& b = Button(*ui, { 842.f + i * 130, 122 }, { 122, 44 }, themes[i].name, cfg);
		b.RefText().anchor.x -= 13 / b.RefText().size.x;
		b.RefText().FillTrans();
		Glyph(b, { 23, 22 }, 22, themes[i].icon, cfg.textColor);
		b.onClicked = [i] { gg.uiTheme = i; };
	}

	auto y = page == Page::Windows ? 709.f : 759.f;
	Glyph(*ui, { 67, y }, 21, Icon::Code, p.muted);
	Text(*ui, { 89, y }, 16, std::format("scene_ui_{}.cpp", current.file), p.muted, { 0, .5f }, mono);
	auto& reset = Button(*ui, { 1096, y - 20 }, { 128, 40 }, "Reset", quiet);
	Glyph(reset, { 20, 20 }, 19, Icon::Reset, p.muted);
	reset.onClicked = current.open;
}

}
