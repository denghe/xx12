#pragma once
#include "xx_shader_quad.h"

namespace xx {

	// A standalone nine-slice sprite. `center` is a pixel rectangle relative to
	// frame.uvRect. `size` is the desired unscaled output size (zero uses the
	// frame size); `anchor` is normalized from the top-left corner.
	struct S9 {
		Frame frame;
		XY pos{};
		XY scale{ 1.f };
		XY texScale{ 1.f }; // scales the fixed border pixels
		XY anchor{ 0.5f };
		XY size{};
		UVRect center{};
		float radians{};
		float colorMult{ 1.f };
		RGBA8 color{ RGBA8_White };
		bool cacheValid{};
		std::array<Shader_QuadData, 9> cachedQuads{};

		// Copy drawing inputs without rebuilding cached draw data yet.
		S9& Set(Frame const& frame_, UVRect center_, XY texScale_ = 1.f, RGBA8 color_ = RGBA8_White, float colorMult_ = 1.f);
		// Sync from a node's world bounds/scale/alpha and rebuild cached draw data.
		void SyncNode(XY pos_, XY size_, XY scale_, float alpha_);
		// Rebuild cached draw data after changing any input fields above.
		void Update();
		void Draw() const;
		// Update the cached quad colors directly without calling Update().
		S9& SetColorMult(float colorMult_);
		S9& SetColor(RGBA8 color_);
	};

}
