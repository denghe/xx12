#pragma once
#include "xx_gamebase.h"
#include "xx_scenebase.h"
#include "xx_console.h"
#include "xx_rectpacker.h"
#include "xx_ui_label.h"
#include "xx_ui_labelbutton.h"
#include "xx_ui_link.h"
#include "xx_ui_checkbox.h"
#include "xx_ui_textinput.h"
#include "xx_ui_slider.h"
#include "xx_ui_dropdownlist.h"
#include "xx_ui_scrollview.h"
#include "xx_ui_logview.h"
#include "xx_ui_colorpicker.h"
#include "xx_ui_window.h"
using namespace xx::literals;
using XY = xx::XY;
using XYi = xx::XYi;

// Keep the RGB bytes intact for picker inputs and controls that handle alpha separately.
constexpr xx::RGBA8 WithAlpha(xx::RGBA8 rgb, uint8_t alpha) {
	rgb.a = alpha;
	return rgb;
}
