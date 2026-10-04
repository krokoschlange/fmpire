#include "modulator_voice.h"

#include "curve.h"
#include "utils.h"

#include <algorithm>
#include <cmath>

namespace fmpire
{

namespace
{
// Time constant for smoothing the jump when an envelope's release starts from
// the level it was at when the key was let go.
constexpr float release_fade_seconds = 0.004f;

// The speed-modulation range: a full-scale contribution changes the LFO/ENV
// speed by this many octaves.
constexpr float speed_modulation_octaves = 4.0f;
} // namespace

ModulatorVoice::ModulatorVoice() :
	generation(0),
	samplerate(44100.0f),
	release_decay(0.99f),
	position(0.0f),
	released(false),
	value(0.0f),
	gain(0.0f),
	release_offset(0.0f),
	amount_offset(0.0f),
	speed_offset(0.0f),
	step_valid(false),
	cached_speed_offset(0.0f),
	cached_length(1.0f),
	cached_step(0.0f)
{
}

void ModulatorVoice::init(const Modulator& mod, const float rate)
{
	generation = mod.get_generation();
	samplerate = rate;
	release_decay = std::exp(-1.0f / (release_fade_seconds * rate));

	position = 0.0f;
	released = false;
	release_offset = 0.0f;
	step_valid = false;
	clear_modulation();

	gain = mod.get_amount();
	value = Curve::lookup(
		mod.get_table(),
		mod.get_type() == Modulator::Type::LFO ? mod.get_phase_offset() : 0.0f);
}

void ModulatorVoice::process(const Modulator& mod,
							 const float bpm,
							 const double clock_phase)
{
	const float* table = mod.get_table();

	gain = std::clamp(mod.get_amount() + amount_offset, 0.0f, 1.0f);

	if (mod.get_mode() != LfoMode::NOTE)
	{
		position = static_cast<float>(clock_phase);
		value =
			Curve::lookup(table, wrap_unit(position + mod.get_phase_offset()));
		return;
	}

	const float length = mod.get_length_seconds(bpm);
	if (!step_valid || speed_offset != cached_speed_offset
		|| length != cached_length)
	{
		const float speed = std::exp2(std::clamp(speed_offset, -1.0f, 1.0f)
									  * speed_modulation_octaves);
		cached_step = speed / (length * samplerate);
		cached_speed_offset = speed_offset;
		cached_length = length;
		step_valid = true;
	}
	const float step = cached_step;

	if (mod.get_type() == Modulator::Type::LFO)
	{
		value =
			Curve::lookup(table, wrap_unit(position + mod.get_phase_offset()));

		position = wrap_unit(position + step);
		return;
	}

	value =
		std::clamp(Curve::lookup(table, position) + release_offset, 0.0f, 1.0f);
	release_offset *= release_decay;

	// hold at the sustain point until note off, then play out to the end
	const float limit = released ? 1.0f : mod.get_sustain_pos();
	position = std::min(position + step, limit);
}

void ModulatorVoice::release(const Modulator& mod)
{
	if (released)
	{
		return;
	}
	released = true;

	if (mod.get_type() != Modulator::Type::ENVELOPE)
	{
		return;
	}

	// Continue from the point of the release section that matches the current
	// level, so letting go early (or late) doesn't jump.
	const float* table = mod.get_table();
	const float level = value;

	size_t index =
		std::min(static_cast<size_t>(mod.get_sustain_pos() * Curve::table_size),
				 Curve::table_size);
	while (index < Curve::table_size && table[index] > level)
	{
		index++;
	}

	position = static_cast<float>(index) / Curve::table_size;
	release_offset = level - table[index];
}

void ModulatorVoice::add_modulation(const TargetType target, const float amount)
{
	if (target == TargetType::MOD_AMOUNT)
	{
		amount_offset += amount;
	}
	else if (target == TargetType::MOD_FREQ)
	{
		speed_offset += amount;
	}
}

float ModulatorVoice::get_modulation(const TargetType target) const
{
	if (target == TargetType::MOD_AMOUNT)
	{
		return amount_offset;
	}
	if (target == TargetType::MOD_FREQ)
	{
		return speed_offset;
	}
	return 0.0f;
}

float ModulatorVoice::get_playhead(const Modulator& mod) const
{
	if (mod.get_type() == Modulator::Type::LFO)
	{
		const float phase = position + mod.get_phase_offset();
		return phase - std::floor(phase);
	}
	return position;
}

bool resolve_source(const SourceId& source,
					const SourceContext& context,
					float& value,
					float& gain)
{
	gain = 1.0f;

	switch (source.type)
	{
	case SourceType::MODULATOR:
		if (source.index >= context.modulators.size()
			|| !context.modulators[source.index].is_enabled())
		{
			return false;
		}
		value = context.modulator_voices[source.index].get_value();
		gain = context.modulator_voices[source.index].get_gain();
		return true;
	case SourceType::MACRO:
		if (source.index >= FMPIRE_MACRO_COUNT)
		{
			return false;
		}
		value = context.globals.macros[source.index].load(
			std::memory_order_relaxed);
		return true;
	case SourceType::MIDI_CC:
		if (source.index >= context.globals.cc.size())
		{
			return false;
		}
		value = context.globals.cc[source.index];
		return true;
	case SourceType::PITCH_BEND:
		value = context.globals.pitch_bend;
		return true;
	case SourceType::CHANNEL_PRESSURE:
		value = context.globals.channel_pressure;
		return true;
	case SourceType::POLY_PRESSURE:
		value = context.sources.poly_pressure;
		return true;
	case SourceType::VELOCITY:
		value = context.sources.velocity;
		return true;
	case SourceType::KEY:
		value = context.sources.key;
		return true;
	default:
		return false;
	}
}

} // namespace fmpire
