#include "xx_gamebase.h"

namespace xx {

Shader_QuadData* Shader_QuadGray::Alloc(Texture* tex, int32_t num) {
    return GameBase::instance->Quad().Alloc(tex, num, QuadMode::Gray, QuadAnchorMode::Center);
}

void Shader_QuadGray::Draw(Texture* t, UVRect r, XY p, XY a, XY s, float rad, float cp, RGBA8 c) {
    GameBase::instance->Quad().DrawGray(t, r, p, a, s, rad, cp, c);
}

void Shader_QuadGray::DrawFrame(Frame& f, XY p, XY s, float r, float cp, RGBA8 c) {
    GameBase::instance->Quad().DrawFrameGray(f, p, s, r, cp, c);
}

}
