#pragma once
#include "ui_gallery.h"

struct SceneUIViews : gallery::Gallery {
	int32_t logSeq{ 20 }, logCount{ 20 };
	xx::RGBA8 color{ 100, 180, 255, 255 };
	xx::Weak<xx::ScrollView> routeView;
	static constexpr float rowHeight = 62;
	void OnMouseWheel(double xoffset, double yoffset) override;
	void Build() override;
	void Append(xx::LogView& log, int32_t id);
};
