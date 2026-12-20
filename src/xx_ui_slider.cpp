#pragma once
#include "xx_ui_slider.h"

namespace xx {

	Slider& Slider::Init(int64_t z_, XY position_, XY anchor_, XY size_, double value_, SliderDefaults const& cfg) {
		return BeginInit(z_, position_, anchor_, size_, value_).SetDefaults(cfg).Commit();
	}

	Slider& Slider::BeginInit(int64_t z_, XY position_, XY anchor_, XY size_, double value_) {
		assert(children.Empty());
		assert(typeId == cTypeId);
		assert(size_.x > 0);
		onStateChanged = nullptr;
		lastState = UIState::Unknown;
		focused = false;
		minFillWidth = 0;
		z = z_;
		position = position_;
		anchor = anchor_;
		size = size_;
		insetLeft = insetRight = 0;
		blockMoving = false;
		SetValue(value_);

		fill = {};
		fill.anchor = { 0, .5f };
		thumb = {};
		thumb.anchor = { .5f, .5f };
		background = {};
		background.anchor = 0;
		background.size = size;
		return *this;
	}

	Slider& Slider::SetDefaults(SliderDefaults const& cfg) {
		onStateChanged = cfg.onStateChanged;
		lastState = UIState::Unknown;
		auto h = size.y - cfg.paddings.TopBottom();
		background.Set(cfg.background.frame, cfg.background.center, cfg.background.textureScale, cfg.background.color, cfg.colorMult);
		fill.Set(cfg.bar.frame, cfg.bar.center, cfg.bar.textureScale, cfg.bar.color, cfg.colorMult);
		fill.size.y = h * .33f;
		minFillWidth = float(cfg.bar.center.x + cfg.bar.center.w) * cfg.bar.textureScale.x + 1;
		thumb.Set(cfg.block.frame, cfg.block.center, cfg.block.textureScale, cfg.block.color, cfg.colorMult);
		thumb.size = fill.size.y * 2;
		return *this;
	}

	Slider& Slider::Commit() {
		FillTransRecursive();
		return *this;
	}

	Slider& Slider::SetColorMult(float v) {
		background.colorMult = fill.colorMult = thumb.colorMult = v;
		return *this;
	}

	void Slider::ApplyLayout() {
		assert(value >= 0 && value <= 1);
		ApplyUIState(*this, lastState, GetState());
		auto travel = size.x - insetRight - insetLeft;
		assert(travel > 0);
		auto x = insetLeft + float(value) * travel;
		auto y = size.y * .5f;
		thumb.pos = { x, y };
		fill.size.x = value <= 0.0 ? 0.f : std::max(minFillWidth, x);
	}

	void Slider::TransUpdate() {
		InteractionNode::TransUpdate();
		auto y = size.y * .5f;
		auto travel = size.x - insetRight - insetLeft;
		auto thumbLocalX = travel > 0 ? insetLeft + float(value) * travel : insetLeft;
		fill.size.x = value <= 0.0 ? 0.f : std::max(minFillWidth, thumbLocalX);
		thumb.pos.x = thumbLocalX;
		background.SyncNode(worldMinXY, size, worldScale, alpha);
		if (fill.size.x > 0) {
			fill.pos = worldMinXY + XY{ 0.f, y } * worldScale;
			fill.scale = worldScale;
			fill.anchor = { 0.f, .5f };
			fill.Update();
			for (auto& q : fill.cachedQuads) q.color.a = (uint8_t)(fill.color.a * alpha);
		}
		else {
			fill.cacheValid = false;
		}
		thumb.pos = worldMinXY + XY{ thumbLocalX, y } * worldScale;
		thumb.scale = worldScale;
		thumb.anchor = { .5f, .5f };
		thumb.Update();
		for (auto& q : thumb.cachedQuads) q.color.a = (uint8_t)(thumb.color.a * alpha);
		thumb.pos.x = thumbLocalX;
	}

	void Slider::Draw() {
		background.Draw();
		fill.Draw();
		thumb.Draw();
	}

	Slider& Slider::SetValue(double v) {
		value = valueBak = v;
		return *this;
	}

	Slider& Slider::SetValueEx(double v) {
		SetValue(v);
		FillTransRecursive();
		onChanged(v);
		return *this;
	}

	void Slider::DragEnd() {
		if (!blockMoving) return;
		blockMoving = false;
		if (valueBak != value) {
			valueBak = value;
			onChanged(value);
		}
	}

	void Slider::MousePos2Value() {
		auto mx = GameBase::instance->mousePos.x;
		auto x1 = worldMinXY.x + insetLeft * worldScale.x;
		auto x2 = worldMinXY.x + (size.x - insetRight) * worldScale.x;
		assert(x2 > x1);
		if (mx <= x1) {
			value = 0;
		}
		else if (mx >= x2) {
			value = 1;
		}
		else {
			value = (mx - x1) / (x2 - x1);
		}
		FillTransRecursive();
		blockMoving = true;
	}

	void Slider::SetFocus() {
		// Both hover and a press without a preceding mouse move need leave/drag updates.
		TryRegisterAutoUpdate();
		InteractionNode::SetFocus();
	}

	int32_t Slider::OnMouseDown(int32_t btnId_) {
		if (!enabled || !visible) return 0;
		if (btnId_ != GLFW_MOUSE_BUTTON_LEFT) return 0;
		auto& g = *GameBase::instance;
		if (auto handler = g.uiHandler.TryGetPointer(); handler && handler != this) {
			for (int32_t i = 0; i <= GLFW_MOUSE_BUTTON_LAST; ++i) {
				if (g.mouse[i]) return 1;
			}
			if (!handler->IsBaseOf<InteractionNode>()) return 1;
			auto interaction = static_cast<InteractionNode*>(handler);
			if (!interaction->CanYieldFocus()) return 1;
			interaction->LostFocus();
			if (g.uiHandler) return 1;
		}
		if (!focused) SetFocus();
		else SetToUIHandler(true);
		MousePos2Value();
		return 1;
	}

	int32_t Slider::OnMouseMove() {
		if (!enabled || !visible) return 0;
		auto& g = *GameBase::instance;
		auto handler = g.uiHandler.TryGetPointer();
		if (handler != this) {
			for (int32_t i = 0; i <= GLFW_MOUSE_BUTTON_LAST; ++i) {
				if (g.mouse[i]) return 0;
			}
			if (handler) {
				if (scissor || handler == scissor || (handler->z >= z && handler->PosInArea(g.mousePos))) return 0;
				if (!handler->IsBaseOf<InteractionNode>()) return 0;
				auto interaction = static_cast<InteractionNode*>(handler);
				if (interaction->scissor || !interaction->focused || !interaction->CanYieldFocus()) return 0;
				interaction->LostFocus();
				if (g.uiHandler) return 0;
			}
		}
		if (!focused) SetFocus();
		return 1;
	}

	int32_t Slider::Update() {
		auto& g = *GameBase::instance;
		bool active = true;
		for (Node* node = this; node; node = node->parent.TryGetPointer()) {
			if (!node->enabled || !node->IsShown()) {
				active = false;
				break;
			}
		}
		if (!active || g.uiHandler.TryGetPointer() != this) {
			SetToUIHandler(false);
			LostFocus();
			DragEnd();
			// Focus or change callbacks may already have started another interaction.
			return !focused && !blockMoving;
		}

		if (blockMoving && g.mouse[GLFW_MOUSE_BUTTON_LEFT]) {
			if (!focused) SetFocus();
			MousePos2Value();
			if (callbackWhenBlockMoving && valueBak != value) {
				valueBak = value;
				onChanged(value);
				FillTransRecursive();
			}
			return 0;
		}

		// Releasing a drag inside the control returns to ordinary hover.
		DragEnd();
		if (blockMoving) return 0;
		if (g.uiHandler.TryGetPointer() == this && MousePosInArea() && PosInScissor(g.mousePos)) {
			if (!focused) SetFocus();
		}
		else {
			SetToUIHandler(false);
			LostFocus();
		}
		return !focused && !blockMoving;
	}
}
