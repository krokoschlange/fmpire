#ifndef MULTIBAND_EFFECT_H_INCLUDED
#define MULTIBAND_EFFECT_H_INCLUDED

#include "fx_instance.h"

#include <memory>

namespace fmpire
{

// Three band compressor in the style of OTT: every band is compressed
// downwards above a threshold and upwards below another one, so loud and quiet
// parts end up at a similar level. Linkwitz-Riley crossovers, a gain per band.
std::unique_ptr<EffectProcessor> make_multiband_effect(
	const double sample_rate);

} // namespace fmpire

#endif // MULTIBAND_EFFECT_H_INCLUDED
