#ifndef PATCH_H_INCLUDED
#define PATCH_H_INCLUDED

#include "defines.h"
#include "fx_instance.h"
#include "fx_types.h"
#include "global_params.h"
#include "modulator.h"
#include "oscillator.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace fmpire
{

// One effect of the chain. The parameters are plain data that is copied with
// the patch; the instance (the effect's memory) is shared between patches, so
// it keeps ringing when a knob changes. Only the audio thread runs it; the
// state side just keeps it alive.
struct FxSlot
{
	uint8_t id = 0;
	FxType type = FxType::FILTER;
	bool enabled = true;
	std::array<float, FMPIRE_FX_MAX_PARAMS> values{};
	std::shared_ptr<FxInstance> instance;
};

// Everything the audio thread reads to make sound, apart from the note and
// modulation playback state that lives in the voices: the oscillators, the
// modulators, the routes and the effect chain. It is built completely on a
// state thread and handed to the audio thread through a TripleBuffer, which
// only ever reads it.
struct Patch
{
	std::array<Oscillator, FMPIRE_OSC_COUNT> oscillators;

	// indexed by modulator id / route slot; unused ids and slots are disabled
	// modulators / inactive routes
	std::vector<Modulator> modulators;
	std::vector<ModRoute> routes;

	// the effects in the order they process the signal
	std::vector<FxSlot> fx_slots;

	// the base values of the global settings
	GlobalSettings globals;
};

} // namespace fmpire

#endif // PATCH_H_INCLUDED
