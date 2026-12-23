#include <opxy_generated/omnifilter/parameters.hpp>
#include <opxy/math/Q31.hpp>
#include <opxy/track_control/TrackControl.hpp>

namespace omnifilter {
// From aux track 12 (CV), Omnifilter's four controls scale each instrument
// track's own cutoff, resonance, attack and release, so the tracks keep their
// differences. Each control's default leaves every track as it is:
// - cutoff multiplies each track's cutoff: 100% leaves it, less closes it;
// - resonance and attack move each track's own toward full: 0% leaves it;
// - release at 50% preserves the track's word. Lower values move the word
//   toward zero. Higher values move it toward full.
// They are overlays, live values only: a track's own settings stay beneath
// them, saved with the project, and come back when the track is given back to cv.
using opxy::i32;
using opxy::u32;
struct ControlState { u32 unused; };
// Full and half scale. A control at 100% reads 32767 << 16 (presets and
// encoders alike), which counts as full, so the defaults change nothing.
const i32 kFull = opxy::q31::maximum, kHalf = kFull / 2 + 1, kTop = 32767 << 16;

inline i32 clamp(i32 v) { return v < 0 ? 0 : v; }
// own scaled by amount (0..full).
inline i32 scaled(i32 own, i32 amount) { return amount >= kTop ? own : opxy::q31::multiply(own, amount); }
// own moved toward full by amount (0..full).
inline i32 toward_full(i32 own, i32 amount) {
    return amount >= kTop ? kFull : own + opxy::q31::multiply(kFull - own, amount);
}
// Scale the release word toward zero or full around its centre.
inline i32 centred(i32 own, i32 amount) {
    if (amount >= kTop) return kFull;
    if (amount < kHalf) return scaled(own, amount * 2);
    return toward_full(own, static_cast<i32>(static_cast<u32>(amount - kHalf) * 2u));
}

inline void control_reset(ControlState& state) { state.unused = 0; }
inline void control(ControlState&, const opxy::track_control::Input& input, opxy::track_control::Overlay& overlay) {
    using namespace opxy::hardware;
    using Parameter = TrackParameter;
    const auto mine = input.track();
    const i32 words[] = {
        input.value(mine, Parameter::EngineControl1), input.value(mine, Parameter::EngineControl2),
        input.value(mine, Parameter::EngineControl3), input.value(mine, Parameter::EngineControl4)
    };
    const params::Values controls{words};
    const i32 cutoff = controls.cutoff().toQ31(), resonance = controls.resonance().toQ31();
    const i32 attack = controls.attack().toQ31(), release = controls.release().toQ31();
    for (u32 number = 1; number <= kInstrumentTracks; ++number) {
        const auto track = InstrumentTrack::fromNumber(number);
        if (!track) continue;
        const auto target = track.value();
        const auto own = [&](Parameter parameter) { return clamp(input.value(target, parameter)); };
        overlay.add(target, Parameter::FilterCutoff, scaled(own(Parameter::FilterCutoff), cutoff));
        overlay.add(target, Parameter::FilterResonance, toward_full(own(Parameter::FilterResonance), resonance));
        overlay.add(target, Parameter::AmpAttack, toward_full(own(Parameter::AmpAttack), attack));
        overlay.add(target, Parameter::AmpRelease, centred(own(Parameter::AmpRelease), release));
    }
}
}
