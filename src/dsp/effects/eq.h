#ifndef EQ_EFFECT_H_INCLUDED
#define EQ_EFFECT_H_INCLUDED

#include "fx_instance.h"

#include <memory>

namespace fmpire
{

// Four band equalizer: low shelf, two peaking bands and a high shelf, plus an
// output gain.
std::unique_ptr<EffectProcessor> make_eq_effect(const double sample_rate);

} // namespace fmpire

#endif // EQ_EFFECT_H_INCLUDED
