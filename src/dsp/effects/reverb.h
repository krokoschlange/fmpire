#ifndef REVERB_EFFECT_H_INCLUDED
#define REVERB_EFFECT_H_INCLUDED

#include "fx_instance.h"

#include <memory>

namespace fmpire
{

// Feedback delay network reverb with input diffusion, damping and a modulated
// tail.
std::unique_ptr<EffectProcessor> make_reverb_effect(const double sample_rate);

} // namespace fmpire

#endif // REVERB_EFFECT_H_INCLUDED
