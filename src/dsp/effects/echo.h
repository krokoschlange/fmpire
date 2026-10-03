#ifndef ECHO_EFFECT_H_INCLUDED
#define ECHO_EFFECT_H_INCLUDED

#include "fx_instance.h"

#include <memory>

namespace fmpire
{

// Stereo delay with feedback filters, optional ping pong and tempo sync.
std::unique_ptr<EffectProcessor> make_echo_effect(const double sample_rate);

} // namespace fmpire

#endif // ECHO_EFFECT_H_INCLUDED
