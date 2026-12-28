#include "pch.h"
#include "scene_ui_settings.h"
#include "game.h"
#include "xx_ui_background.h"
#include <numbers>

using namespace gallery;

namespace {
	// A UI sample only. Apply keeps a snapshot across scene changes for this run.
	SceneUISettings::Options applied;
	constexpr std::string_view modes[]{ "Windowed", "Borderless", "Fullscreen" };
	constexpr std::string_view resolutions[]{
		"1280 x 720", "1366 x 768", "1600 x 900", "1920 x 1080", "2560 x 1440", "3840 x 2160"
	};
	constexpr std::string_view limits[]{ "30", "60", "120", "144", "Unlimited" };
	constexpr std::string_view renderers[]{ "Auto", "DirectX 12", "Vulkan" };
	constexpr std::string_view filters[]{ "Off", "Soft", "Strong" };
	constexpr std::string_view presets[]{ "Default", "Southpaw" };
	constexpr XY previewPos{ 22, 56 };
	constexpr int width = 376, height = 144;

	// Two full-size masks keep the number of draw commands independent of the dot count.
	xx::Frame MakePatterns() {
		std::vector<Color> pixels(width * height * 2);
		for (int y = 0; y < height; ++y) {
			for (int x = 0; x < width; ++x) {
				if (y % 3 == 0) pixels[y * width + x] = xx::RGBA8_Black;
				if (y % 4 < 2 && (x + y / 4 % 2 * 2) % 4 < 2)
					pixels[(height + y) * width + x] = 0x00000070_rgba;
			}
		}
		auto texture = xx::MakeShared<xx::Texture>(xx::LoadTexture(pixels.data(), width, height * 2, xx::TextureFormat::RGBA8));
		texture->SetParm(xx::TextureFilter::Nearest);
		return texture;
	}
}

SceneUISettings::SceneUISettings() : options(applied) {}

void SceneUISettings::Changed() {
	if (justApplied) {
		justApplied = false;
		apply->SetTextFTR("Apply");
	}
	RefreshPreview();
}

void SceneUISettings::Toggle(Node& group, float y, std::string_view label, bool& value) {
	auto& control = group.Make<xx::CheckBox>()->BeginInit(group.z + 4, { 18, y - 18 }, 0,
		{ group.size.x - 36, 36 }, value);
	control.SetDefaults(skin.checkBox);
	auto radius = p.radius ? 11.f : 0.f;
	float x = control.size.x - 50;
	auto& track = Rect(control, { x, 7 }, { 46, 22 }, p.edge, radius);
	auto& thumb = Rect(track, { 3, 3 }, 16, p.ink, radius ? 8.f : 0.f);
	auto& mark = control.RefCheckMark();
	mark.z = control.z + 3;
	mark.position = { x + 5, 11 };
	mark.size = 14;
	mark.color = p.onAccent;
	Text(control, { 4, 18 }, 17, label, p.ink);
	auto paint = [this, &track, &thumb](bool on) {
		track.fill = on ? p.accent : p.edge;
		thumb.fill = on ? p.onAccent : p.panel;
		thumb.position.x = on ? 27.f : 3.f;
		thumb.FillTrans();
	};
	paint(value);
	control.onValueChanged = [this, &value, paint](bool on) {
		value = on;
		paint(on);
		Changed();
	};
	control.Commit();
}

void SceneUISettings::Level(Node& group, float y, std::string_view label, double& value, double* unmuted) {
	float start = unmuted ? 141.f : 150.f;
	Text(group, { 22, y }, 17, label, p.ink);
	auto& number = Text(group, { group.size.x - 22, y }, 16, std::format("{:.0f}%", value * 100),
		p.accent, { 1, .5f }, mono);
	auto& slider = Slider(group, { start, y - 18 }, group.size.x - start - 78, value, p.accent);
	xx::Image* speaker{};
	if (unmuted) {
		auto& toggle = group.Make<xx::Button>()->BeginInit(group.z + 4, { start - 40, y - 18 }, 0, 36);
		speaker = &Glyph(toggle, 18, 21, value > 0 ? Icon::Sound : Icon::Muted, value > 0 ? p.accent : p.muted);
		toggle.onClicked = [&value, unmuted, &slider] {
			slider.SetValueEx(value > 0 ? 0 : *unmuted);
		};
		toggle.Commit();
	}
	slider.onChanged = [this, &value, &number, speaker, unmuted](double v) {
		auto next = std::round(v * 100) / 100;
		if (value == next) return;
		bool wasMuted = value == 0;
		value = next;
		number.SetText(std::format("{:.0f}%", value * 100));
		if (unmuted) {
			if (value > 0) *unmuted = value;
			if (wasMuted != (value == 0)) {
				speaker->color = value > 0 ? p.accent : p.muted;
				speaker->SetFrame(Symbol(value > 0 ? Icon::Sound : Icon::Muted));
			}
		}
		Changed();
	};
}

void SceneUISettings::Choice(Node& group, float y, std::string_view label, int& value,
	std::span<std::string_view const> choices) {
	Text(group, { 22, y }, 17, label, p.ink);
	float w = group.size.x < 400 ? 166.f : 202.f;
	auto& field = Rect(group, { group.size.x - 22 - w, y - 18 }, { w, 36 }, p.field, std::min(8.f, p.radius), 1, p.edge);
	auto& name = Text(field, { w / 2, 14 }, 16, choices[value], p.ink, .5f);
	int count = int(choices.size());
	auto pos = [count, w](int i) { return XY{ w / 2 - 3 + (i - (count - 1) * .5f) * 10, 27 }; };
	for (int i = 0; i < count; ++i) Rect(field, pos(i), { 6, 3 }, p.edge, p.radius ? 1.5f : 0.f);
	auto& marker = Rect(field, pos(value), { 6, 3 }, p.accent, p.radius ? 1.5f : 0.f);
	marker.z += 1;
	for (int dir : { -1, 1 }) {
		auto& button = field.Make<xx::Button>()->BeginInit(field.z + 4, { dir < 0 ? 0.f : w - 36, 0 }, 0, 36);
		auto& arrow = Glyph(button, 18, 18, Icon::Chevron, p.accent);
		arrow.radians = dir * -std::numbers::pi_v<float> * .5f;
		button.onStateChanged = [](xx::Button& b, xx::UIState s) {
			b.At<xx::Image>(0).colorMult = s == xx::UIState::Highlight ? 1.4f : 1.f;
		};
		button.onClicked = [this, &value, &name, &marker, choices, count, dir, pos] {
			value = (value + dir + count) % count;
			name.SetText(choices[value]);
			marker.position = pos(value);
			marker.FillTrans();
			Changed();
		};
		button.Commit();
	}
}

void SceneUISettings::MakePreview(Node& group) {
	if (!patterns) patterns = MakePatterns();
	auto& screen = group.Make<xx::Button>()->BeginInit(group.z + 4, previewPos, 0, { width, height });
	preview = xx::WeakFromThis(&screen);
	auto crop = art;
	crop.uvRect.y = theme == Tide ? 12 : theme == Loot ? 92 : 76;
	crop.uvRect.h = 336;
	picture = xx::WeakFromThis(&Image(screen, {}, screen.size, crop));
	auto overlay = [&](int row) {
		auto& mask = Image(screen, {}, screen.size, { patterns.tex, 0, row * height, width, height });
		mask.z = screen.z + 3 + row;
		return xx::WeakFromThis(&mask);
	};
	scanlines = overlay(0);
	dots = overlay(1);
	auto& frame = Rect(screen, {}, screen.size, {}, 12, 9, 0x171726_rgb);
	frame.z = screen.z + 5;
	bezel = xx::WeakFromThis(&frame);
	auto tag = [&](XY pos, float w) {
		auto& box = Rect(screen, pos, { w, 26 }, 0x07101FDE_rgba, std::min(6.f, p.radius));
		box.z = screen.z + 6;
		return xx::WeakFromThis(&box);
	};
	counter = tag({ 13, 13 }, 80);
	fps = xx::WeakFromThis(&Text(*counter, { 40, 13 }, 15, "", 0xA4FFA3_rgb, .5f, mono));
	hint = tag({ 257, 105 }, 106);
	Glyph(*hint, { 16, 13 }, 16, Icon::Pointer, xx::RGBA8_White);
	Text(*hint, { 31, 13 }, 15, "Test hit", xx::RGBA8_White, { 0, .5f }, mono);
	damage = tag({ 156, 60 }, 64);
	Text(*damage, { 32, 13 }, 20, "-128", 0xFFE588_rgb, .5f, heading);
	damage->visible = false;
	hitEnd = 0;
	screen.onClicked = [this] { hitEnd = gg.time + .45; };
	screen.Commit();
	RefreshPreview();
}

void SceneUISettings::RefreshPreview() {
	picture->colorMult = float(.35 + 1.3 * options.brightness);
	scanlines->visible = options.crt != 0;
	scanlines->color = xx::Premultiply(xx::RGBA8_White, options.crt == 1 ? .25f : .58f);
	scanlines->FillTrans();
	dots->visible = options.halftone;
	bezel->visible = options.bezel;
	counter->visible = options.showFPS;
	hint->visible = options.hints;
	// The counter illustrates the selected cap. It never changes the engine frame rate.
	auto limit = limits[options.frameLimit];
	fps->SetText(limit == "Unlimited" ? "MAX FPS" : std::format("{} FPS", limit));
}

void SceneUISettings::Build() {
	Header(Page::Settings);
	auto group = [&](float x, float y, float w, float h, Icon icon, std::string_view title) -> Box& {
		auto& panel = Panel({ x, y }, { w, h });
		Section(panel, { 22, 32 }, icon, title);
		if (icon != Icon::Monitor) Rect(panel, { 22, 59 }, { w - 44, 1 }, p.divider);
		return panel;
	};

	auto& audio = group(56, 194, 354, 298, Icon::Headphones, "Audio");
	Level(audio, 92, "Master", options.master.level, &options.master.unmuted);
	Level(audio, 144, "Music", options.music.level, &options.music.unmuted);
	Level(audio, 196, "Effects", options.effects.level, &options.effects.unmuted);
	Rect(audio, { 22, 227 }, { 310, 1 }, p.divider);
	Toggle(audio, 258, "Mute in background", options.muteInBackground);

	auto& access = group(56, 512, 354, 202, Icon::Accessibility, "Accessibility");
	Level(access, 88, "Screen shake", options.shake);
	Toggle(access, 130, "Damage numbers", options.damage);
	Toggle(access, 170, "Pause on focus loss", options.pauseOnBlur);

	auto& display = group(430, 194, 420, 520, Icon::Monitor, "Display");
	Glyph(display, { 328, 32 }, 8, Icon::Dot, p.second);
	Text(display, { 398, 32 }, 15, "PREVIEW", p.muted, { 1, .5f }, mono);
	MakePreview(display);
	Level(display, 228, "Brightness", options.brightness);
	Choice(display, 272, "Display mode", options.mode, modes);
	Choice(display, 316, "Resolution", options.resolution, resolutions);
	Choice(display, 360, "Frame limit", options.frameLimit, limits);
	Choice(display, 404, "Renderer", options.renderer, renderers);
	Toggle(display, 448, "Vertical sync", options.vsync);
	Toggle(display, 488, "Show FPS", options.showFPS);

	auto& input = group(870, 194, 354, 298, Icon::Gamepad, "Controls");
	auto open = [&](float y, std::string_view label, Icon icon, Dialog which) {
		auto cfg = skin.labelButton;
		cfg.textColor = p.ink;
		auto& button = Button(input, { 22, y }, { 310, 40 }, label, cfg, 16);
		button.RefText().anchor.x = (155 - 44) / button.RefText().size.x;
		button.RefText().FillTrans();
		Glyph(button, { 22, 20 }, 20, icon, p.accent);
		auto& arrow = Glyph(button, { 288, 20 }, 17, Icon::Chevron, p.muted);
		arrow.radians = -std::numbers::pi_v<float> * .5f;
		arrow.FillTrans();
		button.onClicked = [this, which] { Show(which); };
	};
	open(74, "Keyboard guide", Icon::Keyboard, Dialog::Keys);
	open(122, "Gamepad setup", Icon::Gamepad, Dialog::Gamepad);
	Toggle(input, 190, "Auto-fire secondary", options.secondaryFire);
	Toggle(input, 229, "Auto frenzy", options.autoFrenzy);
	Toggle(input, 268, "Show input hints", options.hints);

	auto& retro = group(870, 512, 354, 202, Icon::TV, "Retro effects");
	Choice(retro, 88, "CRT filter", options.crt, filters);
	Toggle(retro, 130, "Monitor bezel", options.bezel);
	Toggle(retro, 170, "Halftone dots", options.halftone);

	Button(*ui, { 490, 737 }, { 180, 44 }, "Clear progress", quiet).onClicked = [this] { Show(Dialog::Clear); };
	Button(*ui, { 676, 737 }, { 126, 44 }, "Credits", quiet).onClicked = [this] { Show(Dialog::Credits); };
	Button(*ui, { 824, 737 }, { 182, 44 }, "Defaults", secondary).onClicked = [this] { defaultsPending = true; };
	auto& save = Button(*ui, { 1022, 737 }, { 202, 44 }, justApplied ? "Applied" : "Apply", primary);
	apply = xx::WeakFromThis(&save);
	save.onClicked = [this] {
		applied = options;
		justApplied = true;
		apply->SetTextFTR("Applied");
	};
}

void SceneUISettings::Show(Dialog which) {
	if (dialog) return;
	auto& root = ui->Make<Node>()->Init(100, {}, 0, 1, gg.designSize);
	dialog = xx::WeakFromThis(&root);
	shade = xx::WeakFromThis(&Rect(root, (gg.designSize - gg.size) * .5f, gg.size, 0x050912B8_rgba));
	shade->z = root.z;
	bool large = which == Dialog::Keys || which == Dialog::Gamepad;
	XY size{ 520, large ? 366.f : 250.f };
	auto& panel = Panel(root, (gg.designSize - size) * .5f, size);
	auto& background = root.Make<xx::Background>()->Init(root.z + 1, xx::WeakFromThis<Node>(&panel));
	background.onOutsideClicked = [this] { Dismiss(); };
	Rect(panel, { 26, 70 }, { 468, 1 }, p.divider);
	if (which == Dialog::Keys) {
		Section(panel, { 26, 36 }, Icon::Keyboard, "Keyboard guide");
		constexpr std::string_view actions[]{ "Move", "Attack", "Dodge", "Interact", "Backpack" };
		constexpr std::string_view keys[]{ "W A S D", "Left click", "Space", "E", "Tab" };
		for (int i = 0; i < std::size(actions); ++i) {
			auto y = 98.f + i * 41;
			Text(panel, { 30, y }, 17, actions[i], p.ink);
			auto& key = Rect(panel, { 358, y - 16 }, { 132, 32 }, p.field, std::min(6.f, p.radius), 1, p.edge);
			Text(key, { 66, 16 }, 16, keys[i], p.accent, .5f, mono);
		}
	} else if (which == Dialog::Gamepad) {
		Section(panel, { 26, 36 }, Icon::Gamepad, "Gamepad setup");
		Choice(panel, 112, "Stick layout", options.layout, presets);
		Level(panel, 172, "Dead zone", options.deadZone);
		Toggle(panel, 232, "Vibration", options.vibration);
	} else if (which == Dialog::Clear) {
		Section(panel, { 26, 36 }, Icon::Reset, "Clear progress");
		Text(panel, { 26, 105 }, 18, "This gallery uses sample data.", p.ink);
		Text(panel, { 26, 138 }, 16, "There is no saved game to clear.", p.muted);
	} else {
		Section(panel, { 26, 36 }, Icon::Layers, "Credits");
		Text(panel, { 26, 105 }, 18, "xx12   /   hello   /   UI Gallery", p.ink);
		Text(panel, { 26, 138 }, 16, "Settings layout inspired by xx11 / joypad", p.muted);
	}
	Button(panel, { 338, size.y - 68 }, { 156, 44 }, "Done", primary).onClicked = [this] { Dismiss(); };
	gg.PushUIModal(dialog);
}

bool SceneUISettings::Dismiss() {
	auto root = dialog.Lock();
	if (!root) return false;
	gg.RemoveUIModal(root.pointer);
	root->SwapRemove();
	dialog.Reset();
	return true;
}

void SceneUISettings::OnResize(bool modeChanged) {
	if (shade) {
		shade->position = (gg.designSize - gg.size) * .5f;
		shade->size = gg.size;
	}
	Gallery::OnResize(modeChanged);
}

void SceneUISettings::Update() {
	if (defaultsPending) {
		defaultsPending = justApplied = false;
		options = {};
		Rebuild();
	} else Gallery::Update();
	if (!hitEnd) return;
	float left = std::max(0.f, float((hitEnd - gg.time) / .45));
	float amount = float(options.shake) * left * 6;
	preview->position = previewPos + XY{ std::sin(left * 43), std::sin(left * 67) } * amount;
	damage->visible = options.damage && left > 0;
	damage->position.y = 22 + 42 * left;
	preview->FillTransRecursive();
	if (!left) hitEnd = 0;
}
