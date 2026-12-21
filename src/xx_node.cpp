#include "xx_node.h"
#include "xx_gamebase.h"
#include "xx_math.h"

namespace xx {

	XY Node::ToLocalPos(XY worldPos_) {
		return trans().MakeInvert()(worldPos_);
	}
	XY Node::ToParentLocalPos(XY worldPos_) {
		return parent->trans().MakeInvert()(worldPos_);
	}

	XY Node::GetScaledSize() const {
		return scale * size;
	}

	static XY CalcScreenAnchorOffset(ScreenAnchor anchor, XY screenSize) noexcept {
		switch (anchor) {
		case ScreenAnchor::TopCenter:    return { screenSize.x * 0.5f, 0.f };
		case ScreenAnchor::TopRight:     return { screenSize.x, 0.f };
		case ScreenAnchor::MiddleLeft:   return { 0.f, screenSize.y * 0.5f };
		case ScreenAnchor::Center:       return screenSize * 0.5f;
		case ScreenAnchor::MiddleRight:  return { screenSize.x, screenSize.y * 0.5f };
		case ScreenAnchor::BottomLeft:   return { 0.f, screenSize.y };
		case ScreenAnchor::BottomCenter: return { screenSize.x * 0.5f, screenSize.y };
		case ScreenAnchor::BottomRight:  return screenSize;
		default:                         return {};
		}
	}

	void Node::FillTrans() {
		// ApplyLayout and TransUpdate are virtual and may query or mutate any UI
		// branch. Invalidate even for movement within the same grid cell.
		GameBase::UIHoverCacheSuspension hoverScope(*GameBase::instance);
		// Layout may change the position or size used to compute world bounds.
		ApplyLayout();
		if (parent) {
			auto pos = position;
			if (parent->isUIRoot && screenAnchor != ScreenAnchor::None) {
				pos += CalcScreenAnchorOffset(screenAnchor, GameBase::instance->size);
			}
			trans() = SimpleAffineTransform::MakePosScaleAnchorSize(pos, scale, anchor * size).MakeConcat(parent->trans());
		}
		else {
			trans().PosScaleAnchorSize(position, scale, anchor * size);
		}

		worldMaxXY = trans()(size);
		worldSize = worldMaxXY - worldMinXY;

		TransUpdate();
		InvalidateViewDrawList();
	}

	bool Node::IsVisible() const {
		if (!IsShown()) return false;
		if (scissor && !IsIntersect_BoxBoxF(worldMinXY, worldMaxXY, scissor->worldMinXY, scissor->worldMaxXY)) return false;
		if (inParentArea && parent) return IsIntersect_BoxBoxF(worldMinXY, worldMaxXY, parent->worldMinXY, parent->worldMaxXY);
		return IsIntersect_BoxBoxF(worldMinXY, worldMaxXY, GameBase::instance->worldMinXY, GameBase::instance->worldMaxXY);
	}

	bool Node::IsCulledInTree() const {
		for (auto node = this; node; node = node->parent.TryGetPointer()) {
			if (node->culled) return true;
		}
		return false;
	}

	bool Node::PosInArea(XY pos_) const {
		if (!PosInScissor(pos_)) return false;
		return IsIntersect_BoxPointF(worldMinXY, worldMaxXY, pos_);
	}

	bool Node::PosInScissor(XY pos_) const {
		for (auto scope = scissor.TryGetPointer(); scope;) {
			if (!IsIntersect_BoxPointF(scope->worldMinXY, scope->worldMaxXY, pos_)) return false;
			auto next = scope->scissor.TryGetPointer();
			if (next == scope) break;
			scope = next;
		}
		return true;
	}

	bool Node::Owns(Node const* node_) const {
		for (; node_; node_ = node_->parent.TryGetPointer()) {
			if (node_ == this) return true;
		}
		return false;
	}

	// for update
	void Node::FillTransRecursive() {
		FillTrans();
		for (auto& c : children) {
			c->FillTransRecursive();
		}
	};

	void Node::SetVisibleRecursive(bool visible_) {
		if (visible != visible_) InvalidateViewDrawList();
		visible = visible_;
		for (auto& c : children) {
			c->SetVisibleRecursive(visible_);
		}
	}

	void Node::SetEnabledRecursive(bool enabled_) {
		enabled = enabled_;
		for (auto& c : children) {
			c->SetEnabledRecursive(enabled_);
		}
	}

	void Node::SetAlphaRecursive(float alpha_) {
		alpha = alpha_;
		for (auto& c : children) {
			c->SetAlphaRecursive(alpha_);
		}
	}

	void Node::SetScissorRecursive(Weak<Node> scissor_) {
		InvalidateViewDrawList();
		scissor = scissor_;
		InvalidateViewDrawList();
		for (auto& c : children) {
			// Reparenting a subtree must preserve its nested clipping scopes.
			if (c->scissor.TryGetPointer() != this) c->SetScissorRecursive(scissor_);
		}
	}

	Node& Node::Init(int64_t z_, XY position_, XY anchor_, XY scale_, XY size_) {
		return InitDerived<Node>(z_, position_, anchor_, scale_, size_);
	}

	// for ui root node only
	Node& Node::InitRoot(XY scale_) {
		typeId = Node::cTypeId;
		isUIRoot = true;
		return Init(0, 0, 0, scale_);
	}
	Node& Node::InitRoot() {
		return InitRoot(GameBase::instance->scale);
	}

	void Node::SetToUIHandler(bool handle) {
		auto& h = GameBase::instance->uiHandler;
		if (handle) {
			h = WeakFromThis((MouseEventHandlerNode*)this);
		}
		else {
			if ((Node*)h.TryGetPointer() == this) {
				h.Reset();
			}
		}
	}

	void Node::SwapRemove() {
		assert(parent);
		assert(parent->children[indexAtParentChildren].pointer == this);
		InvalidateViewDrawList();
		auto i = parent->children.Back()->indexAtParentChildren = indexAtParentChildren;
		indexAtParentChildren = -1;
		auto p = parent.GetPointer();
		parent.Reset();
		p->children.SwapRemoveAt(i);
	}

	void Node::Clear() {
		for (auto i = children.len - 1; i >= 0; --i) {
			children[i]->SwapRemove();
		}
	}

	void Node::FindTopESCHandler(Node*& out, int64_t& minZ) {
		if (!IsShown() || !enabled) return;
		if (escHandler && (z > minZ || (!out && z == minZ))) {
			out = this;
			minZ = z;
		}
		for (auto& c : children) {
			c->FindTopESCHandler(out, minZ);
		}
	}

	// Recursively find the ESC handler with the highest z.
	// null: not found
	Node* Node::FindTopESCHandler() {
		Node* n{};
		auto minZ = std::numeric_limits<int64_t>::min();
		FindTopESCHandler(n, minZ);
		return n;
	}

	void Node::HandleESC() {
		SwapRemove();
	}

	void Node::TryRegisterAutoUpdate() {
		auto& c = GameBase::instance->uiAutoUpdates;
		auto w = WeakFromThis(this);
		int32_t emptyIndex{ -1 };
		for (int32_t i = 0, e = c.len; i < e; ++i) {
			if (c[i].h == w.h) return;
			if (emptyIndex == -1 && !c[i]) emptyIndex = i;
		}
		if (emptyIndex != -1) c[emptyIndex] = std::move(w);
		else c.Emplace(std::move(w));
	}

	void Node::TryRegisterLayoutUpdate() {
		auto& updates = GameBase::instance->uiLayoutUpdates;
		auto weak = WeakFromThis(this);
		int32_t emptyIndex{ -1 };
		for (int32_t i = 0; i < updates.len; ++i) {
			if (updates[i].h == weak.h) return;
			if (emptyIndex == -1 && !updates[i]) emptyIndex = i;
		}
		if (emptyIndex == -1) updates.Emplace(std::move(weak));
		else updates[emptyIndex] = std::move(weak);
	}


	void Node::Resize(XY scale_) {
		scale = scale_;
		FillTransRecursive();
	}

	void Node::Resize(XY position_, XY scale_) {
		position = position_;
		scale = scale_;
		FillTransRecursive();
	}

	Node* Node::FindByTypeId(uint32_t typeId_) {
		if (this->typeId == typeId_) return this;
		for (int32_t i = 0; i < children.len; ++i) {
			if (children[i]->typeId == typeId_) {
				return children[i].pointer;
			}
		}
		return {};
	}





	bool MouseEventHandlerNode::MousePosInArea() const {
		return PosInArea(GameBase::instance->mousePos);
	}

	void MouseEventHandlerNode::TransUpdate() {
		auto& g = GameBase::instance->uiGrid;
		FromTo<XY> aabb{ worldMinXY, worldMaxXY };

		if (g.TryLimitAABB(aabb)) {
			if (indexAtUiGrid != -1) {
				g.Update(indexAtUiGrid, aabb);
			}
			else {
				indexAtUiGrid = g.Add(aabb, this);
			}
		}
		else {
			if (indexAtUiGrid != -1) {
				g.Remove(indexAtUiGrid);
				indexAtUiGrid = -1;
			}
		}
	}

	MouseEventHandlerNode::~MouseEventHandlerNode() {
		if (indexAtUiGrid != -1) {
			GameBase::instance->uiGrid.Remove(indexAtUiGrid);
			indexAtUiGrid = -1;
		}
	}





	void FillZNodes(List<ZNode>& zns, Node* n, bool skipScissorContent) {
		assert(n);
		if (!n->IsShown()) return;
		if (skipScissorContent) {
			if (n->scissor && n->scissor == n->parent) return;
		}
		if ((n->size.x > 0.f || n->size.y > 0.f) && n->IsVisible()) {
			zns.Emplace(n->z, n);
		}
		for (auto& c : n->children) {
			FillZNodes(zns, c);
		}
	}

	void OrderByZDrawAndClear(List<ZNode>& zns) {
		std::sort(zns.buf, zns.buf + zns.len, ZNode::LessThanComparer);	// Draw nodes with smaller z values first.
#define XX_ENABLE_DRAWCALL_PROFILE 0
#if XX_ENABLE_DRAWCALL_PROFILE
		int i = 0;
		auto& dc = GameBase::instance->drawCall;
		auto lastTex = GameBase::instance->shaderQuad.lastTexture;
		auto& currTex = GameBase::instance->shaderQuad.lastTexture;
#endif
		for (auto& zn : zns) {
			zn->Draw();
#if XX_ENABLE_DRAWCALL_PROFILE
			if (currTex != lastTex) {
				xx::CoutN(dc, " i = ", i);
			}
			i++;
#endif
		}
		zns.Clear();
	}

}
