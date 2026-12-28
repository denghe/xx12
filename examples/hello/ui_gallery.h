#pragma once
#include "pch.h"

namespace gallery {
	using Color = xx::RGBA8;
	using Node = xx::Node;
	using Font = xx::Shared<xx::BMFont>;

	enum class Page { Basic, Views, Windows, Settings };
	enum Theme : int { Orbit, Alpine, Arcade, Bloom, Forge, Tide, Realm, Vector, Loot };
	void CaptureNext();
	xx::Frame Resource(wchar_t const* name, xx::TextureFilter filter = xx::TextureFilter::Linear);
	// ui/icons.png, 8 columns of 64 px cells
	enum class Icon {
		Layers, Sliders, Grid, Windows, Back, Console, Code, Reset,
		Pointer, Text, List, CheckBox, Rows, Picker, Star, Badge,
		Dot, Check, Pulse, Plus, Chevron, Mountain, Planet, Alien,
		Blossom, Gear, Sailboat, Crown, Ship, Heart, Gem, Coin,
		Headphones, Sound, Muted, Accessibility, Monitor, Gamepad, TV, Keyboard
	};

	struct Palette {
		std::string_view name;
		wchar_t const* art;
		wchar_t const* face;
		Icon icon;
		Color canvas, panel, field, edge, divider, ink, muted, accent, onAccent, second, highlight;
		float panelRadius, radius, stroke;
		Color shadow;
		bool light{};
	};

	// Decorative geometry has no input registration. Containers supply local coordinates.
	struct Box : Node {
		float radius{}, stroke{};
		Color fill{}, edge{};
		void TransUpdate() override;
		void Draw() override;
	private:
		float worldRadius{}, worldStroke{};
	};

	Box& Rect(Node& parent, XY origin, XY size, Color fill, float radius = 0, float stroke = 0, Color edge = {});
	xx::Label& Text(Node& parent, XY pos, float size, std::string_view text, Color color,
		XY anchor = { 0, .5f }, Font const& font = {});
	xx::Image& Image(Node& parent, XY pos, XY size, xx::Frame frame, Color tint = xx::RGBA8_White);

	struct Gallery : xx::SceneBase {
		void Init();
		void Update() override;
		void OnResize(bool modeChanged) override;

	protected:
		int theme{ -1 };
		Palette p{};
		Font heading, mono;
		xx::Frame art, icons;
		xx::UIDefaults skin;
		xx::LabelButtonDefaults primary, secondary, quiet;
		bool IsGameSkin() const { return theme >= Realm && theme <= Loot; }
		// Scene examples share one default data set, followed by Realm, Vector and Loot.
		template<typename T>
		T const& Sample(T const (&data)[4]) const {
			return data[IsGameSkin() ? 1 + theme - Realm : 0];
		}
		virtual void Build() = 0;
		void Rebuild();
		void Header(Page page);
		xx::Frame Symbol(Icon icon) const;
		xx::Image& Glyph(Node& parent, XY center, float size, Icon icon, Color color);
		Box& Panel(Node& parent, XY pos, XY size);
		Box& Panel(XY pos, XY size) { return Panel(*ui, pos, size); }
		void Section(Node& parent, XY pos, Icon icon, std::string_view name);
		xx::LabelButton& Button(Node& parent, XY origin, XY size, std::string_view caption,
			xx::LabelButtonDefaults const& style, float fontSize = 17);
		xx::Slider& Slider(Node& parent, XY origin, float width, double value, Color color);
	private:
		xx::Frame gameSkins, gameCanvas;
		void MakeSkin();
		void Center();
	};
}
