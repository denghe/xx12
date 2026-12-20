#include "xx_ui_labelbutton.h"

namespace xx {

	LabelButton& LabelButton::BeginInit(int64_t z_, XY position_, XY anchor_, float fontSize_, XY fixedSize_) {
		assert(children.Empty());
		assert(IsBaseOf<LabelButton>());
		assert(fontSize_ > 0 || fixedSize_.y > 0);
		focused = false;
		onStateChanged = nullptr;
		lastState = UIState::Unknown;
		z = z_;
		position = position_;
		anchor = anchor_;
		size = fixedSize_;
		autoWidth = size.x <= 0;
		autoHeight = size.y <= 0;
		autoFontSize = fontSize_ <= 0;
		paddingSize = {};
		auto& label = *Make<Label>();
		label.z = z + 1;
		label.anchor = 0.5f;
		label.txt.color = RGBA8_White;
		label.txt.fontSize = autoFontSize ? size.y : fontSize_;
		background.size = size;
		return *this;
	}

	LabelButton& LabelButton::SetDefaults(LabelButtonDefaults const& cfg) {
		onStateChanged = cfg.onStateChanged;
		lastState = UIState::Unknown;
		auto& label = RefText();
		label.txt.bmf = cfg.font ? cfg.font : GameBase::instance->uiDefaults.font;
		label.txt.color = cfg.textColor;
		label.txt.colorMult = cfg.colorMult;
		background.Set(cfg.background.frame, cfg.background.center, cfg.background.textureScale, cfg.background.color, cfg.colorMult);
		return SetPaddings(cfg.paddings);
	}

	LabelButton& LabelButton::SetPaddings(Paddings const& paddings) {
		auto& label = RefText();
		paddingSize = paddings.Total();
		if (autoFontSize) label.txt.fontSize = size.y - paddingSize.y;
		return *this;
	}

	LabelButton& LabelButton::SetColorMult(float v) {
		RefText().SetColorMult(v);
		background.colorMult = v;
		return *this;
	}

	LabelButton& LabelButton::Commit() {
		auto& label = RefText();
		label.RebuildGlyphs();
		if (autoWidth || autoHeight) {
			auto measured = label.GetScaledSize() + paddingSize;
			if (autoWidth) size.x = measured.x;
			if (autoHeight) size.y = measured.y;
		}
		label.position = size * 0.5f;
		background.size = size;
		FillTransRecursive();
		return *this;
	}

	void LabelButton::ApplyLayout() {
		if (children.Empty()) return;
		ApplyUIState(*this, lastState, GetState());
		auto& label = RefText();
		if (autoWidth || autoHeight) {
			auto measured = label.GetScaledSize() + paddingSize;
			if (autoWidth) size.x = measured.x;
			if (autoHeight) size.y = measured.y;
		}
		label.position = size * 0.5f;
		background.size = size;
	}

	void LabelButton::TransUpdate() {
		ButtonBase::TransUpdate();
		background.SyncNode(worldMinXY, size, worldScale, alpha);
	}

	void LabelButton::Draw() {
		background.Draw();
	}
}
