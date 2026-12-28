#pragma once
#include "ui_gallery.h"

struct SceneUIBasic : gallery::Gallery {
	int32_t points{}, role{};
	std::string name;
	double power{ .5 }, boost{};
	bool badge{ true };
	void Build() override;
};
