#include "pch.h"
#include "scene_ui_views.h"

using namespace gallery;

void SceneUIViews::OnMouseWheel(double xoffset, double yoffset) {
	// Step by one route per notch, independent of the frame rate.
	if (auto view = routeView.Lock(); view && view->MousePosInArea()) {
		view->UpdateContentPosition(view->children[0]->position + XY{ float(xoffset), float(yoffset) } * rowHeight);
	}
}

void SceneUIViews::Append(xx::LogView& log, int32_t id) {
	static constexpr std::string_view entries[]{
		"Map loaded", "Beacon online", "Signal acquired", "Route updated",
		"Low battery", "Charging", "Battery full", "Checkpoint saved"
	};
	auto type = (id - 1) % std::size(entries);
	auto tint = type == 4 ? p.second : type == 7 ? p.accent : p.ink;
	log.Text(std::format("  {:03}   {}", id, entries[type]), 16, 29, tint);
}

void SceneUIViews::Build() {
	Header(Page::Views);
	auto column = [&](float x, Icon icon, std::string_view title) -> Box& {
		auto& panel = Panel({ x, 198 }, { 372, 518 });
		Section(panel, { 24, 36 }, icon, title);
		Rect(panel, { 24, 70 }, { 324, 1 }, p.divider);
		return panel;
	};

	// Elevations extend to the right. Both axes can be explored by dragging.
	auto& routes = column(56, Icon::Rows, "ScrollView");
	static constexpr std::string_view stops[]{
		"North pass", "Mirror lake", "Echo ridge", "Sunrise point", "Base camp", "Pine valley",
		"Silver falls", "East gate", "Observatory", "Blue river", "Old bridge", "Glacier trail",
		"Crater lake", "High summit", "Lighthouse", "South harbor"
	};
	Text(routes, { 348, 36 }, 15, std::format("{} stops", std::size(stops)), p.muted, { 1, .5f }, mono);
	auto& scroll = *routes.Make<xx::ScrollView>();
	routeView = xx::WeakFromThis(&scroll);
	constexpr XY extent{ 470, std::size(stops) * rowHeight + 10 };
	scroll.Init(8, { 24, 88 }, 0, 1, { 324, 366 }, extent, skin.scrollView);
	scroll.SetMouseWheelSpeed(0).SetVerticalScrollBarEnabled().SetHorizontalScrollBarEnabled();
	auto& rows = scroll.MakeContent<Node>()->Init(scroll.z + 1, {}, 0, 1, extent);
	for (int i = 0; i < std::size(stops); ++i) {
		auto y = rowHeight * i;
		auto& tile = Rect(rows, { 0, y }, { 454, 54 }, p.field, p.radius);
		auto tint = i % 2 ? p.second : p.accent;
		Text(tile, { 15, 27 }, 17, std::format("{:02}", i + 1), tint, { 0, .5f }, mono);
		Glyph(tile, { 63, 27 }, 24, i % 3 ? Icon::Mountain : Icon::Planet, tint);
		Text(tile, { 91, 27 }, 17, stops[i], p.ink);
		Text(tile, { 295, 27 }, 15, std::format("{} km", 3 + i * 7), p.muted, { 1, .5f }, mono);
		Text(tile, { 338, 27 }, 15, std::format("{} m ASL", 420 + i * 183), p.muted, { 0, .5f }, mono);
	}
	Text(routes, { 24, 483 }, 15, "Drag in any direction or use the wheel", p.muted);

	auto& events = column(454, Icon::Console, "LogView");
	auto& count = Text(events, { 348, 36 }, 15, "", p.muted, { 1, .5f }, mono);
	auto& log = events.Make<xx::LogView>()->Init(8, { 24, 85 }, 0, 1, { 324, 348 }, 500, skin.scrollView);
	log.SetFont(mono);
	for (int i = logSeq - logCount + 1; i <= logSeq; ++i) Append(log, i);
	auto report = [this, &log, &count] {
		logCount = log.GetLogCount();
		count.SetText(std::format("{} / {}", logCount, log.GetMaxLogs()));
	};
	report();
	auto push = [this, &log, report](int n) {
		for (int i = 0; i < n; ++i) Append(log, ++logSeq);
		log.ScrollToEnd();
		report();
	};
	Button(events, { 24, 452 }, { 100, 42 }, "Add 1", primary).onClicked = [push] { push(1); };
	Button(events, { 136, 452 }, { 100, 42 }, "Add 20", secondary).onClicked = [push] { push(20); };
	Button(events, { 248, 452 }, { 100, 42 }, "Clear", skin.labelButton).onClicked = [&log, report] {
		log.ClearLogs();
		report();
	};

	auto& colors = column(852, Icon::Picker, "ColorPicker");
	auto& picker = *colors.Make<xx::ColorPicker>();
	picker.previewWidth = 94;
	picker.barHeight = 19;
	picker.gap = 12;
	picker.fontSize = 16;
	picker.callbackWhenDragging = true;
	picker.Init(8, { 24, 96 }, 0, { 324, 221 }, color, true, skin.colorPicker);
	auto& rgba = Text(colors, { 24, 350 }, 16, "", p.ink, { 0, .5f }, mono);
	picker.onChanged = [this, &rgba](Color c) {
		color = c;
		rgba.SetText(std::format("RGBA    {}   {}   {}   {}", c.r, c.g, c.b, c.a));
	};
	picker.onChanged(color);
	Rect(colors, { 24, 384 }, { 324, 1 }, p.divider);
	Text(colors, { 24, 414 }, 16, "Theme palette", p.muted);
	Color swatches[]{ p.accent, p.second, p.ink, p.muted, p.edge, p.canvas };
	for (int i = 0; i < std::size(swatches); ++i) {
		auto& chip = colors.Make<xx::Button>()->BeginInit(8, { 24.f + i * 56, 442 }, 0, 44);
		Rect(chip, {}, 44, swatches[i], p.radius, p.stroke, p.edge);
		chip.onClicked = [&picker, c = swatches[i]] { picker.SetColorEx(c); };
		chip.Commit();
	}
}
