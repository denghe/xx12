#include "pch.h"
#include "scene_ui_window.h"
#include "game.h"

using namespace gallery;
using namespace inventory;

namespace {
	constexpr std::string_view slots[]{ "Helmet", "Armor", "Boots", "Weapon", "Shield", "Ring", "Supply" };
	constexpr std::string_view rarities[]{ "Common", "Rare", "Epic", "Legendary" };
	constexpr int coins = 24, backpack = 25, silhouettes = 26;
	constexpr int hero = 9; // First nine portrait frames are backgrounds in Theme order.

	Color Tint(Palette const& p, Rarity rarity) {
		constexpr Color dark[]{ 0x9EB2C9_rgb, 0x61C4FF_rgb, 0xCD90FF_rgb, 0xFFC353_rgb };
		constexpr Color light[]{ 0x526478_rgb, 0x1864A7_rgb, 0x8635BB_rgb, 0x975504_rgb };
		return (p.light ? light : dark)[rarity];
	}

	Color Mix(Color a, Color b, float t) {
		return { uint8_t(a.r + (b.r - a.r) * t), uint8_t(a.g + (b.g - a.g) * t),
			uint8_t(a.b + (b.b - a.b) * t), 255 };
	}

	// The window content is clipped. Keep capture across its edge during an item drag.
	struct ItemSlot : xx::Button {
		xx::Weak<xx::Image> ghost;
		std::function<void()> quick, drop;
		bool dragging{};

		int32_t OnMouseDown(int32_t button) override {
			if (button == GLFW_MOUSE_BUTTON_RIGHT) {
				if (!pressedInScissor) quick();
				return 1;
			}
			return Button::OnMouseDown(button);
		}
		int32_t OnMouseMove() override {
			if (!pressedInScissor) return Button::OnMouseMove();
			if (!dragging && !ExceededDragThreshold()) return 1;
			if (auto image = ghost.Lock()) {
				if (!dragging) image->SetFrame(At<xx::Image>(1).frame);
				dragging = image->visible = true;
				image->position = image->ToParentLocalPos(gg.mousePos) - image->size * .5f;
				image->FillTrans();
			}
			return 1;
		}
		int32_t Update() override {
			if (dragging && gg.mouse[GLFW_MOUSE_BUTTON_LEFT] && gg.uiHandler.TryGetPointer() == this) return 0;
			return Button::Update();
		}
		void LostFocus() override {
			if (dragging && ghost) ghost->visible = false;
			dragging = false;
			Button::LostFocus();
		}
		int32_t OnMouseUp(int32_t button) override {
			if (!dragging || button != GLFW_MOUSE_BUTTON_LEFT) return Button::OnMouseUp(button);
			LostFocus();
			drop();
			return 1;
		}
	};
}

xx::Frame SceneUIWindow::Sprite(int id) const {
	return { sprites.tex, id % 8 * 32, id / 8 * 32, 32, 32 };
}

void SceneUIWindow::Open(Pane pane) {
	struct Layout { float x, width; std::string_view title; int icon; };
	static constexpr Layout layouts[]{
		{ 56, 404, "Equipment", 0 }, { 478, 408, "Backpack", backpack }, { 904, 320, "Item details", 9 }
	};
	auto& layout = layouts[pane];
	auto& window = ui->Make<xx::Window>()->Init(20, { layout.x, 192 }, 0, { layout.width, 480 },
		layout.title, skin.window, skin.scrollView);
	window.SetIcon(Sprite(layout.icon)).SetTaskBar(bar);
	auto& icon = Image(window, { 20, 12 }, 28, Sprite(layout.icon));
	if (pane == Details) detailIcon = xx::WeakFromThis(&icon);
	auto& area = window.RefContent();
	auto& body = window.MakeContent<Node>()->Init(area.z + 1, {}, 0, 1, area.size);
	window.onResized = [&body, &area] {
		auto fit = area.size / body.size;
		body.scale = std::min(fit.x, fit.y);
		body.position = (area.size - body.GetScaledSize()) * .5f;
	};
	panes[pane] = { xx::WeakFromThis(&window), xx::WeakFromThis(&body) };
	window.BringToFront();
}

void SceneUIWindow::Arrange() {
	for (auto& pane : panes) if (auto window = pane.window.Lock()) window->Close();
	Open(Equipment);
	Open(Backpack);
	Open(Details);
}

void SceneUIWindow::Build() {
	Header(Page::Windows);
	if (!sprites) sprites = Resource(L"INVENTORY", xx::TextureFilter::Nearest);
	if (!portrait) portrait = Resource(L"ADVENTURER", xx::TextureFilter::Nearest);
	skin.window.titlePaddings.left = 56;
	skin.window.buttonWidth = 32;
	skin.taskBar.iconSize = 30;
	auto& taskbar = *ui->Make<xx::TaskBar>();
	taskbar.SetDockEdge(xx::TaskBar::DockEdge::Top).Init(10000, skin.taskBar);
	bar = xx::WeakFromThis(&taskbar);
	auto restore = [this] { arrange = true; };
	taskbar.RefStartButton().onClicked = restore;
	Button(*ui, { 904, 689 }, { 168, 40 }, "Arrange", secondary, 16).onClicked = restore;
	Text(*ui, { 330, 709 }, 16, "Click to inspect    /    Right-click to use    /    Drag to equip", p.muted);
	auto& image = Image(*ui, {}, 54, Sprite(0));
	image.visible = false;
	image.z = 1000000;
	dragIcon = xx::WeakFromThis(&image);
	Arrange();
	Refresh();
}

void SceneUIWindow::Update() {
	Gallery::Update();
	if (arrange) Arrange();
	else if (inspect) {
		auto window = panes[Details].window.Lock();
		if (!window || window->IsClosed()) Open(Details);
		else {
			if (window->IsMinimized()) window->Restore();
			window->BringToFront();
		}
	}
	if (dirty || arrange) Refresh();
}

void SceneUIWindow::Refresh() {
	// Only rebuild pane contents after a command, outside the input callback.
	// The windows retain their bounds, stacking order and minimize/maximize state.
	dragIcon->visible = false;
	for (int i = 0; i < PaneCount; ++i) {
		auto body = panes[i].body.Lock();
		if (!body) continue;
		body->Clear();
		Rect(*body, { 20, 0 }, { body->size.x - 40, 1 }, p.divider);
		if (i == Equipment) ShowEquipment(*body);
		else if (i == Backpack) ShowBag(*body);
		else ShowDetails(*body);
	}
	bar->RefreshLayout();
	dirty = inspect = arrange = false;
}

void SceneUIWindow::Select(int id, bool quick) {
	if (!pack.InBag(id) && !pack.Worn(id)) return;
	pack.selected = id;
	if (quick) pack.Apply();
	inspect = !quick;
	dirty = true;
}

void SceneUIWindow::Drop(int id) {
	// Only accept a drop on the topmost window under the pointer.
	xx::Window* target{};
	for (auto& pane : panes) {
		auto w = pane.window.TryGetPointer();
		if (w && w->IsShown() && w->PosInArea(gg.mousePos) && (!target || w->z > target->z)) target = w;
	}
	if (!target || !target->RefContent().PosInArea(gg.mousePos)) return;
	if (target == panes[Backpack].window.TryGetPointer() && !pack.Worn(id)) {
		for (int other : pack.bag) {
			auto slot = bagSlots[other].TryGetPointer();
			if (slot && slot->PosInArea(gg.mousePos)) {
				pack.Swap(id, other);
				dirty = true;
				return;
			}
		}
	} else if (items[id].kind != Supply && target == panes[pack.Worn(id) ? Backpack : Equipment].window.TryGetPointer()) {
		Select(id, true);
	}
}

void SceneUIWindow::Slot(Node& parent, XY pos, int id, int emptyIcon) {
	float r = std::min(p.radius, 9.f);
	if (id < 0) {
		Rect(parent, pos, 64, p.field, r, 1, p.divider);
		if (emptyIcon >= 0) Image(parent, pos + 12, 40, Sprite(silhouettes + emptyIcon), p.divider);
		return;
	}

	auto tint = Tint(p, items[id].rarity);
	bool active = pack.selected == id;
	auto& slot = *parent.Make<ItemSlot>();
	slot.BeginInit(parent.z + 4, pos, 0, 64);
	if (!pack.Worn(id)) bagSlots[id] = xx::WeakFromThis<xx::Button>(&slot);
	slot.ghost = dragIcon;
	slot.onClicked = [this, id] { Select(id, false); };
	slot.quick = [this, id] { Select(id, true); };
	slot.drop = [this, id] { Drop(id); };
	Rect(slot, {}, 64, Mix(p.field, tint, active ? .29f : .09f), r, active ? 3.f : 1.f,
		active ? p.accent : Mix(p.field, tint, .67f));
	Image(slot, { 6, 6 }, 52, Sprite(id));
	if (items[id].kind == Supply) {
		auto& stack = Rect(slot, { 40, 43 }, { 22, 18 }, p.panel, std::min(4.f, r));
		stack.z = slot.z + 3;
		Text(stack, { 11, 9 }, 15, std::to_string(pack.Count(id)), p.ink, .5f, mono);
	}
	if (active) {
		auto& badge = Rect(slot, { -3, -3 }, 18, p.accent, r);
		badge.z = slot.z + 3;
		Glyph(badge, 9, 15, Icon::Check, p.onAccent);
	}
	slot.onStateChanged = [](xx::Button& button, xx::UIState state) {
		button.At<xx::Image>(1).colorMult = state == xx::UIState::Highlight ? 1.35f : 1.f;
	};
	slot.Commit();
}

void SceneUIWindow::ShowEquipment(Node& body) {
	Text(body, { 20, 26 }, 19, "Rowan", p.ink, { 0, .5f }, heading);
	Text(body, { 118, 26 }, 15, "LV. 12", p.accent, { 0, .5f }, mono);
	Text(body, { 380, 26 }, 15, "FLOOR  07", p.muted, { 1, .5f }, mono);

	// Backdrop, base character, then the six worn sprites in painter's order.
	auto layer = [&](int frame, int depth) {
		auto& image = Image(body, { 104, 52 }, { 192, 224 },
			{ portrait.tex, frame % 7 * 96, frame / 7 * 112, 96, 112 });
		image.z = body.z + 2 + depth;
	};
	layer(theme, 0);
	layer(hero, 1);
	int depth = 2;
	for (auto kind : { Feet, Body, Head, Weapon, Shield, Ring }) {
		auto id = pack.equipped[kind];
		if (id >= 0) layer(hero + 1 + id, depth++);
	}
	for (int i = 0; i < Supply; ++i) {
		Slot(body, { i < 3 ? 20.f : 316.f, 52.f + i % 3 * 80 }, pack.equipped[i], i);
	}

	auto meter = [&](float y, std::string_view name, int value, int max, Color color) {
		Text(body, { 20, y }, 16, name, p.ink, { 0, .5f }, mono);
		Text(body, { 380, y }, 16, std::format("{} / {}", value, max), p.ink, { 1, .5f }, mono);
		auto& track = Rect(body, { 56, y - 5 }, { 218, 10 }, p.divider, std::min(5.f, p.radius));
		Rect(track, {}, { track.size.x * value / max, 10 }, color, track.radius);
	};
	meter(305, "HP", pack.hp, Inventory::maxHP, p.light ? 0xD14055_rgb : 0xFF6474_rgb);
	meter(335, "MP", pack.mp, Inventory::maxMP, p.light ? 0x2279BD_rgb : 0x59BDFF_rgb);
	Rect(body, { 20, 359 }, { 360, 1 }, p.divider);
	auto total = pack.Total();
	auto stat = [&](float x, int icon, std::string_view title, std::string value) {
		Image(body, { x, 374 }, 30, Sprite(icon));
		Text(body, { x + 35, 390 }, 15, title, p.muted, { 0, .5f }, mono);
		Text(body, { x + 71, 390 }, 18, value, p.ink, { 0, .5f }, mono);
	};
	stat(20, 3, "ATK", std::to_string(total.attack));
	stat(144, 4, "DEF", std::to_string(total.defense));
	stat(268, 11, "CRT", std::format("{}%", total.crit));
}

void SceneUIWindow::ShowBag(Node& body) {
	constexpr std::string_view captions[]{ "All", "Gear", "Supplies" };
	constexpr float widths[]{ 62, 72, 106 };
	float x = 22;
	for (int i = 0; i < std::size(captions); ++i) {
		auto& tab = Button(body, { x, 16 }, { widths[i], 38 }, captions[i], pack.filter == i ? secondary : quiet, 16);
		tab.onClicked = [this, i] { pack.SetFilter(Filter(i)); dirty = true; };
		x += widths[i] + 4;
	}
	Button(body, { 298, 16 }, { 84, 38 }, "Sort", skin.labelButton, 16).onClicked = [this] {
		pack.Sort();
		dirty = true;
	};
	auto place = [&](int index, int id) {
		Slot(body, { 22.f + index % 5 * 74, 70.f + index / 5 * 74 }, id);
	};
	int count = 0;
	for (int id : pack.bag) if (pack.Matches(id)) place(count++, id);
	for (int i = count; i < Inventory::capacity; ++i) place(i, -1);
	Rect(body, { 22, 370 }, { 360, 1 }, p.divider);
	Image(body, { 22, 379 }, 32, Sprite(coins));
	Text(body, { 62, 396 }, 19, std::to_string(pack.gold), p.light ? 0x965900_rgb : 0xFFD368_rgb, { 0, .5f }, mono);
	Text(body, { 382, 396 }, 16, std::format("{} / {} slots", pack.bag.size(), Inventory::capacity),
		pack.bag.size() == Inventory::capacity ? p.accent : p.muted, { 1, .5f }, mono);
}

void SceneUIWindow::ShowDetails(Node& body) {
	int id = pack.selected;
	auto icon = Sprite(id >= 0 ? id : backpack);
	detailIcon->SetFrame(icon);
	panes[Details].window->SetIcon(icon);
	if (id < 0) {
		Image(body, { 110, 112 }, 96, Sprite(backpack));
		Text(body, { 158, 244 }, 17, "Select an item to inspect", p.muted, .5f);
		return;
	}
	auto& item = items[id];
	auto tint = Tint(p, item.rarity);
	bool worn = pack.Worn(id);
	bool supply = item.kind == Supply;
	auto& stage = Rect(body, { 20, 16 }, { 276, 128 }, Mix(p.field, tint, .12f), std::min(10.f, p.radius));
	Image(stage, {}, stage.size, { sprites.tex, 0, 128, 138, 64 }, tint);
	Image(stage, { 82, 8 }, 112, icon).z = stage.z + 3;
	Text(body, { 158, 171 }, theme == Loot ? 20.f : 24.f, item.name, p.ink, .5f, heading);
	Text(body, { 158, 200 }, 16, std::format("{}  /  {}", rarities[item.rarity], slots[item.kind]), tint, .5f, mono);
	Rect(body, { 20, 222 }, { 276, 1 }, p.divider);
	if (supply) {
		Text(body, { 20, 251 }, 16, "In backpack", p.muted);
		Text(body, { 296, 251 }, 17, std::format("x{}", pack.Count(id)), p.ink, { 1, .5f }, mono);
		std::string effect;
		if (item.hp) effect = std::format("Restore {} HP", item.hp);
		else if (item.mp) effect = std::format("Restore {} MP", item.mp);
		else if (item.stats.attack) effect = std::format("+{} attack for this run", item.stats.attack);
		else effect = std::format("+{} defense for this run", item.stats.defense);
		Text(body, { 20, 296 }, 18, effect, p.ink);
		Text(body, { 20, 330 }, 15, "Consumes one per use", p.muted);
	} else {
		int old = pack.equipped[item.kind];
		auto compare = old >= 0 ? items[old].stats : Stats{};
		auto description = worn ? "Equipped" : old >= 0 ? std::format("vs. {}", items[old].name) : "Empty slot";
		Text(body, { 20, 245 }, 15, description, p.muted);
		Text(body, { 296, 245 }, 15, worn ? "On removal" : "Change", p.muted, { 1, .5f });
		auto row = [&](float y, std::string_view name, int bonus, int current, std::string_view suffix = "") {
			Text(body, { 20, y }, 17, name, p.ink);
			Text(body, { 170, y }, 17, std::format("+{}{}", bonus, suffix), p.ink, { 1, .5f }, mono);
			int diff = worn ? -bonus : bonus - current;
			auto gain = p.light ? 0x0C7349_rgb : 0x70E9A1_rgb;
			auto loss = p.light ? 0xBB2643_rgb : 0xFF807E_rgb;
			Text(body, { 296, y }, 17, diff ? std::format("{:+}{}", diff, suffix) : "--",
				diff > 0 ? gain : diff < 0 ? loss : p.muted, { 1, .5f }, mono);
		};
		row(274, "Attack", item.stats.attack, compare.attack);
		row(303, "Defense", item.stats.defense, compare.defense);
		row(332, "Crit chance", item.stats.crit, compare.crit, "%");
	}

	auto blocked = pack.Blocked();
	auto caption = !blocked.empty() ? blocked : worn ? "Unequip" : supply ? "Use" : "Equip";
	auto& action = Button(body, { 20, 362 }, { worn ? 276.f : 134.f, 44 }, caption,
		blocked.empty() ? primary : skin.labelButton);
	if (blocked.empty()) action.onClicked = [this] { pack.Apply(); dirty = true; };
	else {
		action.enabled = false;
		action.FillTransRecursive();
	}
	if (!worn) {
		Button(body, { 164, 362 }, { 132, 44 }, std::format("Sell  +{}", item.price), secondary, 16).onClicked = [this] {
			pack.Sell();
			dirty = true;
		};
	}
}
