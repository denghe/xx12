#include "pch.h"
#include "zoo_assets.h"
#include "game.h"
#include <filesystem>

#ifndef ZK_SOURCE_ASSETS_DIR
#define ZK_SOURCE_ASSETS_DIR "assets"
#endif

static bool FileExists(std::filesystem::path const& p) {
	std::error_code ec;
	return std::filesystem::is_regular_file(p, ec);
}

std::string ZooAssets::ResolveDir() {
	std::vector<std::filesystem::path> cands;
	cands.push_back(std::filesystem::current_path() / "assets");
	cands.push_back(std::filesystem::path(ZK_SOURCE_ASSETS_DIR));
	// next to the executable and a few parents up (build/examples/zookeeper_ds/...)
	wchar_t buf[MAX_PATH]{};
	if (GetModuleFileNameW(nullptr, buf, MAX_PATH)) {
		auto d = std::filesystem::path(buf).parent_path();
		for (int i = 0; i < 6 && !d.empty(); ++i) {
			cands.push_back(d / "assets");
			cands.push_back(d / "examples" / "zookeeper_ds" / "assets");
			auto p = d.parent_path();
			if (p == d) break;
			d = p;
		}
	}
	for (auto& c : cands) {
		if (FileExists(c / "img" / "title_bg.png")) {
			auto s = c.lexically_normal().generic_string();
			if (!s.empty() && s.back() != '/') s.push_back('/');
			return s;
		}
	}
	return {};
}

xx::Shared<xx::Texture> ZooAssets::LoadImg(std::string const& name) {
	auto t = gg.LoadTexture(dir + "img/" + name + ".png");
	if (!t) {
		gg.CoutN("Zookeeper: missing image ", name);
		++missing;
	}
	return t;
}

xx::Shared<xx::SoundSource> ZooAssets::LoadSnd(std::string const& name) {
	auto s = gg.LoadSoundSource(dir + "snd/" + name + ".opus");
	if (!s) {
		gg.CoutN("Zookeeper: missing sound ", name);
		++missing;
	}
	return s;
}

bool ZooAssets::Load() {
	dir = ResolveDir();
	if (dir.empty()) {
		gg.CoutN("Zookeeper: cannot find assets directory (assets/img/title_bg.png)");
		return false;
	}
	gg.CoutN("Zookeeper: assets dir = ", dir);

	robot_logo = LoadImg("robot_logo");
	title_bg = LoadImg("title_bg");
	title_paper = LoadImg("title_paper");
	title_logo = LoadImg("title_logo");
	title_strip = LoadImg("title_strip");
	for (int i = 0; i < 3; ++i) {
		static char const* st[] = { "up", "over", "down" };
		btn_start[i] = LoadImg(std::string("btn_start_") + st[i]);
		btn_howto[i] = LoadImg(std::string("btn_howto_") + st[i]);
		btn_story[i] = LoadImg(std::string("btn_story_") + st[i]);
		btn_hiscore[i] = LoadImg(std::string("btn_hiscore_") + st[i]);
		hud_sound[i] = LoadImg(std::string("hud_sound_") + st[i]);
		hud_pause[i] = LoadImg(std::string("hud_pause_") + st[i]);
		hud_quit[i] = LoadImg(std::string("hud_quit_") + st[i]);
		go_retry[i] = LoadImg(std::string("go_retry_") + st[i]);
		go_submit[i] = LoadImg(std::string("go_submit_") + st[i]);
		go_title[i] = LoadImg(std::string("go_title_") + st[i]);
	}
	btn_credit_up = LoadImg("btn_credit_up");

	page_howto1 = LoadImg("page_howto1");
	page_howto2 = LoadImg("page_howto2");
	page_credit = LoadImg("page_credit");
	for (int i = 1; i <= 28; ++i) {
		char nm[32]; std::snprintf(nm, sizeof(nm), "story_%02d", i);
		story[i] = LoadImg(nm);
	}

	board_bg = LoadImg("board_bg");
	game_frame = LoadImg("game_frame");
	hud_scorebox = LoadImg("hud_scorebox");
	hud_logo = LoadImg("hud_logo");
	hud_time = LoadImg("hud_time");
	bar_bg = LoadImg("bar_bg");
	bar_light = LoadImg("bar_light");
	bar_red = LoadImg("bar_red");
	bar_yellow = LoadImg("bar_yellow");
	pause_active = LoadImg("pause_active");
	focus_corners = LoadImg("focus_corners");

	for (int a = 1; a <= 8; ++a) {
		checker_dim[a] = LoadImg("checker_" + std::to_string(a) + "_dim");
		checker_col[a] = LoadImg("checker_" + std::to_string(a) + "_col");
		static char const* ex[] = { "nom", "sup", "blink", "mad" };
		for (int e = 0; e < 4; ++e) face[a][e] = LoadImg("face_" + std::to_string(a) + "_" + ex[e]);
		rays[a] = LoadImg("rays_" + std::to_string(a));
	}
	for (int d = 0; d <= 9; ++d) {
		tiny[d] = LoadImg("tiny_" + std::to_string(d));
		pop[d] = LoadImg("pop_" + std::to_string(d));
	}
	tiny_20 = LoadImg("tiny_20");
	tiny_inf = LoadImg("tiny_inf");
	tiny_dash = LoadImg("tiny_dash");
	special_tile = LoadImg("special_tile");
	special_vanish = LoadImg("special_vanish");
	for (int k = 1; k <= 7; ++k) koma[k] = LoadImg("koma_" + std::to_string(k));

	lvlup_banner = LoadImg("lvlup_banner");
	lvlup_level = LoadImg("lvlup_level");
	for (int i = 1; i <= 10; ++i) lvlup_num[i] = LoadImg("lvlup_num_" + std::to_string(i));
	lvlup_row1 = LoadImg("lvlup_row1");
	lvlup_row2 = LoadImg("lvlup_row2");

	for (int i = 1; i <= 7; ++i) pause_anim[i] = LoadImg("pause_" + std::to_string(i));
	for (int i = 1; i <= 13; ++i) {
		char nm[32]; std::snprintf(nm, sizeof(nm), "quit_%02d", i);
		quit_anim[i] = LoadImg(nm);
	}
	go_bubble = LoadImg("go_bubble");
	go_zookeeper = LoadImg("go_zookeeper");
	go_boss = LoadImg("go_boss");
	for (int i = 1; i <= 10; ++i) {
		char nm[32]; std::snprintf(nm, sizeof(nm), "go_arm_%02d", i);
		go_arm[i] = LoadImg(nm);
	}
	digits_white = LoadImg("digits_white");
	digits_brown = LoadImg("digits_brown");
	digits_go = LoadImg("digits_go");

	snd_buu = LoadSnd("buu");
	snd_fallSnd = LoadSnd("fallSnd");
	snd_bomsnd = LoadSnd("bomsnd");
	snd_vanish6 = LoadSnd("vanish6");
	snd_vanish3 = LoadSnd("vanish3");
	snd_vanish2 = LoadSnd("vanish2");
	snd_vanish1 = LoadSnd("vanish1");
	snd_notime = LoadSnd("notime");
	snd_spvanish = LoadSnd("spvanish");
	snd_Snd_opening = LoadSnd("Snd_opening");
	snd_select = LoadSnd("select");
	snd_up4 = LoadSnd("up4");
	snd_up3 = LoadSnd("up3");
	snd_up2 = LoadSnd("up2");
	snd_up1 = LoadSnd("up1");
	snd_clearSnd = LoadSnd("clearSnd");
	snd_pyoyon = LoadSnd("pyoyon");
	snd_PIYO3 = LoadSnd("PIYO3");
	snd_PIYO2 = LoadSnd("PIYO2");
	snd_PIYO1 = LoadSnd("PIYO1");
	snd_PIPO2 = LoadSnd("PIPO2");
	snd_PIPO1 = LoadSnd("PIPO1");
	snd_curtain = LoadSnd("curtain");
	snd_click = LoadSnd("click");
	snd_catch1 = LoadSnd("catch1");
	snd_catch = LoadSnd("catch");
	snd_fallend = LoadSnd("fallend");
	snd_bounce = LoadSnd("bounce");
	snd_bepbeep = LoadSnd("bepbeep");
	snd_beep = LoadSnd("beep");
	snd_snd_game = LoadSnd("snd_game");

	int sndOk = 0;
	auto chk = [&](xx::Shared<xx::SoundSource> const& s) { if (s && s->Valid()) ++sndOk; };
	chk(snd_buu); chk(snd_fallSnd); chk(snd_bomsnd); chk(snd_vanish6); chk(snd_vanish3); chk(snd_vanish2); chk(snd_vanish1); chk(snd_notime); chk(snd_spvanish);
	chk(snd_Snd_opening); chk(snd_select); chk(snd_up4); chk(snd_up3); chk(snd_up2); chk(snd_up1); chk(snd_clearSnd); chk(snd_pyoyon);
	chk(snd_PIYO3); chk(snd_PIYO2); chk(snd_PIYO1); chk(snd_PIPO2); chk(snd_PIPO1); chk(snd_curtain); chk(snd_click); chk(snd_catch1); chk(snd_catch);
	chk(snd_fallend); chk(snd_bounce); chk(snd_bepbeep); chk(snd_beep); chk(snd_snd_game);
	gg.CoutN("Zookeeper: sound sources valid = ", sndOk, "/31 audioDeviceEnabled=", gg.sound.IsEnabled() ? 1 : 0);
	if (missing) gg.CoutN("Zookeeper: assets missing count = ", missing);
	return missing == 0;
}
