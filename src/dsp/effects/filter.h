#ifndef FILTER_EFFECT_H_INCLUDED
#define FILTER_EFFECT_H_INCLUDED

#include "fx_instance.h"

#include <memory>

namespace fmpire
{

// Resonant low/band/high pass or notch with 12 or 24 dB per octave and an
// optional saturating drive in front of it.
std::unique_ptr<EffectProcessor> make_filter_effect(const double sample_rate);

} // namespace fmpire

#endif // FILTER_EFFECT_H_INCLUDED
