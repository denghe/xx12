#include "pch.h"
#include "zoo_scene.h"

// Game-over scoldings from the SWF (frame 237): [rnum][level bucket 0..9].
char const* const kGoTexts[3][10] = {
	{
		"よゆうでクビ！",
		"チミ、やるきないでしょ？",
		"じきゅう300円でいい？",
		"さるのほうがマシ。",
		"チミ、このしごとむいてないよ。",
		"ちゃんとメシくってる？",
		"ワシが若いころはもちょっと…",
		"けっこうやるじゃん。",
		"サイコー。",
		"チミが園長。",
	},
	{
		"明日からこなくていいよ。",
		"このでくのぼう！",
		"ムダメシくわせる余裕はないのよ",
		"ファイト！",
		"もっと頭つかってよ。",
		"そんなにイヤなの？この仕事。",
		"ふ〜ん。へぇ〜。ほぉ〜。",
		"やればできるじゃん。",
		"マーベラス。",
		"愛してるよ。",
	},
	{
		"問・題・外。",
		"１から出直し！",
		"もっとすばやく！",
		"おそいおそいおそいおそいよ！",
		"今月の給料はおあずけ！",
		"チミ、視力悪いでしょ？",
		"チミ、まだまだヌルイよ。",
		"チミはワシの次にできる男だ。",
		"ファンタスティック。",
		"ベスト・オップ・ズーキーパー",
	},
};

static void AppendUtf8(std::u32string& out, char const* s) {
	auto p = reinterpret_cast<unsigned char const*>(s);
	while (*p) {
		uint32_t cp = *p;
		int n = 0;
		if (cp < 0x80u) {
			n = 0;
		} else if ((cp >> 5) == 0x6u) {
			cp = ((cp & 0x1Fu) << 6) | (p[1] & 0x3Fu);
			n = 1;
		} else if ((cp >> 4) == 0xEu) {
			cp = ((cp & 0x0Fu) << 12) | ((p[1] & 0x3Fu) << 6) | (p[2] & 0x3Fu);
			n = 2;
		} else {
			cp = ((cp & 0x07u) << 18) | ((p[1] & 0x3Fu) << 12) | ((p[2] & 0x3Fu) << 6) | (p[3] & 0x3Fu);
			n = 3;
		}
		out.push_back(char32_t(cp));
		p += 1 + n;
	}
}

std::u32string BuildZooFontChars() {
	std::u32string out;
	for (uint32_t c = 0x20; c < 0x7F; ++c) out.push_back(char32_t(c));
	AppendUtf8(out, "点・！？。、…〜１");
	for (int r = 0; r < 3; ++r) {
		for (int b = 0; b < 10; ++b) AppendUtf8(out, kGoTexts[r][b]);
	}
	std::sort(out.begin(), out.end());
	out.erase(std::unique(out.begin(), out.end()), out.end());
	return out;
}
