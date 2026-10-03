#ifndef PHASER_EFFECT_H_INCLUDED
#define PHASER_EFFECT_H_INCLUDED

#include "fx_instance.h"

#include <memory>

namespace fmpire
{

// Phaser with 2-12 allpass stages, feedback and a stereo offset in the sweep.
std::unique_ptr<EffectProcessor> make_phaser_effect(const double sample_rate);

} // namespace fmpire

#endif // PHASER_EFFECT_H_INCLUDED
