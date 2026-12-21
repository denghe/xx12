#pragma once
#include "pch.h"

// Loaded textures / sounds for the Zookeeper port. File names match assets/img (PNG) & assets/snd (Ogg Opus, 24 kbps).
struct ZooAssets {
	static constexpr int cBtnUp = 0, cBtnOver = 1, cBtnDown = 2;

	std::string dir; // absolute assets dir with trailing '/'
	int missing{};

	// opening / title
	xx::Shared<xx::Texture> robot_logo, title_bg, title_paper, title_logo, title_strip;
	xx::Shared<xx::Texture> btn_start[3], btn_howto[3], btn_story[3], btn_hiscore[3], btn_credit_up;
	// static pages
	xx::Shared<xx::Texture> page_howto1, page_howto2, page_credit;
	xx::Shared<xx::Texture> story[29]; // 1..28
	// game board / HUD
	xx::Shared<xx::Texture> board_bg, game_frame, hud_scorebox, hud_logo, hud_time;
	xx::Shared<xx::Texture> bar_bg, bar_light, bar_red, bar_yellow, pause_active, focus_corners;
	xx::Shared<xx::Texture> hud_sound[3], hud_pause[3], hud_quit[3];
	xx::Shared<xx::Texture> checker_dim[9], checker_col[9]; // 1..8
	xx::Shared<xx::Texture> tiny[10];                        // digit 0..9
	xx::Shared<xx::Texture> tiny_20, tiny_inf, tiny_dash;
	xx::Shared<xx::Texture> face[9][4];                      // [animal 1..8][0=nom 1=sup 2=blink 3=mad]
	xx::Shared<xx::Texture> rays[9];                         // tinted vanish rays per animal 1..8
	xx::Shared<xx::Texture> special_tile, special_vanish;
	xx::Shared<xx::Texture> koma[8];                         // 1..7
	xx::Shared<xx::Texture> pop[10];                         // score popup digit 0..9
	xx::Shared<xx::Texture> lvlup_banner, lvlup_level, lvlup_num[11]; // big 1..10
	xx::Shared<xx::Texture> lvlup_row1, lvlup_row2;
	// overlays
	xx::Shared<xx::Texture> pause_anim[8];                   // 1..7
	xx::Shared<xx::Texture> quit_anim[14];                   // 1..13
	// game over
	xx::Shared<xx::Texture> go_bubble, go_zookeeper, go_boss, go_arm[11]; // arm 1..10
	xx::Shared<xx::Texture> go_retry[3], go_submit[3], go_title[3];
	// digit atlases
	xx::Shared<xx::Texture> digits_white, digits_brown, digits_go;

	// sounds
	xx::Shared<xx::SoundSource> snd_buu, snd_fallSnd, snd_bomsnd, snd_vanish6, snd_vanish3, snd_vanish2, snd_vanish1, snd_notime, snd_spvanish;
	xx::Shared<xx::SoundSource> snd_Snd_opening, snd_select, snd_up4, snd_up3, snd_up2, snd_up1, snd_clearSnd, snd_pyoyon;
	xx::Shared<xx::SoundSource> snd_PIYO3, snd_PIYO2, snd_PIYO1, snd_PIPO2, snd_PIPO1, snd_curtain, snd_click, snd_catch1, snd_catch;
	xx::Shared<xx::SoundSource> snd_fallend, snd_bounce, snd_bepbeep, snd_beep, snd_snd_game;

	bool Load();
	static std::string ResolveDir();

private:
	xx::Shared<xx::Texture> LoadImg(std::string const& name);
	xx::Shared<xx::SoundSource> LoadSnd(std::string const& name);
};
