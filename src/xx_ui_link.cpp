#pragma once
#include "xx_ui_link.h"

namespace xx {

	Link& Link::BeginInit(int64_t z_, XY position_, XY anchor_, float fontSize_) {
		assert(children.Empty());
		assert(typeId == cTypeId);
		assert(fontSize_ > 0);
		focused = false;
		onStateChanged = nullptr;
		lastState = UIState::Unknown;
		z = z_;
		position = position_;
		anchor = anchor_;
		auto& label = *Make<LinkLabel>();
		label.z = z + 1;
		label.anchor = 0;
		label.txt.fontSize = fontSize_;
		label.txt.color = RGBA8_White;
		return *this;
	}

	Link& Link::SetDefaults(LinkDefaults const& cfg) {
		onStateChanged = cfg.onStateChanged;
		lastState = UIState::Unknown;
		underlineThickness = cfg.underlineThickness;
		underlineOffset = cfg.underlineOffset;
		auto& label = RefText();
		label.txt.colorMult = cfg.colorMult;
		label.txt.color = cfg.textColor;
		label.txt.bmf = cfg.font ? cfg.font : GameBase::instance->uiDefaults.font;
		return *this;
	}

	Link& Link::SetColorMult(float v) {
		RefText().SetColorMult(v);
		return *this;
	}

	Link& Link::Commit() {
		RefText().RebuildGlyphs();
		FillTransRecursive();
		return *this;
	}

	void Link::ApplyLayout() {
		if (children.Empty()) return;
		ApplyUIState(*this, lastState, GetState());
		size = RefText().GetScaledSize();
	}

	int32_t Link::OnMouseMove() {
		auto r = ButtonBase::OnMouseMove();
		if (r) {
			Node* root = this;
			while (auto parent = root->parent.TryGetPointer()) root = parent;
			hoverRoot = WeakFromThis(root);
		}
		return r;
	}

	int32_t Link::Update() {
		auto self = SharedFromThis(this);  // Focus changes may remove this node.
		if (auto r = ButtonBase::Update()) {
			hoverRoot.Reset();
			return r;
		}
		auto& g = *GameBase::instance;
		if (!parent || !focused || g.uiHandler.TryGetPointer() != this) return 0;
		Node* root{};
		for (Node* node = this; node; node = node->parent.TryGetPointer()) {
			if (!node->enabled || !node->IsShown()) return 0;
			root = node;
		}
		if (root == hoverRoot.TryGetPointer() && g.uiCursor_hand.tex) {
			g.uiCursor = g.uiCursor_hand;
		}
		return 0;
	}

	// The child transform is current only after the parent layout has finished.
	void Link::LinkLabel::TransUpdate() {
		Label::TransUpdate();
		if (!parent || !parent->IsBaseOf<Link>()) return;
		auto link = static_cast<Link*>(parent.GetPointer());
		auto& frame = GameBase::instance->whiteTex;
		if (!frame || link->underlineThickness <= 0 || txt.chars.Empty()) return;
		auto y = txt.glyphMin.y - link->underlineOffset - link->underlineThickness;
		link->underline.Fill(frame, worldMinXY + XY{ 0, y } * worldScale,
			XY{ size.x, link->underlineThickness } * worldScale / frame.Size());
	}

	void Link::Draw() {
		if (children.Empty() || underlineThickness <= 0) return;
		auto& label = RefText();
		auto& g = *GameBase::instance;
		if (!label.IsShown() || label.txt.cachedQuads.Empty() || !g.whiteTex) return;
		Shader_QuadExtra ex;
		ex.colorMult = label.txt.colorMult;
		auto quad = underline;
		quad.color = label.txt.cachedQuads[0].color;
		*g.Quad().Alloc(g.whiteTex, 1, QuadMode::Normal, QuadAnchorMode::TopLeft,
			ex.colorMult == 1.f ? nullptr : &ex) = quad;
	}
}
