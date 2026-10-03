#include "lfo_clock.h"

#include "modulator_voice.h"

#include <cmath>

namespace fmpire
{

LfoClock::LfoClock() :
	entries(initial_modulator_capacity),
	global_phases(initial_modulator_capacity, 0.0),
	free_quarters(0.0),
	free_seconds(0.0)
{
}

void LfoClock::begin_block(const std::vector<Modulator>& modulators,
						   const size_t frames,
						   const double quarters,
						   const double seconds,
						   const float bpm,
						   const float sample_rate)
{
	// grows only when a patch has more modulators than ever before
	if (entries.size() < modulators.size())
	{
		entries.resize(modulators.size());
		global_phases.resize(modulators.size(), 0.0);
	}

	const double rate = sample_rate;
	const double quarters_per_sample = bpm / 60.0 / rate;
	const double start_quarters = quarters >= 0.0 ? quarters : free_quarters;
	const double start_seconds = seconds >= 0.0 ? seconds : free_seconds;

	for (size_t id = 0; id < modulators.size(); id++)
	{
		const Modulator& mod = modulators[id];
		Entry& entry = entries[id];

		switch (mod.get_mode())
		{
		case LfoMode::GLOBAL:
		{
			entry.step = 1.0 / (mod.get_length_seconds(bpm) * rate);
			entry.phase = global_phases[id];
			global_phases[id] += entry.step * frames;
			global_phases[id] -= std::floor(global_phases[id]);
			break;
		}
		case LfoMode::SYNC:
		{
			// the length is in beats or in seconds of the host time
			const double length = mod.uses_beats() ? mod.get_length_beats()
												   : mod.get_length_seconds(bpm);
			entry.step = (mod.uses_beats() ? quarters_per_sample : 1.0 / rate)
					   / length;
			entry.phase =
				(mod.uses_beats() ? start_quarters : start_seconds) / length;
			entry.phase -= std::floor(entry.phase);
			break;
		}
		default:
			break;
		}
	}

	free_quarters += quarters_per_sample * frames;
	free_seconds += frames / rate;
}

double LfoClock::get_phase(const size_t id, const size_t sample) const
{
	if (id >= entries.size())
	{
		return 0.0;
	}
	const Entry& entry = entries[id];
	const double phase = entry.phase + entry.step * sample;
	return phase - std::floor(phase);
}

} // namespace fmpire
