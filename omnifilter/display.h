#pragma once
#include <opxy_generated/omnifilter/parameters.hpp>
#include <opxy/ui/MachineScreen.hpp>
#include <opxy/ui/Drawing.hpp>

namespace omnifilter {
// Nodes: 0 the iris opening, 1 and 2 the blade seams, 3 the scale ring's mark, 4 the focus ring's.
const opxy::u32 kScaleMarkNode = 3, kFocusMarkNode = 4;
// Each control as the screen shows it, easing toward its value; 0 until the first frame.
struct DisplayState { opxy::i32 shown[4]; opxy::u32 ready; };
}
