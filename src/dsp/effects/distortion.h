#ifndef DISTORTION_EFFECT_H_INCLUDED
#define DISTORTION_EFFECT_H_INCLUDED

#include "fx_instance.h"

#include <memory>

namespace fmpire
{

// Waveshaper with a choice of curves, bias for asymmetry, and a tone filter
// after it. No oversampling, so very high drive can alias.
std::unique_ptr<EffectProcessor> make_distortion_effect(
	const double sample_rate);

} // namespace fmpire

#endif // DISTORTION_EFFECT_H_INCLUDED
