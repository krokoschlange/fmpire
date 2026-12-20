#include "fx_chain.h"

#include "fx_instance.h"
#include "fx_types.h"

#include <algorithm>
#include <cmath>

namespace fmpire
{

FXChain::FXChain(const GlobalSources& global_sources) :
	globals(global_sources),
	modulator_voices(initial_modulator_capacity),
	last_note(-1),
	restart_pending(false),
	release_pending(false),
	master_gain(1.0f),
	offsets_cleared(true),
	running(false)
{
	offsets.fill(0.0f);
	global_offsets.fill(0.0f);
}

FXChain::~FXChain() noexcept
{
}

void FXChain::note_on(const int note, const float velocity, const bool legato)
{
	if (note < 0 || note >= static_cast<int>(held_notes.size()))
	{
		return;
	}

	// every new note restarts the modulators, unless it glides on from a held
	// one, where the voice's envelopes keep running too
	if (!legato || held_notes.none())
	{
		restart_pending = true;
	}
	release_pending = false;

	held_notes.set(note);
	last_note = note;
	sources.velocity = velocity;
	sources.key = note / 127.0f;
	sources.poly_pressure = 0.0f;
}

void FXChain::note_off(const int note)
{
	if (note < 0 || note >= static_cast<int>(held_notes.size())
		|| !held_notes.test(note))
	{
		return;
	}

	held_notes.reset(note);
	if (held_notes.none())
	{
		release_pending = true;
	}
}

void FXChain::all_notes_off()
{
	if (held_notes.any())
	{
		held_notes.reset();
		release_pending = true;
	}
}

void FXChain::set_poly_pressure(const int note, const float pressure)
{
	if (note == last_note)
	{
		sources.poly_pressure = pressure;
	}
}

float FXChain::get_modulation_offset(const size_t target_object) const
{
	return target_object < offsets.size() ? offsets[target_object] : 0.0f;
}

float FXChain::get_global_offset(const size_t param) const
{
	return param < global_offsets.size() ? global_offsets[param] : 0.0f;
}

float FXChain::get_playhead(const Patch& patch, const size_t id) const
{
	if (!running || id >= patch.modulators.size()
		|| id >= modulator_voices.size())
	{
		return -1.0f;
	}

	const Modulator& modulator = patch.modulators[id];
	if (!modulator.is_enabled()
		|| modulator_voices[id].get_generation() != modulator.get_generation())
	{
		return -1.0f;
	}
	return modulator_voices[id].get_playhead(modulator);
}

void FXChain::update_modulators(const Patch& patch, const float sample_rate)
{
	const std::vector<Modulator>& modulators = patch.modulators;
	if (modulator_voices.size() < modulators.size())
	{
		modulator_voices.resize(modulators.size());
	}

	if (restart_pending)
	{
		for (size_t id = 0; id < modulators.size(); id++)
		{
			if (modulators[id].is_enabled())
			{
				modulator_voices[id].init(modulators[id], sample_rate);
			}
		}
		restart_pending = false;
	}

	// modulators that were created (or replaced) since: they start now, and
	// play their release right away if no key is held
	for (size_t id = 0; id < modulators.size(); id++)
	{
		const Modulator& modulator = modulators[id];
		if (modulator.is_enabled()
			&& modulator_voices[id].get_generation()
				   != modulator.get_generation())
		{
			modulator_voices[id].init(modulator, sample_rate);
			if (held_notes.none())
			{
				modulator_voices[id].release(modulator);
			}
		}
	}

	if (release_pending)
	{
		for (size_t id = 0; id < modulators.size(); id++)
		{
			if (modulators[id].is_enabled())
			{
				modulator_voices[id].release(modulators[id]);
			}
		}
		release_pending = false;
	}
}

void FXChain::update_modulation(const Patch& patch,
								const size_t start,
								const size_t n,
								const float bpm,
								const LfoClock& lfo_clock)
{
	const std::vector<Modulator>& modulators = patch.modulators;
	const size_t mod_count = modulators.size();

	// The modulators use the offsets of their own routes from the previous
	// block, so they can modulate each other without any ordering or cycle
	// problems.
	for (size_t sample = 0; sample < n; sample++)
	{
		for (size_t id = 0; id < mod_count; id++)
		{
			if (modulators[id].is_enabled())
			{
				modulator_voices[id].process(
					modulators[id],
					bpm,
					modulators[id].get_mode() != LfoMode::NOTE
						? lfo_clock.get_phase(id, start + sample)
						: 0.0);
			}
		}
	}

	for (size_t id = 0; id < mod_count; id++)
	{
		modulator_voices[id].clear_modulation();
	}
	offsets.fill(0.0f);
	global_offsets.fill(0.0f);
	offsets_cleared = false;

	const SourceContext context{globals, sources, modulators, modulator_voices};
	for (const ModRoute& route : patch.routes)
	{
		if (!route.active
			|| !(is_fx_target(route.target) || is_global_target(route.target)
				 || is_modulator_target(route.target)))
		{
			continue;
		}

		float value = 0.0f;
		float gain = 1.0f;
		if (!resolve_source(route.source, context, value, gain))
		{
			continue;
		}

		const float centered = route.bipolar ? 2.0f * value - 1.0f : value;
		const float contribution = route.amount * gain * centered;

		if (is_fx_target(route.target))
		{
			if (route.target_object < offsets.size())
			{
				offsets[route.target_object] += contribution;
			}
		}
		else if (is_global_target(route.target))
		{
			if (route.target_object < global_offsets.size())
			{
				global_offsets[route.target_object] += contribution;
			}
		}
		else if (route.target_object < mod_count)
		{
			modulator_voices[route.target_object].add_modulation(route.target,
																 contribution);
		}
	}
}

void FXChain::apply_master_volume(const Patch& patch,
								  float** inout,
								  const size_t start,
								  const size_t n)
{
	const GlobalParamInfo& info = global_param_info(GlobalParam::MASTER_VOLUME);
	const float db = global_param_modulated(
		GlobalParam::MASTER_VOLUME,
		patch.globals.get(GlobalParam::MASTER_VOLUME),
		global_offsets[static_cast<size_t>(GlobalParam::MASTER_VOLUME)]);
	const float target = db <= info.min ? 0.0f : std::pow(10.0f, db / 20.0f);

	if (master_gain != 1.0f || target != 1.0f)
	{
		// ramped over the block, so a change doesn't click
		const float step = (target - master_gain) / static_cast<float>(n);
		float gain = master_gain;
		float* const left = inout[0] + start;
		float* const right = inout[1] + start;
		for (size_t frame = 0; frame < n; frame++)
		{
			gain += step;
			left[frame] *= gain;
			right[frame] *= gain;
		}
	}
	master_gain = target;
}

void FXChain::run(const Patch& patch,
				  float** inout,
				  const uint32_t frames,
				  const float bpm,
				  const float sample_rate,
				  const LfoClock& lfo_clock)
{
	update_modulators(patch, sample_rate);

	bool modulated = false;
	for (const ModRoute& route : patch.routes)
	{
		if (route.active
			&& (is_fx_target(route.target) || is_global_target(route.target)))
		{
			modulated = true;
			break;
		}
	}
	running = modulated;

	FxContext context;
	context.bpm = bpm;
	std::array<float, FMPIRE_FX_MAX_PARAMS> values;

	for (uint32_t start = 0; start < frames; start += FMPIRE_FX_BLOCK)
	{
		const size_t n = std::min<size_t>(FMPIRE_FX_BLOCK, frames - start);

		if (modulated)
		{
			update_modulation(patch, start, n, bpm, lfo_clock);
		}
		else if (!offsets_cleared)
		{
			offsets.fill(0.0f);
			global_offsets.fill(0.0f);
			offsets_cleared = true;
		}

		for (const FxSlot& slot : patch.fx_slots)
		{
			if (!slot.instance)
			{
				continue;
			}

			const float* params = slot.values.data();
			if (modulated)
			{
				// the offset is added to the normalized value, so it works
				// the same for linear and logarithmic parameters
				const FxTypeInfo& info = fx_type_info(slot.type);
				values = slot.values;
				for (size_t index = 0; index < info.param_count; index++)
				{
					const float offset =
						offsets[slot.id * FMPIRE_FX_MAX_PARAMS + index];
					if (offset != 0.0f && info.params[index].modulatable)
					{
						const FxParamInfo& param = info.params[index];
						values[index] = fx_param_from_norm(
							param,
							fx_param_to_norm(param, slot.values[index])
								+ offset);
					}
				}
				params = values.data();
			}

			slot.instance->process(inout[0] + start,
								   inout[1] + start,
								   n,
								   slot.enabled,
								   params,
								   context);
		}

		apply_master_volume(patch, inout, start, n);
	}
}

void FXChain::reset(const Patch& patch)
{
	for (const FxSlot& slot : patch.fx_slots)
	{
		if (slot.instance)
		{
			slot.instance->reset();
		}
	}
}

} // namespace fmpire
