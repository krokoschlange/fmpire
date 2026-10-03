#include "voice.h"

#include "modulator.h"
#include "oscillator.h"

#include "utils.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <string.h>

namespace fmpire
{

OscillatorVoice::OscillatorVoice() :
	oscillator(nullptr),
	samplerate(44100.0f),
	last_unison_size(0),
	last_sample(0.0f),
	reference_index(0),
	base_frequency(440.0f),
	pitch_factor(1.0f),
	volume(0.0f),
	wavetable_position(0.0f),
	detune(0.5f),
	pan(0.5f),
	note_shift(0),
	unison_detune(0.0f),
	unison_spread(0.0f),
	matrix_entry_count(0)
{
	matrix_entry_index.fill(no_entry);
	unison_phases.fill(0.0f);
	unison_detunes.fill(0.0f);
	unison_pans.fill(0.5f);
	mod_offsets.fill(0.0f);
}

OscillatorVoice::~OscillatorVoice() noexcept
{
}

void OscillatorVoice::init(std::default_random_engine& rand,
						   const int note,
						   const float rate)
{
	samplerate = rate;

	std::uniform_real_distribution<float> dist(0.0f, 1.0f);
	float r = dist(rand);
	float phase_random = r * oscillator->params.phase_random;
	for (size_t unison_voice = 0; unison_voice < FMPIRE_MAX_UNISON_AMOUNT;
		 unison_voice++)
	{
		float unison_phase_random =
			dist(rand) * oscillator->params.unison_phase_random;
		float phase =
			oscillator->params.phase_offset + phase_random + unison_phase_random;
		phase = std::fmod(phase, 1.0f);
		unison_phases[unison_voice] = phase;
	}

	noise_source.seed(static_cast<uint32_t>(rand()));
	for (NoiseColor& color : noise_colors)
	{
		color.reset();
	}

	base_frequency = 440.0f * std::exp2f((float) (note - 69) / 12.0f);
	pitch_factor = 1.0f;

	last_sample = 0.0f;
	last_unison_size = 0;
	calculate_unison_parameters();

	refresh_base_values();
	clear_modulation();
}

void OscillatorVoice::calculate_unison_parameters()
{
	if (last_unison_size == oscillator->params.unison_size)
	{
		return;
	}
	reference_index = 0;
	float min_detune = 1.0f;
	for (size_t unison_voice = 0; unison_voice < oscillator->params.unison_size;
		 unison_voice++)
	{
		unison_pans[unison_voice] =
			(float) unison_voice / (float) (oscillator->params.unison_size - 1);

		if (oscillator->params.unison_size == 1)
		{
			unison_pans[unison_voice] = 0.5;
		}
		if (unison_voice <= (oscillator->params.unison_size - 1) / 2)
		{
			unison_detunes[unison_voice] = unison_voice * 2;
		}
		else
		{
			unison_detunes[unison_voice] =
				(oscillator->params.unison_size - 1 - unison_voice) * 2 + 1;
		}
		unison_detunes[unison_voice] /= (float) (oscillator->params.unison_size - 1);
		if (oscillator->params.unison_size == 1)
		{
			unison_detunes[unison_voice] = 0.5f;
		}
		unison_detunes[unison_voice] =
			unison_detunes[unison_voice] * 2.0f - 1.0f;

		if (std::fabs(unison_detunes[unison_voice]) < min_detune)
		{
			min_detune = std::fabs(unison_detunes[unison_voice]);
			reference_index = unison_voice;
		}
	}
	last_unison_size = oscillator->params.unison_size;
}

namespace
{
// How far a fully deep modulator sweeps: FM changes the frequency by up to
// this factor, PM shifts the phase by up to this many cycles.
constexpr float fm_range = 4.0f;
constexpr float pm_range = 1.0f;
} // namespace

void OscillatorVoice::begin_block()
{
	matrix_entry_index.fill(no_entry);
	matrix_entry_count = 0;

	for (size_t type = 0; type < matrix_type_count; type++)
	{
		for (size_t modulator = 0; modulator < FMPIRE_OSC_COUNT; modulator++)
		{
			if (oscillator->params.depth[type][modulator] > 0.0f)
			{
				enable_cross_modulation(type, modulator);
			}
		}
	}
}

void OscillatorVoice::enable_cross_modulation(const size_t type,
											  const size_t modulator)
{
	if (type >= matrix_type_count || modulator >= FMPIRE_OSC_COUNT)
	{
		return;
	}

	uint8_t& index = matrix_entry_index[type * FMPIRE_OSC_COUNT + modulator];
	if (index != no_entry)
	{
		return;
	}
	index = static_cast<uint8_t>(matrix_entry_count);
	matrix_entries[matrix_entry_count] = {static_cast<uint8_t>(type),
										  static_cast<uint8_t>(modulator),
										  0.0f};
	matrix_entry_count++;
}

OscillatorVoice::CrossModulation OscillatorVoice::calculate_cross_modulation(
	const std::array<OscillatorVoice, FMPIRE_OSC_COUNT>& voices) const
{
	float gain = 1.0f;
	float frequency_shift = 0.0f;
	float phase = 0.0f;

	for (size_t index = 0; index < matrix_entry_count; index++)
	{
		const MatrixEntry& entry = matrix_entries[index];
		const float depth =
			std::clamp(oscillator->params.depth[entry.type][entry.modulator]
						   + entry.offset,
					   0.0f,
					   1.0f);
		if (depth <= 0.0f)
		{
			continue;
		}

		const float modulator = voices[entry.modulator].get_osc_value();
		switch (entry.type)
		{
		case 0: // AM: between 1 - depth and 1
			gain *= 1.0f + depth * (modulator - 1.0f) * 0.5f;
			break;
		case 1: // FM
			frequency_shift += depth * fm_range * modulator;
			break;
		case 2: // PM
			phase += depth * pm_range * modulator;
			break;
		default: // RM: from the plain signal to the full ring modulation
			gain *= 1.0f + depth * (modulator - 1.0f);
			break;
		}
	}

	CrossModulation cross;
	cross.gain = gain;
	cross.frequency = 1.0f + frequency_shift;
	cross.phase = phase;
	return cross;
}

void OscillatorVoice::run_one_sample(float& left,
									 float& right,
									 const CrossModulation& cross)
{
	auto modulated = [this](const float base, const TargetType target)
	{
		return std::clamp(base + mod_offsets[static_cast<size_t>(target)],
						  0.0f,
						  1.0f);
	};

	const float volume_now = modulated(volume, TargetType::OSC_VOLUME);
	const float wavetable_position_now =
		modulated(wavetable_position, TargetType::OSC_WT_POS);
	const float detune_now = modulated(detune, TargetType::OSC_DETUNE);
	const float pan_now = modulated(pan, TargetType::OSC_PAN);
	const float unison_detune_now =
		modulated(unison_detune, TargetType::OSC_UNISON_DETUNE);
	const float unison_spread_now =
		modulated(unison_spread, TargetType::OSC_UNISON_SPREAD);

	for (size_t unison_voice = 0; unison_voice < oscillator->params.unison_size;
		 unison_voice++)
	{
		float smpl = oscillator->params.noise
					   ? noise_colors[unison_voice].next(oscillator->params.noise_type,
														 noise_source)
					   : oscillator->sample(unison_phases[unison_voice] + cross.phase,
											wavetable_position_now);

		// AM and RM; what other oscillators get to modulate with
		smpl *= cross.gain;
		if (unison_voice == reference_index)
		{
			last_sample = smpl;
		}

		smpl *= volume_now;

		float unison_pan = unison_pans[unison_voice];
		unison_pan = lerp(0.5f, unison_pan, unison_spread_now);
		float left_panned = smpl * cosf(unison_pan * M_PI_2);
		float right_panned = smpl * sinf(unison_pan * M_PI_2);

		if (pan_now < 0.5)
		{
			right_panned *= pan_now * 2.0f;
		}
		else
		{
			left_panned *= (1.0f - pan_now) * 2.0f;
		}
		left += left_panned;
		right += right_panned;

		float uni_det = unison_detunes[unison_voice];
		uni_det *= unison_detune_now / 12.0f;

		float detune_shift =
			-2.0f + 4.0f * detune_now + uni_det + (float) note_shift / 12.0f;
		float detune_factor = std::exp2f(detune_shift);
		float freq =
			base_frequency * pitch_factor * detune_factor * cross.frequency;
		float& phase = unison_phases[unison_voice];
		phase += freq / samplerate;
		phase -= std::floor(phase);
	}
}

void OscillatorVoice::refresh_base_values()
{
	volume = oscillator->params.volume;
	wavetable_position = oscillator->params.wavetable_position;
	detune = oscillator->params.detune;
	pan = oscillator->params.pan;
	note_shift = oscillator->params.note_shift;
	unison_detune = oscillator->params.unison_detune;
	unison_spread = oscillator->params.unison_spread;
}

namespace
{
// Fade-out at the end of a note, after note off.
constexpr float voice_fade_seconds = 0.005f;
} // namespace

Voice::Voice(GlobalSources& global_sources, VoiceEndedCallback* ended_cb) :
	active(false),
	patch(nullptr),
	globals(global_sources),
	modulator_voices(initial_modulator_capacity),
	tail_relevant(initial_modulator_capacity),
	modulators_released(false),
	samplerate(44100.0f),
	rand((size_t) this),
	ended_callback(ended_cb),
	volume(1)
{
	glide_offset = 0.0f;
	glide_step = 0.0f;
}

Voice::Voice(const Voice& voice) :
	active(false),
	patch(nullptr),
	globals(voice.globals),
	modulator_voices(initial_modulator_capacity),
	tail_relevant(initial_modulator_capacity),
	modulators_released(false),
	samplerate(44100.0f),
	rand((size_t) this),
	ended_callback(voice.ended_callback),
	volume(1)
{
	glide_offset = 0.0f;
	glide_step = 0.0f;
}

Voice::~Voice() noexcept
{
}

void Voice::set_patch(const Patch& new_patch)
{
	patch = &new_patch;

	for (size_t index = 0; index < oscillator_voices.size(); index++)
	{
		oscillator_voices[index].set_oscillator(&new_patch.oscillators[index]);
	}

	if (modulator_voices.size() < new_patch.modulators.size())
	{
		modulator_voices.resize(new_patch.modulators.size());
	}
	if (tail_relevant.size() < modulator_voices.size())
	{
		tail_relevant.resize(modulator_voices.size());
	}
}

size_t Voice::calculate_tail(const float bpm, const float rate)
{
	const std::vector<Modulator>& modulators = patch->modulators;
	const std::vector<ModRoute>& routes = patch->routes;
	const size_t mod_count = modulators.size();

	std::fill(tail_relevant.begin(), tail_relevant.begin() + mod_count, 0);

	// modulators that are routed to the volume of an oscillator that plays
	for (const ModRoute& route : routes)
	{
		if (route.active && route.source.type == SourceType::MODULATOR
			&& route.target == TargetType::OSC_VOLUME
			&& route.target_object < FMPIRE_OSC_COUNT
			&& oscillator_voices[route.target_object].is_active()
			&& route.source.index < mod_count
			&& modulators[route.source.index].is_enabled())
		{
			tail_relevant[route.source.index] = 1;
		}
	}

	// ... and the ones that modulate those (amount or speed)
	bool changed = true;
	while (changed)
	{
		changed = false;
		for (const ModRoute& route : routes)
		{
			if (route.active && route.source.type == SourceType::MODULATOR
				&& is_modulator_target(route.target)
				&& route.target_object < mod_count
				&& route.source.index < mod_count
				&& tail_relevant[route.target_object]
				&& !tail_relevant[route.source.index]
				&& modulators[route.source.index].is_enabled())
			{
				tail_relevant[route.source.index] = 1;
				changed = true;
			}
		}
	}

	size_t tail = 0;
	for (size_t mod_idx = 0; mod_idx < mod_count; mod_idx++)
	{
		if (tail_relevant[mod_idx])
		{
			tail = std::max(
				tail,
				(size_t) (modulators[mod_idx].get_release_seconds(bpm) * rate));
		}
	}
	return tail;
}

void Voice::start(const size_t offset,
				  const int note_idx,
				  const float vol,
				  const float rate,
				  const float bpm)
{
	active = true;
	delay = offset;
	age = 0;
	note = note_idx;
	volume = vol;
	samplerate = rate;

	sources.velocity = vol;
	sources.key = std::clamp(note_idx, 0, 127) / 127.0f;
	sources.poly_pressure = 0.0f;

	for (OscillatorVoice& osc_voice : oscillator_voices)
	{
		osc_voice.init(rand, note, rate);
	}

	glide_offset = 0.0f;
	glide_step = 0.0f;

	const std::vector<Modulator>& modulators = patch->modulators;
	const size_t mod_count = modulators.size();
	for (size_t mod_idx = 0; mod_idx < mod_count; mod_idx++)
	{
		modulator_voices[mod_idx].init(modulators[mod_idx], rate);
	}
	modulators_released = false;

	// Without an envelope on the volume a note ends when the key is released,
	// after a short fade so it doesn't click.
	fade_length = std::max<size_t>(1, (size_t) (voice_fade_seconds * rate));
	death_time = std::max(calculate_tail(bpm, rate), fade_length);

	stop_voice = false;
}

void Voice::glide_to(const int new_note,
					 const float glide_seconds,
					 const float rate)
{
	const float pitch_now = get_pitch();
	note = new_note;
	sources.key = std::clamp(new_note, 0, 127) / 127.0f;
	for (OscillatorVoice& osc_voice : oscillator_voices)
	{
		osc_voice.set_note(new_note);
	}

	glide_offset = pitch_now - static_cast<float>(new_note);
	const float glide_samples = glide_seconds * rate;
	if (glide_samples < 1.0f)
	{
		glide_offset = 0.0f;
	}
	glide_step = std::fabs(glide_offset) / std::max(glide_samples, 1.0f);

	const float factor = std::exp2f(glide_offset / 12.0f);
	for (OscillatorVoice& osc_voice : oscillator_voices)
	{
		osc_voice.set_pitch_factor(factor);
	}
}

void Voice::stop(const size_t delay)
{
	stop_voice = true;
	stop_delay = delay;
}

void Voice::kill()
{
	// the callback returns the voice to the free pool, which must happen
	// exactly once per start
	if (!active)
	{
		return;
	}
	active = false;
	ended_callback->on_voice_ended(this);
}

bool Voice::read_source(const SourceId& source, float& value, float& gain) const
{
	return resolve_source(
		source,
		SourceContext{globals, sources, patch->modulators, modulator_voices},
		value,
		gain);
}

void Voice::apply_routes(const size_t mod_count, const size_t route_count)
{
	for (size_t route_idx = 0; route_idx < route_count; route_idx++)
	{
		const ModRoute& route = patch->routes[route_idx];
		if (!route.active)
		{
			continue;
		}

		float value = 0.0f;
		float gain = 1.0f;
		if (!read_source(route.source, value, gain))
		{
			continue;
		}

		const float centered = route.bipolar ? 2.0f * value - 1.0f : value;
		const float contribution = route.amount * gain * centered;

		if (is_oscillator_target(route.target))
		{
			if (route.target_object < FMPIRE_OSC_COUNT)
			{
				oscillator_voices[route.target_object].add_modulation(
					route.target,
					contribution);
			}
		}
		else if (is_matrix_target(route.target))
		{
			const size_t carrier = route.target_object / FMPIRE_OSC_COUNT;
			const size_t modulator = route.target_object % FMPIRE_OSC_COUNT;
			if (carrier < FMPIRE_OSC_COUNT)
			{
				oscillator_voices[carrier].add_cross_modulation(
					static_cast<size_t>(route.target) - osc_target_count,
					modulator,
					contribution);
			}
		}
		else if (is_modulator_target(route.target)
				 && route.target_object < mod_count)
		{
			modulator_voices[route.target_object].add_modulation(route.target,
																 contribution);
		}
	}
}

void Voice::run(float** inout,
				size_t count,
				const float bpm,
				const LfoClock& lfo_clock)
{
	if (!active)
	{
		return;
	}
	age += count;

	float* left = inout[0];
	float* right = inout[1];

	// The patch may have changed since the last block: follow the knobs, and
	// restart modulators that were created (or replaced) since the state of
	// this voice was set up.
	const std::vector<Modulator>& modulators = patch->modulators;
	const size_t mod_count = modulators.size();
	const size_t route_count = patch->routes.size();

	for (OscillatorVoice& osc_voice : oscillator_voices)
	{
		osc_voice.refresh_base_values();
		osc_voice.calculate_unison_parameters();
		osc_voice.begin_block();
	}
	for (size_t route_idx = 0; route_idx < route_count; route_idx++)
	{
		const ModRoute& route = patch->routes[route_idx];
		if (route.active && is_matrix_target(route.target))
		{
			const size_t carrier = route.target_object / FMPIRE_OSC_COUNT;
			if (carrier < FMPIRE_OSC_COUNT)
			{
				oscillator_voices[carrier].enable_cross_modulation(
					static_cast<size_t>(route.target) - osc_target_count,
					route.target_object % FMPIRE_OSC_COUNT);
			}
		}
	}
	for (size_t mod_idx = 0; mod_idx < mod_count; mod_idx++)
	{
		const Modulator& mod = modulators[mod_idx];
		if (mod.is_enabled()
			&& modulator_voices[mod_idx].get_generation() != mod.get_generation())
		{
			modulator_voices[mod_idx].init(mod, samplerate);
		}
	}

	for (size_t smpl = delay; smpl < count; smpl++)
	{
		// Modulators use the offsets their routes accumulated on the previous
		// sample (so modulators can modulate each other without ordering or
		// cycle problems, at one sample of latency), everything else gets this
		// sample's freshly accumulated offsets.
		for (size_t mod_idx = 0; mod_idx < mod_count; mod_idx++)
		{
			const Modulator& mod = modulators[mod_idx];
			if (mod.is_enabled())
			{
				modulator_voices[mod_idx].process(
					mod,
					bpm,
					mod.get_mode() != LfoMode::NOTE
						? lfo_clock.get_phase(mod_idx, smpl)
						: 0.0);
			}
		}

		for (OscillatorVoice& osc_voice : oscillator_voices)
		{
			osc_voice.clear_modulation();
		}
		for (size_t mod_idx = 0; mod_idx < mod_count; mod_idx++)
		{
			modulator_voices[mod_idx].clear_modulation();
		}
		apply_routes(mod_count, route_count);

		// portamento: move on towards the pitch of the note (the factor is
		// the one of this sample, the glide takes its step after it)
		if (glide_offset != 0.0f)
		{
			const float factor = std::exp2f(glide_offset / 12.0f);
			for (OscillatorVoice& osc_voice : oscillator_voices)
			{
				osc_voice.set_pitch_factor(factor);
			}
			glide_offset = glide_offset > 0.0f
							 ? std::max(0.0f, glide_offset - glide_step)
							 : std::min(0.0f, glide_offset + glide_step);
			if (glide_offset == 0.0f)
			{
				for (OscillatorVoice& osc_voice : oscillator_voices)
				{
					osc_voice.set_pitch_factor(1.0f);
				}
			}
		}

		// after note off: fade out over the last part of the tail
		float fade = 1.0f;
		if (stop_voice && stop_delay <= smpl)
		{
			fade = std::min(1.0f, (float) death_time / (float) fade_length);
		}

		for (OscillatorVoice& osc_voice : oscillator_voices)
		{
			if (osc_voice.is_active())
			{
				// the other oscillators' outputs of this sample (those before
				// this one) or of the previous one (those after it)
				const OscillatorVoice::CrossModulation cross =
					osc_voice.calculate_cross_modulation(oscillator_voices);

				float left_smpl = 0, right_smpl = 0;
				osc_voice.run_one_sample(left_smpl, right_smpl, cross);
				left[smpl] += left_smpl * volume * fade;
				right[smpl] += right_smpl * volume * fade;
			}
		}

		if (stop_voice && stop_delay <= smpl)
		{
			if (!modulators_released)
			{
				for (size_t mod_idx = 0; mod_idx < mod_count; mod_idx++)
				{
					modulator_voices[mod_idx].release(modulators[mod_idx]);
				}
				modulators_released = true;
			}
			stop_delay = 0;
			if (death_time == 0)
			{
				active = false;
				ended_callback->on_voice_ended(this);
				return;
			}
			death_time--;
		}
	}

	if (delay > count)
	{
		delay -= count;
	}
	else
	{
		delay = 0;
	}
}

float Voice::get_modulation_offset(const TargetType target,
								   const size_t target_object) const
{
	if (is_oscillator_target(target))
	{
		return target_object < FMPIRE_OSC_COUNT
				 ? oscillator_voices[target_object].get_modulation(target)
				 : 0.0f;
	}
	if (is_matrix_target(target))
	{
		const size_t carrier = target_object / FMPIRE_OSC_COUNT;
		const size_t modulator = target_object % FMPIRE_OSC_COUNT;
		return carrier < FMPIRE_OSC_COUNT
				 ? oscillator_voices[carrier].get_cross_modulation(
					 static_cast<size_t>(target) - osc_target_count,
					 modulator)
				 : 0.0f;
	}
	// effect parameters are modulated by the effect chain, not the voices
	if (!is_modulator_target(target))
	{
		return 0.0f;
	}
	return target_object < modulator_voices.size()
			 ? modulator_voices[target_object].get_modulation(target)
			 : 0.0f;
}

float Voice::get_playhead(const size_t id) const
{
	if (!patch || id >= patch->modulators.size() || id >= modulator_voices.size())
	{
		return -1.0f;
	}
	const Modulator& mod = patch->modulators[id];
	if (!mod.is_enabled()
		|| modulator_voices[id].get_generation() != mod.get_generation())
	{
		return -1.0f;
	}
	return modulator_voices[id].get_playhead(mod);
}

bool Voice::is_active() const
{
	return active;
}

int Voice::get_note() const
{
	return note;
}


} // namespace fmpire
