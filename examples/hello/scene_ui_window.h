#pragma once
#include "ui_gallery.h"

struct SceneUIWindow : gallery::Gallery {
	int32_t winSeq{}, pingCount{};
	double strength{ .35 };
	std::string message;
	std::deque<std::string> history;
	xx::Weak<xx::TaskBar> bar;
	xx::Weak<xx::LogView> log;

	void Build() override;
	xx::Node& Open(XY pos, XY size, std::string_view title, gallery::Icon icon);
	void Spawn();
};
