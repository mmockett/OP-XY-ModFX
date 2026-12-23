#pragma once
#include <opxy_generated/chroma/parameters.hpp>

namespace chroma {
// Both the smoothed words and the display state follow the saved order.
constexpr opxy::u32 kCharacterAmount = static_cast<opxy::u32>(params::Id::Character);
constexpr opxy::u32 kMovementAmount = static_cast<opxy::u32>(params::Id::Movement);
constexpr opxy::u32 kDiffusionAmount = static_cast<opxy::u32>(params::Id::Diffuse);
constexpr opxy::u32 kTextureAmount = static_cast<opxy::u32>(params::Id::Texture);
constexpr opxy::u32 kTilt = static_cast<opxy::u32>(params::Id::Tilt);
constexpr opxy::u32 kRate = static_cast<opxy::u32>(params::Id::Rate);
constexpr opxy::u32 kTime = static_cast<opxy::u32>(params::Id::Time);
constexpr opxy::u32 kDrift = static_cast<opxy::u32>(params::Id::Drift);
constexpr opxy::u32 kChoices[4] = {
    params::kTable[params::Id::CharacterFx].count, params::kTable[params::Id::MovementFx].count,
    params::kTable[params::Id::DiffuseFx].count, params::kTable[params::Id::TextureFx].count
};
}
