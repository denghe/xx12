#include "pch.h"
#include "scene_ui_window.h"

using namespace gallery;

Node& SceneUIWindow::Open(XY pos, XY size, std::string_view title, Icon icon) {
	auto& window = ui->Make<xx::Window>()->Init(20, pos, 0, size, title, skin.window, skin.scrollView);
	window.SetIcon(Symbol(icon)).SetTaskBar(bar);
	auto& area = window.RefContent();
	auto& body = window.MakeContent<Node>()->Init(area.z + 1, {}, 0, 1, area.size);
	// Window refreshes child transforms after onResized. Scale the complete composition together.
	window.onResized = [&body, &area] {
		auto fit = area.size / body.size;
		body.scale = std::min(fit.x, fit.y);
		body.position = (area.size - body.GetScaledSize()) * .5f;
	};
	Rect(body, { 20, 0 }, { body.size.x - 40, 1 }, p.divider);
	window.BringToFront();
	return body;
}

void SceneUIWindow::Spawn() {
	auto n = ++winSeq;
	auto offset = float((n - 1) % 6) * 28;
	auto& body = Open({ 380 + offset, 235 + offset }, { 364, 258 },
		std::format("Snapshot {:02}", n), Icon::Layers);
	auto cut = art;
	cut.uvRect.y = theme == Tide ? 14 : 48;
	cut.uvRect.h = 324;
	Image(body, { 20, 20 }, { 320, 118 }, cut);
	Text(body, { 20, 170 }, 17, std::format("{}   /   Signal {:.0f}%", p.name, strength * 100), p.ink);
	bar->RefreshLayout();
}

void SceneUIWindow::Build() {
	Header(Page::Windows);
	// In xx12's top-left coordinates, TaskBar::Top docks at the high Y edge.
	auto& taskbar = *ui->Make<xx::TaskBar>();
	taskbar.SetDockEdge(xx::TaskBar::DockEdge::Top).Init(10000, skin.taskBar);
	taskbar.RefStartButton().onClicked = [this] { Spawn(); };
	bar = xx::WeakFromThis(&taskbar);
	Button(*ui, { 829, 687 }, { 211, 44 }, "+  New window", primary).onClicked = [this] { Spawn(); };
	Text(*ui, { 410, 709 }, 16, "Drag a title bar or switch tasks below", p.muted);

	auto& control = Open({ 100, 203 }, { 514, 432 }, "Transmitter", Icon::Pulse);
	auto cut = art;
	// Keep the lighthouse lantern in Tide's shallow banner crop.
	cut.uvRect.y = theme == Tide ? 14 : 104;
	cut.uvRect.h = 216;
	Image(control, { 24, 21 }, { 462, 114 }, cut);
	auto& input = control.Make<xx::TextInput>()->Init(control.z + 4, { 24, 155 }, 0, { 462, 44 }, 17, skin.textInput);
	input.SetPlaceholder("Type a message").SetText(message);
	input.onChanged = [this](std::string const& text) { message = text; };
	Text(control, { 24, 235 }, 17, "Signal strength", p.ink);
	auto& percent = Text(control, { 486, 235 }, 18, "", p.accent, { 1, .5f }, mono);
	auto& slider = Slider(control, { 24, 250 }, 462, strength, p.accent);
	slider.onChanged = [this, &percent](double v) {
		strength = v;
		percent.SetText(std::format("{:.0f}%", 100 * v));
	};
	slider.onChanged(strength);
	auto& status = Text(control, { 24, 329 }, 16, pingCount ? std::format("Sent ping #{}", pingCount) : "Ready to send", p.muted);
	auto send = [this, &status] {
		if (auto output = log.Lock()) {
			++pingCount;
			if (history.size() == 200) history.pop_front();
			history.emplace_back(std::format("  {:03}   {}  /  {:.0f}%", pingCount, message.empty() ? "Ping" : message, strength * 100));
			output->Text(history.back(), 16, 29, p.accent);
			output->ScrollToEnd();
			status.SetText(std::format("Sent ping #{}", pingCount));
		} else status.SetText("Log closed. Reset to reopen.");
	};
	Button(control, { 316, 307 }, { 170, 44 }, "Ping", primary).onClicked = send;
	input.onSubmit = [send](auto const&) { send(); };

	auto& receiver = Open({ 660, 246 }, { 514, 399 }, "Signal log", Icon::Console);
	auto output = receiver.Make<xx::LogView>();
	log = output;
	output->Init(receiver.z + 4, { 24, 27 }, 0, 1, { 462, 290 }, 200, skin.scrollView);
	for (int i = 0; i < 12; ++i) {
		output->Text(std::format("  CH {:02}     {:<16}  {:>2} ms", i + 1, i % 4 ? "Connected" : "Listening",
			12 + (i * 31) % 73), 16, 29, i % 4 ? p.ink : p.second, 1, mono);
	}
	for (auto const& line : history) output->Text(line, 16, 29, p.accent);
	taskbar.RefreshLayout();
}
