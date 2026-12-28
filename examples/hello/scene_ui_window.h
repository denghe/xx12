#pragma once
#include "ui_gallery.h"
#include "inventory.h"

struct SceneUIWindow : gallery::Gallery {
	inventory::Inventory pack;
	enum Pane { Equipment, Backpack, Details, PaneCount };
	struct PanelView {
		xx::Weak<xx::Window> window;
		xx::Weak<xx::Node> body;
	};
	std::array<PanelView, PaneCount> panes;
	xx::Weak<xx::TaskBar> bar;

	void Build() override;
	void Update() override;

private:
	xx::Frame sprites, portrait;
	xx::Weak<xx::Image> dragIcon, detailIcon;
	std::array<xx::Weak<xx::Button>, std::size(inventory::items)> bagSlots;
	bool dirty{}, arrange{}, inspect{};
	xx::Frame Sprite(int id) const;
	void Open(Pane pane);
	void Arrange();
	void Refresh();
	void Select(int id, bool quick);
	void Drop(int id);
	void Slot(xx::Node& parent, XY pos, int id, int emptyIcon = -1);
	void ShowEquipment(xx::Node& body);
	void ShowBag(xx::Node& body);
	void ShowDetails(xx::Node& body);
};
