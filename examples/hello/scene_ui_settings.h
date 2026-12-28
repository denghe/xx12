#pragma once
#include "ui_gallery.h"
#include <span>

struct SceneUISettings : gallery::Gallery {
	struct Channel {
		double level, unmuted;
	};
	struct Options {
		Channel master{ 1, 1 }, music{ .7, .7 }, effects{ .85, .85 };
		double shake{ .4 }, brightness{ .5 }, deadZone{ .15 };
		int mode{}, resolution{ 3 }, frameLimit{ 2 }, renderer{}, crt{}, layout{};
		bool muteInBackground{ true }, damage{ true }, pauseOnBlur{ true };
		bool vsync{ true }, showFPS{ true }, bezel{}, halftone{};
		bool secondaryFire{ true }, autoFrenzy{}, hints{ true }, vibration{ true };
	};
	enum class Dialog { Keys, Gamepad, Clear, Credits };

	SceneUISettings();
	void Build() override;
	void Update() override;
	void OnResize(bool modeChanged) override;
	bool Dismiss();

private:
	Options options;
	bool defaultsPending{}, justApplied{};
	xx::Weak<xx::LabelButton> apply;
	xx::Weak<xx::Node> dialog;
	xx::Weak<gallery::Box> shade;
	xx::Frame patterns;
	xx::Weak<xx::Button> preview;
	xx::Weak<xx::Image> picture, scanlines, dots;
	xx::Weak<gallery::Box> bezel, counter, hint, damage;
	xx::Weak<xx::Label> fps;
	double hitEnd{};

	void Changed();
	void Toggle(xx::Node& group, float y, std::string_view label, bool& value);
	void Level(xx::Node& group, float y, std::string_view label, double& value, double* unmuted = nullptr);
	void Choice(xx::Node& group, float y, std::string_view label, int& value, std::span<std::string_view const> choices);
	void MakePreview(xx::Node& group);
	void RefreshPreview();
	void Show(Dialog which);
};
