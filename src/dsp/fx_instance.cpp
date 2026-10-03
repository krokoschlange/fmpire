#include "fx_instance.h"

#include "dsp_utils.h"
#include "effects/chorus.h"
#include "effects/distortion.h"
#include "effects/echo.h"
#include "effects/eq.h"
#include "effects/filter.h"
#include "effects/multiband.h"
#include "effects/phaser.h"
#include "effects/reverb.h"

#include <algorithm>

namespace fmpire
{

namespace
{
constexpr float fade_seconds = 0.01f;
constexpr float mix_smoothing_seconds = 0.005f;

// Below this (-120 dB) a block counts as silent, and an effect is skipped once
// it has been silent for longer than its longest delay (the echo's 5 seconds
// plus a margin).
constexpr float silence_threshold = 1e-6f;
constexpr float silence_seconds = 6.0f;

float peak_of(const float* left, const float* right, const size_t n)
{
	float peak = 0.0f;
	for (size_t sample = 0; sample < n; sample++)
	{
		peak =
			std::max({peak, std::fabs(left[sample]), std::fabs(right[sample])});
	}
	return peak;
}
} // namespace

FxInstance::FxInstance(const FxType effect_type,
					   const double sample_rate,
					   std::unique_ptr<EffectProcessor> effect_processor) :
	type(effect_type),
	processor(std::move(effect_processor)),
	mix_param(fx_type_info(effect_type).mix_param),
	fade_step(1.0f / (fade_seconds * static_cast<float>(sample_rate))),
	mix_coefficient(smoothing_coefficient(mix_smoothing_seconds, sample_rate)),
	initialized(false),
	idle(false),
	fade(0.0f),
	mix(1.0f),
	silent_blocks(0),
	silence_limit(static_cast<size_t>(
		silence_seconds * static_cast<float>(sample_rate) / FMPIRE_FX_BLOCK))
{
	dry_left.fill(0.0f);
	dry_right.fill(0.0f);

	const float max_latency = processor->max_latency();
	if (max_latency > 0.0f)
	{
		const size_t length = static_cast<size_t>(std::ceil(max_latency)) + 4;
		dry_delay_left = std::make_unique<DelayLine>(length);
		dry_delay_right = std::make_unique<DelayLine>(length);
	}
}

void FxInstance::reset()
{
	processor->reset();
	silent_blocks = 0;
	if (dry_delay_left)
	{
		dry_delay_left->clear();
		dry_delay_right->clear();
	}
}

void FxInstance::process(float* left,
						 float* right,
						 size_t n,
						 const bool enabled,
						 const float* values,
						 const FxContext& context)
{
	n = std::min<size_t>(n, FMPIRE_FX_BLOCK);

	const float mix_target =
		mix_param >= 0 ? std::clamp(values[mix_param], 0.0f, 1.0f) : 1.0f;
	if (!initialized)
	{
		initialized = true;
		fade = enabled ? 1.0f : 0.0f;
		mix = mix_target;
	}

	const float fade_target = enabled ? 1.0f : 0.0f;
	if (fade_target == 0.0f && fade <= 0.0f)
	{
		if (!idle)
		{
			processor->reset();
			idle = true;
		}
		return;
	}
	idle = false;

	const float input_peak = peak_of(left, right, n);
	const bool steady = fade == fade_target;
	if (steady && silent_blocks >= silence_limit
		&& input_peak < silence_threshold)
	{
		// nothing goes in and nothing can still come out
		return;
	}

	if (fade == 1.0f && fade_target == 1.0f && mix_param < 0)
	{
		processor->process(left, right, n, values, context);
		track_silence(input_peak, peak_of(left, right, n));
		return;
	}

	std::copy(left, left + n, dry_left.begin());
	std::copy(right, right + n, dry_right.begin());
	processor->process(left, right, n, values, context);
	track_silence(input_peak, peak_of(left, right, n));

	const float latency = processor->latency();
	for (size_t sample = 0; sample < n; sample++)
	{
		float dry_l = dry_left[sample];
		float dry_r = dry_right[sample];
		if (dry_delay_left)
		{
			dry_delay_left->push(dry_l);
			dry_delay_right->push(dry_r);
			// after the push, 1 is the sample just pushed
			dry_l = dry_delay_left->read(latency + 1.0f);
			dry_r = dry_delay_right->read(latency + 1.0f);
		}

		// snaps to the target so a finished fade is exactly 0 or 1
		const float fade_difference = fade_target - fade;
		fade = std::fabs(fade_difference) <= fade_step
				 ? fade_target
				 : fade + std::copysign(fade_step, fade_difference);
		mix += (mix_target - mix) * mix_coefficient;

		const float wet_amount = fade * mix;
		left[sample] = dry_l + (left[sample] - dry_l) * wet_amount;
		right[sample] = dry_r + (right[sample] - dry_r) * wet_amount;
	}
}

void FxInstance::track_silence(const float input_peak, const float output_peak)
{
	if (input_peak < silence_threshold && output_peak < silence_threshold)
	{
		silent_blocks = std::min(silent_blocks + 1, silence_limit);
	}
	else
	{
		silent_blocks = 0;
	}
}

std::shared_ptr<FxInstance> make_fx_instance(const FxType type,
											 const double sample_rate)
{
	std::unique_ptr<EffectProcessor> processor;
	switch (type)
	{
	case FxType::FILTER:
		processor = make_filter_effect(sample_rate);
		break;
	case FxType::EQ:
		processor = make_eq_effect(sample_rate);
		break;
	case FxType::DISTORTION:
		processor = make_distortion_effect(sample_rate);
		break;
	case FxType::ECHO:
		processor = make_echo_effect(sample_rate);
		break;
	case FxType::REVERB:
		processor = make_reverb_effect(sample_rate);
		break;
	case FxType::CHORUS:
		processor = make_chorus_effect(sample_rate);
		break;
	case FxType::PHASER:
		processor = make_phaser_effect(sample_rate);
		break;
	case FxType::MULTIBAND:
		processor = make_multiband_effect(sample_rate);
		break;
	default:
		break;
	}

	if (!processor)
	{
		return nullptr;
	}
	return std::make_shared<FxInstance>(type,
										sample_rate,
										std::move(processor));
}

} // namespace fmpire
