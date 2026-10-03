#ifndef FX_INSTANCE_H_INCLUDED
#define FX_INSTANCE_H_INCLUDED

#include "defines.h"
#include "dsp_utils.h"
#include "fx_types.h"

#include <array>
#include <cstddef>
#include <memory>

namespace fmpire
{

// What an effect needs to know about the host that is not a parameter.
struct FxContext
{
	float bpm = 120.0f;
};

// One effect algorithm. It owns all its memory (delay lines, filter state,
// ...), allocated in the constructor, so it never allocates while processing.
class EffectProcessor
{
public:
	virtual ~EffectProcessor() = default;

	// Clears everything that rings on (delay lines, filter memory, ...).
	virtual void reset() = 0;

	// How many samples the effect delays the signal by right now, and the most
	// it ever does (for the effects that filter at a higher sample rate); the
	// instance delays the dry signal of the dry/wet blend by the same amount so
	// the two don't phase against each other. Valid after process().
	virtual float latency() const { return 0.0f; }

	virtual float max_latency() const { return 0.0f; }

	// Processes `n` <= FMPIRE_FX_BLOCK samples in place and produces the
	// completely wet signal; the instance does the dry/wet blend. `values` are
	// the current actual parameter values, in the order of the FxTypeInfo.
	virtual void process(float* left,
						 float* right,
						 const size_t n,
						 const float* values,
						 const FxContext& context) = 0;
};

// An effect in the chain together with the state that outlives patch changes:
// the effect's memory, the fade when it is switched on or off and the smoothed
// dry/wet mix. It is created by a state thread, shared with the patches by
// pointer and only run by the audio thread; the state side never touches it
// after publishing it.
class FxInstance
{
public:
	FxInstance(const FxType effect_type,
			   const double sample_rate,
			   std::unique_ptr<EffectProcessor> effect_processor);

	FxType get_type() const { return type; }

	void reset();

	// `enabled` fades the effect in and out so switching it doesn't click; a
	// bypassed effect costs nothing and starts without leftovers when it is
	// enabled again.
	void process(float* left,
				 float* right,
				 size_t n,
				 const bool enabled,
				 const float* values,
				 const FxContext& context);

private:
	void track_silence(const float input_peak, const float output_peak);

	FxType type;
	std::unique_ptr<EffectProcessor> processor;
	int mix_param;

	float fade_step;
	float mix_coefficient;

	bool initialized;
	bool idle;
	float fade;
	float mix;

	// How many blocks in a row both the input and the output of the effect
	// were silent; once that is longer than anything can ring on in an effect
	// (silence_limit), a silent input skips the effect completely.
	size_t silent_blocks;
	size_t silence_limit;

	std::array<float, FMPIRE_FX_BLOCK> dry_left;
	std::array<float, FMPIRE_FX_BLOCK> dry_right;

	// The dry signal, delayed by the latency of the effect for the blend.
	// Only there for effects that have a latency.
	std::unique_ptr<DelayLine> dry_delay_left;
	std::unique_ptr<DelayLine> dry_delay_right;
};

// nullptr for an effect that isn't implemented. Allocates, so only call it
// from a state thread.
std::shared_ptr<FxInstance> make_fx_instance(const FxType type,
											 const double sample_rate);

} // namespace fmpire

#endif // FX_INSTANCE_H_INCLUDED
