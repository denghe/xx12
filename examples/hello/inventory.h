#pragma once
#include <algorithm>
#include <array>
#include <string_view>
#include <vector>

namespace inventory {
	enum Kind { Head, Body, Feet, Weapon, Shield, Ring, Supply };
	enum Rarity { Common, Rare, Epic, Legendary };
	enum Filter { All, Gear, Supplies };

	struct Stats {
		int attack{}, defense{}, crit{};
		Stats& operator+=(Stats rhs) {
			attack += rhs.attack;
			defense += rhs.defense;
			crit += rhs.crit;
			return *this;
		}
	};

	struct Item {
		std::string_view name;
		Kind kind;
		Rarity rarity;
		int price;
		Stats stats;
		int hp{}, mp{};
	};

	// IDs are frame indices in inventory.png. Equipment also has a matching portrait layer.
	inline constexpr Item items[]{
		{ "Iron helm",     Head,   Rare,       32, { 0, 5, 0 } },
		{ "Guard plate",   Body,   Rare,       44, { 0, 9, 0 } },
		{ "Trail boots",   Feet,   Common,     18, { 0, 2, 2 } },
		{ "Frost edge",    Weapon, Rare,       48, { 12, 0, 4 } },
		{ "Kite shield",   Shield, Rare,       42, { 0, 8, 0 } },
		{ "Jade band",     Ring,   Epic,       78, { 3, 0, 6 } },

		{ "Sun crown",     Head,   Legendary, 140, { 6, 4, 5 } },
		{ "Scout tunic",   Body,   Rare,       38, { 2, 5, 4 } },
		{ "Wing boots",    Feet,   Epic,       65, { 2, 4, 5 } },
		{ "Emberfang",     Weapon, Legendary, 180, { 28, 0, 2 } },
		{ "Lion guard",    Shield, Epic,       88, { 4, 9, 0 } },
		{ "Ruby signet",   Ring,   Rare,       44, { 7, 0, 0 } },

		{ "Dusk helm",     Head,   Epic,       76, { 0, 8, 4 } },
		{ "Dawn plate",    Body,   Legendary, 145, { 4, 16, 0 } },
		{ "Tide boots",    Feet,   Rare,       40, { 0, 6, 1 } },
		{ "Void axe",      Weapon, Epic,       96, { 19, 0, 8 } },
		{ "Hex ward",      Shield, Epic,       80, { 0, 6, 7 } },
		{ "Night ring",    Ring,   Epic,       70, { 0, 1, 9 } },

		{ "Life flask",    Supply, Common,     12, {}, 40 },
		{ "Mana flask",    Supply, Common,     10, {}, 0, 30 },
		{ "Might tonic",   Supply, Epic,       38, { 3 } },
		{ "Wild apple",    Supply, Common,      5, {}, 15 },
		{ "Roast meat",    Supply, Common,     15, {}, 55 },
		{ "Ironcap",       Supply, Rare,       26, { 0, 2 } }
	};

	struct Inventory {
		static constexpr int capacity = 20, maxHP = 120, maxMP = 80;
		static constexpr int firstSupply = 18;
		std::array<int, Supply> equipped{ 0, 1, 2, 3, 4, 5 };
		std::vector<int> bag{ 9, 18, 6, 8, 15, 12, 7, 19, 11, 10, 21, 16, 13, 20, 14, 17, 22, 23 };
		std::array<int, std::size(items) - firstSupply> supplies{ 4, 3, 2, 5, 2, 3 };
		int hp{ 76 }, mp{ 32 }, gold{ 1240 }, selected{ 9 };
		Stats base{ 15, 4, 3 };
		Filter filter{ All };

		bool Worn(int id) const {
			return id >= 0 && items[id].kind != Supply && equipped[items[id].kind] == id;
		}
		bool Matches(int id) const {
			return filter == All || (items[id].kind == Supply) == (filter == Supplies);
		}
		int Count(int id) const { return items[id].kind == Supply ? supplies[id - firstSupply] : 1; }
		bool InBag(int id) const { return std::find(bag.begin(), bag.end(), id) != bag.end(); }
		Stats Total() const {
			auto stats = base;
			for (int id : equipped) if (id >= 0) stats += items[id].stats;
			return stats;
		}
		void SetFilter(Filter next) {
			filter = next;
			if (selected >= 0 && !Worn(selected) && Matches(selected)) return;
			auto it = std::find_if(bag.begin(), bag.end(), [this](int id) { return Matches(id); });
			selected = it != bag.end() ? *it : -1;
		}
		void Sort() {
			std::sort(bag.begin(), bag.end(), [](int a, int b) {
				if (items[a].rarity != items[b].rarity) return items[a].rarity > items[b].rarity;
				return a < b;
			});
		}
		void Swap(int id, int other) {
			auto a = std::find(bag.begin(), bag.end(), id);
			auto b = std::find(bag.begin(), bag.end(), other);
			if (a == bag.end() || b == bag.end()) return;
			std::iter_swap(a, b);
			selected = id;
		}
		std::string_view Blocked() const {
			if (!Worn(selected) && !InBag(selected)) return "Select an item";
			auto& item = items[selected];
			if (Worn(selected) && bag.size() == capacity) return "Backpack full";
			if (item.hp && hp == maxHP) return "HP full";
			if (item.mp && mp == maxMP) return "MP full";
			return {};
		}
		void Sell() {
			if (!InBag(selected)) return;
			gold += items[selected].price;
			RemoveOne();
		}
		void Apply() {
			if (!Blocked().empty()) return;
			auto& item = items[selected];
			if (item.kind == Supply) {
				hp = std::min(maxHP, hp + item.hp);
				mp = std::min(maxMP, mp + item.mp);
				base += item.stats;
				RemoveOne();
			} else if (Worn(selected)) {
				bag.push_back(selected);
				equipped[item.kind] = -1;
				if (filter == Supplies) filter = All;
			} else {
				// Exchange in place, even at capacity. The selection follows the item.
				auto it = std::find(bag.begin(), bag.end(), selected);
				std::swap(*it, equipped[item.kind]);
				if (*it < 0) bag.erase(it);
			}
		}
	private:
		void RemoveOne() {
			if (items[selected].kind == Supply && --supplies[selected - firstSupply]) return;
			std::erase(bag, selected);
			selected = -1;
		}
	};
}
