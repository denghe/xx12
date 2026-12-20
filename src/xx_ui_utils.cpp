#include "xx_ui_utils.h"
#include "xx_ui_colorpicker.h"

namespace xx {

	S9Cfg MakeRoundedS9(int32_t sz, float radius, float border, RGBA8 fill, RGBA8 stroke) {
		std::vector<RGBA8> pixels(size_t(sz) * size_t(sz));
		auto half = sz * 0.5f;
		auto innerHalf = half - radius;
		auto lerpU8 = [](uint8_t a, uint8_t b, float t) -> uint8_t {
			return uint8_t(std::clamp(a + (b - a) * t + 0.5f, 0.f, 255.f));
		};
		for (int32_t y = 0; y < sz; ++y) {
			for (int32_t x = 0; x < sz; ++x) {
				auto px = std::abs((x + 0.5f) - half) - innerHalf;
				auto py = std::abs((y + 0.5f) - half) - innerHalf;
				auto dx = std::max(px, 0.f);
				auto dy = std::max(py, 0.f);
				auto d = std::sqrt(dx * dx + dy * dy) + std::min(std::max(px, py), 0.f) - radius;
				auto outerA = std::clamp(0.5f - d, 0.f, 1.f);
				auto borderT = border > 0.f ? std::clamp(d + border + 0.5f, 0.f, 1.f) : 0.f;
				RGBA8 c{
					lerpU8(fill.r, stroke.r, borderT),
					lerpU8(fill.g, stroke.g, borderT),
					lerpU8(fill.b, stroke.b, borderT),
					uint8_t(std::clamp(lerpU8(fill.a, stroke.a, borderT) * outerA + 0.5f, 0.f, 255.f))
				};
				// Premultiplied alpha.
				float a = c.a / 255.f;
				c.r = uint8_t(c.r * a + 0.5f);
				c.g = uint8_t(c.g * a + 0.5f);
				c.b = uint8_t(c.b * a + 0.5f);
				pixels[size_t(y) * size_t(sz) + size_t(x)] = c;
			}
		}
		S9Cfg cfg;
		cfg.frame = MakeShared<Texture>(LoadTexture(pixels.data(), sz, sz, TextureFormat::RGBA8));
		cfg.textureScale = 1.f;
		auto cut = uint16_t(std::ceil(radius + border + 1.f));
		cfg.center = { cut, cut, uint16_t(sz - cut * 2), uint16_t(sz - cut * 2) };
		cfg.color = RGBA8_White;
		return cfg;
	}

	Frame MakeChevronDownFrame(int32_t sz) {
		std::vector<RGBA8> pixels(size_t(sz) * size_t(sz));
		auto distToSeg = [](float px, float py, float ax, float ay, float bx, float by) {
			float abx = bx - ax, aby = by - ay;
			float t = std::clamp(((px - ax) * abx + (py - ay) * aby) / (abx * abx + aby * aby), 0.f, 1.f);
			float dx = px - (ax + abx * t), dy = py - (ay + aby * t);
			return std::sqrt(dx * dx + dy * dy);
		};
		for (int32_t y = 0; y < sz; ++y) {
			for (int32_t x = 0; x < sz; ++x) {
				float px = x + 0.5f, py = y + 0.5f;
				float d1 = distToSeg(px, py, sz * 0.22f, sz * 0.36f, sz * 0.5f, sz * 0.66f);
				float d2 = distToSeg(px, py, sz * 0.5f, sz * 0.66f, sz * 0.78f, sz * 0.36f);
				float a = std::clamp(1.35f - std::min(d1, d2), 0.f, 1.f);
				uint8_t v = uint8_t(a * 255.f + 0.5f);
				pixels[size_t(y) * size_t(sz) + size_t(x)] = { v, v, v, v };
			}
		}
		Frame frame;
		frame = MakeShared<Texture>(LoadTexture(pixels.data(), sz, sz, TextureFormat::RGBA8));
		return frame;
	}

	ColorPickerFrames GetColorPickerFrames() {
		constexpr int32_t cRampSize{ 256 };
		ColorPickerFrames rtv;

		uint8_t white[4]{ 255, 255, 255, 255 };
		rtv.white = MakeShared<Texture>(LoadTexture(white, 1, 1, TextureFormat::RGBA8));

		// Premultiplied white with an alpha ramp; the quad shader multiplies
		// the tint with it, so a black tint darkens and a color tint fades in.
		std::vector<uint8_t> rampH(size_t(cRampSize) * 4);
		for (int32_t i = 0; i < cRampSize; ++i) {
			auto a = (uint8_t)i;
			rampH[i * 4 + 0] = rampH[i * 4 + 1] = rampH[i * 4 + 2] = a;
			rampH[i * 4 + 3] = a;
		}
		rtv.rampH = MakeShared<Texture>(LoadTexture(rampH.data(), cRampSize, 1, TextureFormat::RGBA8));
		rtv.rampH.tex->SetParm(TextureFilter::Linear, TextureFilter::Linear, TextureWrap::Clamp, TextureWrap::Clamp);

		// Row 0 is the top of the quad: transparent at the top, opaque at the bottom.
		std::vector<uint8_t> rampV(size_t(cRampSize) * 4);
		for (int32_t i = 0; i < cRampSize; ++i) {
			auto a = (uint8_t)i;
			rampV[i * 4 + 0] = rampV[i * 4 + 1] = rampV[i * 4 + 2] = a;
			rampV[i * 4 + 3] = a;
		}
		rtv.rampV = MakeShared<Texture>(LoadTexture(rampV.data(), 1, cRampSize, TextureFormat::RGBA8));
		rtv.rampV.tex->SetParm(TextureFilter::Linear, TextureFilter::Linear, TextureWrap::Clamp, TextureWrap::Clamp);

		std::vector<uint8_t> hue(size_t(cRampSize) * 4);
		for (int32_t i = 0; i < cRampSize; ++i) {
			auto c = ColorPicker::FromHSV(i / double(cRampSize - 1), 1, 1, 1);
			hue[i * 4 + 0] = c.r;
			hue[i * 4 + 1] = c.g;
			hue[i * 4 + 2] = c.b;
			hue[i * 4 + 3] = 255;
		}
		rtv.hue = MakeShared<Texture>(LoadTexture(hue.data(), cRampSize, 1, TextureFormat::RGBA8));
		rtv.hue.tex->SetParm(TextureFilter::Linear, TextureFilter::Linear, TextureWrap::Clamp, TextureWrap::Clamp);

		// One texel per cell. Shifting the source rect by one column selects the
		// complementary mask so each checker color can have its own opacity.
		constexpr int32_t side = 64;
		RGBA8 checker[side][side + 1];
		for (int32_t y = 0; y < side; ++y) {
			for (int32_t x = 0; x <= side; ++x) {
				checker[y][x] = ((x + y) & 1) ? RGBA8_Zero : RGBA8_White;
			}
		}
		rtv.checker = MakeShared<Texture>(LoadTexture(checker, side + 1, side, TextureFormat::RGBA8));
		return rtv;
	}

	void ColorPickerFrames::BuildChecker(XY pos, XY size, XY scale, float cell, RGBA8 color0, RGBA8 color1, float alpha
		, void* ctx, void (*emit)(void* ctx, Texture* tex, Shader_QuadData const& q)) const {
		cell = std::max(2.f, cell);
		auto whole = (size / cell).As<int32_t>();
		// Nearest texture sampling and rasterized cell edges round differently at
		// half pixels. Only group cells on axes with an integral pixel stride.
		auto stride = scale * cell;
		auto maxCols = checker && stride.x == std::round(stride.x) ? checker.uvRect.w - 1 : 1;
		auto maxRows = checker && stride.y == std::round(stride.y) ? int(checker.uvRect.h) : 1;
		auto tiled = checker && checker.uvRect.w >= 2 && checker.uvRect.h && (maxCols > 1 || maxRows > 1);
		if (!tiled) maxCols = maxRows = 1;
		RGBA8 colors[]{ Premultiply(color0, alpha), Premultiply(color1, alpha) };
		// Draw complete cells together. Stretch a single texel over a partial edge.
		for (int32_t row = 0; row * cell < size.y;) {
			auto rows = std::clamp(whole.y - row, 1, maxRows);
			for (int32_t col = 0; col * cell < size.x;) {
				auto cols = std::clamp(whole.x - col, 1, maxCols);
				auto offset = XY{ col, row } * cell;
				auto extent = XY{ std::min(cols * cell, size.x - offset.x), std::min(rows * cell, size.y - offset.y) };
				auto origin = pos + offset * scale;
				if (!tiled) {
					Shader_QuadData d;
					d.Fill(white.uvRect, origin, extent * scale / white.Size(), 0, colors[(row + col) & 1]);
					emit(ctx, white.tex, d);
				} else {
					auto uv = checker.uvRect;
					uv.w = (uint16_t)cols;
					uv.h = (uint16_t)rows;
					auto step = extent * scale / XY{ cols, rows };
					// Texture rows start at the top, local rows at the bottom.
					auto first = (row + col + rows - 1) & 1;
					Shader_QuadData d;
					d.Fill(uv, origin, step, 0, colors[first]);
					emit(ctx, checker.tex, d);
					++uv.x;
					d.Fill(uv, origin, step, 0, colors[1 - first]);
					emit(ctx, checker.tex, d);
				}
				col += cols;
			}
			row += rows;
		}
	}

	void ColorPickerFrames::DrawChecker(XY pos, XY size, XY scale, float cell, RGBA8 color0, RGBA8 color1, float alpha) const {
		auto& q = GameBase::instance->Quad();
		BuildChecker(pos, size, scale, cell, color0, color1, alpha, &q, [](void* ctx, Texture* tex, Shader_QuadData const& d) {
			*static_cast<Shader_Quad*>(ctx)->Alloc(tex, 1, QuadMode::Normal, QuadAnchorMode::TopLeft) = d;
		});
	}

}
