#pragma once
#include "xx_bmfont.h"
#include "xx_shader_quad.h"

namespace xx {

	struct BMTextChar {
		Texture* tex;
		UVRect uvRect;
		XY offset;
	};

	struct BMTextQuadRun {
		Texture* tex;
		int32_t offset;
		int32_t count;
	};

	// Standalone single-line bitmap text. Set the font explicitly before laying out text.
	struct BMText {
		Shared<BMFont> bmf;
		float fontSize{ 32.f };
		std::u32string text;

		// Draw-time inputs. The anchor is relative to the layout box, from its bottom left.
		XY pos{};
		XY scale{ 1.f };
		XY anchor{ 0.5f };
		float radians{};
		float colorMult{ 1.f };
		RGBA8 color{ RGBA8_White };

		// Local layout. size uses advances and line height. Bounds enclose the glyph quads.
		XY size{}, glyphMin{}, glyphMax{};
		float baseScale{};
		List<BMTextChar> chars;

		// Precomputed draw quads updated by SyncDraw() (used by DrawCached()).
		List<Shader_QuadData> cachedQuads;
		List<BMTextQuadRun> cachedRuns;
		float cachedAlpha{ 1.f };

		// Stage UTF-8 or UTF-32 input without rebuilding the layout.
		void AssignText(void const* txt_, size_t len_, size_t charLen_);
		template<typename S>
		void AssignText(S const& txt_) {
			AssignText(StrPtr(txt_), StrLen(txt_), sizeof(txt_[0]));
		}

		template<typename S>
		BMText& SetText(S const& txt_) {
			AssignText(txt_);
			Update();
			return *this;
		}

		BMText& SetFont(Shared<BMFont> bmf_);
		BMText& SetFontSize(float fontSize_);
		BMText& SetColor(RGBA8 color_);
		BMText& SetColorMult(float colorMult_);
		template<typename S>
		BMText& SetEx(Shared<BMFont> bmf_, S const& txt_, XY pos_, float fontSize_, RGBA8 color_ = RGBA8_White, XY anchor_ = 0.5f, XY scale_ = 1.f) {
			assert(bmf_);
			assert(fontSize_ > 0);
			bmf = std::move(bmf_);
			fontSize = fontSize_;
			color = color_;
			pos = pos_;
			anchor = anchor_;
			scale = scale_;
			AssignText(txt_);
			Update();
			SyncDraw();
			return *this;
		}
		void Clear();

		// Call after AssignText or direct changes to text, bmf or fontSize.
		void Update();
		// Build cachedQuads / cachedRuns from current pos, scale, anchor, radians, color, colorMult, and alpha_.
		void SyncDraw(float alpha_ = 1.f);
		// Submit precomputed quads with zero per-glyph math.
		void DrawCached() const;
		// Immediate draw (for standalone callers without a Node::TransUpdate pass).
		void Draw(float alpha_ = 1.f) const;

		struct CalcResult {
			float width;
			size_t len;      // Consumed UTF-8 bytes or UTF-32 code units, including a final newline.
			bool lineEnd;    // Newline or width limit reached.
		};

		// Measure one line. Non-positive maxWidth means unlimited. Invalid UTF-8 ends the input.
		template<typename C>
		static CalcResult Calc(float fontSize_, float maxWidth_, C const* txt_, size_t len_, BMFont const& bmf_);

		template<typename S>
		static CalcResult Calc(float fontSize_, float maxWidth_, S const& txt_, BMFont const& bmf_) {
			return Calc(fontSize_, maxWidth_, StrPtr(txt_), StrLen(txt_), bmf_);
		}
	};

}
