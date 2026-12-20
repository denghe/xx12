#include "xx_gamebase.h"

namespace xx {

void Shader_QuadEx::Draw(Texture* texture, UVRect rect_, XY pos_, XY anchor_, XY scale_, XY tiling_, XY offset_, float radians_, float colorMult_, RGBA8 color_) {
    GameBase::instance->Quad().DrawEx(texture, rect_, pos_, anchor_, scale_, tiling_, offset_, radians_, colorMult_, color_);
}

void Shader_QuadEx::DrawFrame(Frame& frame_, XY pos_, XY scale_, XY tiling_, XY offset_, float radians_, float colorMult_, RGBA8 color_) {
    GameBase::instance->Quad().DrawEx(frame_.tex.pointer, frame_, pos_, frame_.anchor, scale_, tiling_, offset_, radians_, colorMult_, color_);
}

}
