#ifndef CHORUS_EFFECT_H_INCLUDED
#define CHORUS_EFFECT_H_INCLUDED

#include "fx_instance.h"

#include <memory>

namespace fmpire
{

// Chorus with up to four modulated delay voices per channel.
std::unique_ptr<EffectProcessor> make_chorus_effect(const double sample_rate);

} // namespace fmpire

#endif // CHORUS_EFFECT_H_INCLUDED
