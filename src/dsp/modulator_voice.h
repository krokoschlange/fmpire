#ifndef MODULATOR_VOICE_H_INCLUDED
#define MODULATOR_VOICE_H_INCLUDED

#include "mod_source.h"
#include "mod_types.h"
#include "modulator.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace fmpire
{

// Modulators every owner of playback state (voices, the effect chain) has
// room for from the start; more are added when a patch needs them.
constexpr size_t initial_modulator_capacity = 64;

// Per-voice playback state of one Modulator (LFO or envelope).
class ModulatorVoice
{
public:
	ModulatorVoice();

	void init(const Modulator& mod, const float rate);

	// Advances one sample; updates get_value() / get_gain(). `clock_phase` is
	// the phase of LFOs that don't start with the note (see LfoClock), unused
	// by the others.
	void process(const Modulator& mod, const float bpm, const double clock_phase);

	// Note off: envelopes switch to their release section.
	void release(const Modulator& mod);

	// Curve value (0..1) and the output gain (the modulator's amount).
	inline float get_value() const { return value; }

	inline float get_gain() const { return gain; }

	// The generation of the modulator this state was initialised for.
	inline uint32_t get_generation() const { return generation; }

	inline void clear_modulation()
	{
		amount_offset = 0.0f;
		speed_offset = 0.0f;
	}

	void add_modulation(const TargetType target, const float value);

	// What the routes added to the amount / speed of the modulator.
	float get_modulation(const TargetType target) const;

	// Where the modulator currently is on its curve (0..1): the envelope
	// position or the LFO phase including its phase offset.
	float get_playhead(const Modulator& mod) const;

private:
	uint32_t generation;
	float samplerate;
	float release_decay;

	// envelope position or LFO phase, 0..1
	float position;
	bool released;

	float value;
	float gain;

	// smooths the jump when the release starts from the current level
	float release_offset;

	float amount_offset;
	float speed_offset;

	// The step per sample of the playback, which only changes with the speed
	// modulation and the length (not with every sample).
	bool step_valid;
	float cached_speed_offset;
	float cached_length;
	float cached_step;
};

// Where a route's source gets its value from: the global sources, the
// per-note ones and the playback state of the modulators. The voices and the
// effect chain each have their own.
struct SourceContext
{
	const GlobalSources& globals;
	const VoiceSources& sources;
	const std::vector<Modulator>& modulators;
	const std::vector<ModulatorVoice>& modulator_voices;
};

// The value of the source (0..1) and its gain (the amount of a modulator, 1
// for the others). False if the source doesn't exist or isn't usable.
bool resolve_source(const SourceId& source,
					const SourceContext& context,
					float& value,
					float& gain);

} // namespace fmpire

#endif // MODULATOR_VOICE_H_INCLUDED
