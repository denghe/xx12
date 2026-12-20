#include "xx_gamebase.h"

namespace xx {

void Shader_QuadOutline::Draw(Texture* texture, UVRect rect_, XY pos_, XY anchor_, XY scale_, float radians_, float colorMult_, RGBA8 color_, RGBA8 outlineColor_, float thicknessPx_) {
    GameBase::instance->Quad().DrawOutline(texture, rect_, pos_, anchor_, scale_, radians_, colorMult_, color_, outlineColor_, thicknessPx_);
}

}
