#ifndef VOICE_H_INCLUDED
#define VOICE_H_INCLUDED

#include "defines.h"
#include "lfo_clock.h"
#include "mod_source.h"
#include "modulator.h"
#include "modulator_voice.h"
#include "noise.h"
#include "oscillator.h"
#include "patch.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <random>
#include <vector>

namespace fmpire
{

class OscillatorVoice
{
public:
	OscillatorVoice();
	virtual ~OscillatorVoice() noexcept;

	// The oscillator of the current patch this voice plays.
	void set_oscillator(const Oscillator* const osc)
	{
		oscillator = osc;
		// the rows point into the wavetable of the previous patch
		row_valid = false;
	}

	void init(std::default_random_engine& rand,
			  const int note,
			  const float rate);

	// The factor on the frequency while the voice glides (portamento).
	void set_pitch_factor(const float factor) { pitch_factor = factor; }

	// Plays another note from now on, without touching the phase.
	void set_note(const int new_note)
	{
		base_frequency = 440.0f * std::exp2f((float) (new_note - 69) / 12.0f);
	}

	// The output of this oscillator (one unison voice, before volume and pan,
	// but including the cross modulation it receives) that other oscillators
	// use as their modulator.
	inline float get_osc_value() const
	{
		return is_active() ? last_sample : 0.0f;
	}

	void calculate_unison_parameters();

	// What the other oscillators of the voice do to this one in one sample.
	struct CrossModulation
	{
		float gain = 1.0f;      // AM and RM
		float frequency = 1.0f; // FM: factor on the frequency
		float phase = 0.0f;     // PM: added to the phase, in cycles
	};

	// Once per block, before the routes are applied: finds the matrix cells
	// (type, modulator) that can be non-zero, i.e. those with a base depth or
	// a route, so an unused matrix costs nothing.
	void begin_block();
	void enable_cross_modulation(const size_t type, const size_t modulator);

	// Per sample: combines the outputs of the modulating oscillators.
	CrossModulation calculate_cross_modulation(
		const std::array<OscillatorVoice, FMPIRE_OSC_COUNT>& voices) const;

	void run_one_sample(float& left,
						float& right,
						const CrossModulation& cross);

	// Copies the base values (the knobs) from the oscillator, e.g. after they
	// changed while the note is playing.
	void refresh_base_values();

	inline bool is_active() const { return oscillator->params.active; }

	inline void clear_modulation()
	{
		mod_offsets.fill(0.0f);
		for (size_t entry = 0; entry < matrix_entry_count; entry++)
		{
			matrix_entries[entry].offset = 0.0f;
		}
	}

	inline void add_modulation(const TargetType target, const float value)
	{
		mod_offsets[static_cast<size_t>(target)] += value;
	}

	// What the routes added to `target` / a cross modulation depth in the
	// last sample.
	inline float get_modulation(const TargetType target) const
	{
		return mod_offsets[static_cast<size_t>(target)];
	}

	inline float get_cross_modulation(const size_t type,
									  const size_t modulator) const
	{
		const uint8_t entry =
			matrix_entry_index[type * FMPIRE_OSC_COUNT + modulator];
		return entry != no_entry ? matrix_entries[entry].offset : 0.0f;
	}

	// Modulation of the depth of `type` for modulator oscillator `modulator`;
	// only cells found by begin_block()/enable_cross_modulation() are used.
	inline void add_cross_modulation(const size_t type,
									 const size_t modulator,
									 const float value)
	{
		const uint8_t entry =
			matrix_entry_index[type * FMPIRE_OSC_COUNT + modulator];
		if (entry != no_entry)
		{
			matrix_entries[entry].offset += value;
		}
	}

private:
	const Oscillator* oscillator;
	float samplerate;
	size_t last_unison_size;
	float last_sample;

	std::array<float, FMPIRE_MAX_UNISON_AMOUNT> unison_phases;
	std::array<float, FMPIRE_MAX_UNISON_AMOUNT> unison_detunes;
	std::array<float, FMPIRE_MAX_UNISON_AMOUNT> unison_pans;
	size_t reference_index;

	// What run_one_sample derives from the parameters. The parameters only
	// change from time to time (a knob, a slow modulation), so these are
	// recomputed when the value they depend on is different from the one they
	// were computed for, instead of with trigonometry and exponentials for
	// every unison voice in every sample.
	float inv_samplerate;
	// turns a phase increment into the ratio Wavetable::band() wants
	float inv_highest_harmonic;
	// the wavetable rows of `cached_row_position`, valid within one patch
	bool row_valid;
	float cached_row_position;
	Wavetable::Row cached_row;
	// the left/right gain of each unison voice for `cached_spread`
	bool pan_valid;
	float cached_spread;
	std::array<float, FMPIRE_MAX_UNISON_AMOUNT> pan_left;
	std::array<float, FMPIRE_MAX_UNISON_AMOUNT> pan_right;
	// the frequency factor of each unison voice for `cached_unison_detune`
	bool ratio_valid;
	float cached_unison_detune;
	std::array<float, FMPIRE_MAX_UNISON_AMOUNT> unison_ratio;
	float max_unison_ratio; // of those, for the choice of the table level
	// the frequency factor of the detune and the note shift
	bool detune_valid;
	float cached_detune;
	float detune_factor;

	// noise mode: one noise stream per unison voice, from one random generator
	NoiseSource noise_source;
	std::array<NoiseColor, FMPIRE_MAX_UNISON_AMOUNT> noise_colors;


	float base_frequency;
	// the frequency factor of the voice's glide (1 when it isn't gliding)
	float pitch_factor;

	// Base values (the knobs). Modulation is added on top in run_one_sample.
	float volume;
	float wavetable_position;
	float detune;
	float pan;
	int note_shift;

	float unison_detune;
	float unison_spread;

	// indexed by the oscillator TargetTypes
	std::array<float, osc_target_count> mod_offsets;

	// The matrix cells that are in use this block, with the modulation their
	// routes added in the current sample.
	struct MatrixEntry
	{
		uint8_t type;
		uint8_t modulator;
		float offset;
	};

	static constexpr uint8_t no_entry = 255;

	std::array<MatrixEntry, matrix_type_count * FMPIRE_OSC_COUNT>
		matrix_entries;
	size_t matrix_entry_count;
	std::array<uint8_t, matrix_type_count * FMPIRE_OSC_COUNT>
		matrix_entry_index;
};

class Voice
{
public:
	struct VoiceEndedCallback
	{
		virtual void on_voice_ended(Voice* const voice) = 0;
	};

	Voice(GlobalSources& global_sources, VoiceEndedCallback* ended_cb);
	Voice(const Voice& voice);
	virtual ~Voice() noexcept;

	void start(const size_t offset,
			   const int note_idx,
			   const float vol,
			   const float rate,
			   const float bpm);

	// Portamento: the voice goes on playing as `new_note` (same envelopes,
	// nothing restarts), moving there from its current pitch linearly (in
	// notes) in `glide_seconds`.
	void glide_to(const int new_note,
				  const float glide_seconds,
				  const float rate);
	void stop(const size_t delay);
	void kill();

	void run(float** inout,
			 size_t count,
			 const float bpm,
			 const LfoClock& lfo_clock);

	// Audio thread, before anything else in a block: the patch to play from
	// now on. Grows the per-modulator playback state if the patch has more
	// modulators than any patch before (the only allocation on the audio
	// thread).
	void set_patch(const Patch& new_patch);

	inline void set_poly_pressure(const float pressure)
	{
		sources.poly_pressure = pressure;
	}

	bool is_active() const;
	int get_note() const;

	// The pitch in notes right now: the note plus what is left of its glide.
	float get_pitch() const { return static_cast<float>(note) + glide_offset; }

	// True once the key was let go (the voice may still be playing its tail).
	bool is_stopping() const { return stop_voice; }

	size_t get_age() const { return age; }

	// The offset the routes added to a target in the last sample (in knob
	// units, before clamping); for showing the modulation in the UI.
	float get_modulation_offset(const TargetType target,
								const size_t target_object) const;

	// The playhead of modulator `id` on its curve, or -1 if it isn't playing
	// in this voice.
	float get_playhead(const size_t id) const;

private:
	bool active;
	const Patch* patch;
	GlobalSources& globals;
	std::array<OscillatorVoice, FMPIRE_OSC_COUNT> oscillator_voices;
	std::vector<ModulatorVoice> modulator_voices;
	// scratch space of calculate_tail, one flag per modulator
	std::vector<uint8_t> tail_relevant;
	bool modulators_released;
	VoiceSources sources;
	float samplerate;
	std::default_random_engine rand;

	size_t delay;
	bool stop_voice;
	size_t stop_delay;
	// samples the voice keeps sounding after note off, and the length of the
	// fade-out at the end of that time
	size_t death_time;
	size_t fade_length;
	VoiceEndedCallback* const ended_callback;

	size_t age;
	int note;

	// Portamento: how far (in notes) the voice still is from its pitch, and by
	// how much that shrinks per sample.
	float glide_offset;
	float glide_step;
	float volume;

	// How long the voice has to keep going after note off: the release of the
	// envelopes that shape the loudness, i.e. that (also through other
	// modulators) modulate the volume of an active oscillator. Envelopes that
	// only shape something else don't keep a note alive.
	size_t calculate_tail(const float bpm, const float rate);

	void apply_routes(const size_t mod_count, const size_t route_count);
	bool read_source(const SourceId& source, float& value, float& gain) const;
};

} // namespace fmpire

#endif // VOICE_H_INCLUDED
