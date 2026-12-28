#include "pch.h"
#include "scene_ui_basic.h"

using namespace gallery;

void SceneUIBasic::Build() {
	Header(Page::Basic);
	auto& controls = Panel({ 56, 198 }, { 704, 518 });
	for (float y : { 128.f, 251.f, 390.f }) Rect(controls, { 30, y }, { 644, 1 }, p.divider);

	// Wire ordinary controls to a live player card. Keep dynamic text in the engine's CJK font.
	auto& card = Panel({ 784, 198 }, { 440, 518 });
	auto inset = theme == Tide ? 2.f : 0.f;
	Image(card, inset, { 440 - 2 * inset, 248 - inset }, art);
	auto& tag = Rect(card, { 20, theme == Tide ? 200.f : 18.f }, { 134, 30 },
		p.light ? p.ink : p.canvas, std::min(p.radius, 15.f));
	tag.z = card.z + 3;
	Glyph(tag, { 16, 15 }, 10, Icon::Dot, p.light ? p.edge : p.accent);
	Text(tag, { 30, 15 }, 15, "LIVE PREVIEW", xx::RGBA8_White, { 0, .5f }, mono);
	auto& displayName = Text(card, { 28, 293 }, 30, "", p.ink);
	auto updateName = [this, &displayName](std::string const& value) {
		name = value;
		auto text = name.empty() ? std::u32string(U"Nova") : xx::StringU8ToU32(name);
		auto count = xx::Label::Calc(30, 238, text).len;
		if (count < text.size()) {
			text.resize(xx::Label::Calc(30, 210, text).len);
			text += U"...";
		}
		displayName.SetText(text);
	};
	updateName(name);
	auto& score = Text(card, { 411, 293 }, 31, std::to_string(points), p.accent, { 1, .5f }, heading);
	Text(card, { 411, 331 }, 16, "Points", p.muted, { 1, .5f });
	auto& emblem = Glyph(card, { 39, 331 }, 24, Icon::Badge, p.second);
	auto& roleName = Text(card, { 59, 331 }, 17, "", p.muted);
	auto toggle = [this, &emblem, &roleName](bool checked) {
		badge = checked;
		emblem.visible = checked;
		roleName.position.x = checked ? 59.f : 28.f;
		roleName.FillTrans();
	};
	toggle(badge);
	Rect(card, { 28, 365 }, { 384, 1 }, p.divider);

	Section(controls, { 30, 36 }, Icon::Pointer, "LabelButton");
	auto add = [this, &score](int delta) {
		points += delta;
		score.SetText(std::to_string(points));
	};
	Button(controls, { 30, 60 }, { 204, 44 }, "+1 point", primary).onClicked = [add] { add(1); };
	Button(controls, { 250, 60 }, { 204, 44 }, "+10 points", secondary).onClicked = [add] { add(10); };
	auto disabled = skin.labelButton;
	disabled.textColor = p.muted;
	disabled.onStateChanged = nullptr;
	auto& off = Button(controls, { 470, 60 }, { 204, 44 }, "Disabled", disabled);
	off.enabled = false;
	off.FillTransRecursive();

	Section(controls, { 30, 162 }, Icon::Text, "TextInput");
	auto& input = controls.Make<xx::TextInput>()->Init(8, { 30, 185 }, 0, { 314, 44 }, 17, skin.textInput);
	input.SetText(name).SetPlaceholder("Enter a display name");
	input.onChanged = updateName;
	auto& id = controls.Make<xx::TextInput>()->Init(8, { 360, 185 }, 0, { 314, 44 }, 17, skin.textInput);
	id.readOnly = true;
	id.SetColor(p.muted).SetText("ID  0042    /    Read only");

	Section(controls, { 30, 285 }, Icon::Sliders, "Slider");
	auto meter = [&](float x, float y, std::string_view title, double& value, Color color) {
		Text(controls, { x, 321 }, 16, title, p.muted);
		auto& number = Text(controls, { x + 314, 321 }, 17, "", color, { 1, .5f }, mono);
		Text(card, { 28, y }, 17, title, p.ink);
		auto& track = Rect(card, { 115, y - 5 }, { 296, 10 }, p.edge, p.radius ? 5.f : 0.f);
		auto& fill = Rect(track, {}, track.size, color, track.radius);
		if (theme == Forge) {
			constexpr int segments = 20;
			for (int i = 1; i < segments; ++i) {
				Rect(track, { track.size.x * i / segments - 1, 0 }, { 2, track.size.y }, p.panel).z = fill.z + 1;
			}
		}
		auto& slider = Slider(controls, { x, 338 }, 314, value, color);
		slider.onChanged = [&value, &number, &fill](double v) {
			value = v;
			number.SetText(std::format("{:.0f}%", v * 100));
			fill.size.x = float(v) * 296;
			fill.FillTrans();
		};
		slider.onChanged(value);
	};
	meter(30, 411, "Power", power, p.accent);
	meter(360, 468, "Boost", boost, p.second);

	Section(controls, { 30, 425 }, Icon::List, "DropDownList");
	auto& list = controls.Make<xx::DropDownList>()->InitBegin(8, { 30, 450 }, 0, { 314, 44 }, skin);
	for (auto item : { U"Scout", U"Pilot", U"Engineer", U"Medic", U"Ranger", U"Navigator" }) list.items.Emplace(item);
	list.RefArrow().color = p.muted;
	list.InitEnd(role);
	list.onSelectedIndexChanged = [this, &list, &roleName](int32_t index) {
		role = index;
		roleName.SetText(list.items[index]);
	};
	list.onSelectedIndexChanged(role);

	Section(controls, { 360, 425 }, Icon::CheckBox, "CheckBox");
	auto& check = controls.Make<xx::CheckBox>()->BeginInit(8, { 360, 450 }, 0, { 220, 44 }, badge);
	check.SetDefaults(skin.checkBox);
	auto& mark = check.RefCheckMark();
	mark.position = { 2, 12 };
	mark.size = 20;
	mark.color = p.onAccent;
	mark.z = check.z + 2;
	auto& tile = Rect(check, { 0, 10 }, 24, p.field, p.radius * .5f, p.stroke, p.accent);
	Text(check, { 36, 22 }, 17, "Show badge", p.ink);
	check.onValueChanged = [this, &tile, toggle](bool value) {
		tile.fill = value ? p.accent : p.field;
		toggle(value);
	};
	check.onValueChanged(badge);
	check.Commit();
}
