#pragma once
#include <opxy/ui/PageHeader.hpp>
#include "controls.h"

namespace chroma {
// The two-page header; each control as the screen shows it, easing toward its
// value; the prism's swing, the rays' waver and the motes' drift; whether the first frame has been drawn.
struct DisplayState {
    opxy::draw::PageHeader header;
    opxy::i32 shown[8];
    opxy::u32 swing, waver, motes;
    opxy::u32 ready;
};
}
