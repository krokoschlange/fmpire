#include "filter.h"

#include "dsp_utils.h"
#include "fx_response.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace fmpire
{

namespace
{

// Zero-delay-feedback state variable filter (Zavalishin's topology-preserving
// transform), which stays well behaved when the cutoff is modulated quickly.
class FilterEffect : public EffectProcessor
{
public:
	explicit FilterEffect(const double sample_rate) :
		sample_rate(sample_rate),
		first_block(true)
	{
		reset();
	}

	void reset() override
	{
		for (auto& channel : stages)
		{
			channel.fill(Stage());
		}
	}

	void process(float* left,
				 float* right,
				 const size_t n,
				 const float* values,
				 const FxContext&) override
	{
		const int mode = static_cast<int>(values[FILTER_MODE]);
		const bool steep = values[FILTER_SLOPE] >= 0.5f;

		const float cutoff =
			std::clamp(values[FILTER_CUTOFF],
					   filter_min_cutoff,
					   std::min(filter_max_cutoff,
								0.49f * static_cast<float>(sample_rate)));
		const float target_g = std::tan(std::numbers::pi_v<float> * cutoff
										/ static_cast<float>(sample_rate));

		const float target_k =
			1.0f / filter_stage_q(values[FILTER_RESONANCE], steep);

		const float target_drive = std::clamp(values[FILTER_DRIVE], 0.0f, 1.0f);

		if (first_block)
		{
			first_block = false;
			g = target_g;
			k = target_k;
			drive = target_drive;
		}
		const float step_g = (target_g - g) / static_cast<float>(n);
		const float step_k = (target_k - k) / static_cast<float>(n);
		const float step_drive = (target_drive - drive) / static_cast<float>(n);

		float* const channels[2] = {left, right};
		for (size_t sample = 0; sample < n; sample++)
		{
			g += step_g;
			k += step_k;
			drive += step_drive;

			const float a1 = 1.0f / (1.0f + g * (g + k));
			const float a2 = g * a1;
			const float a3 = g * a2;

			const float drive_gain = 1.0f + 9.0f * drive;
			const float drive_amount = std::min(1.0f, drive * 8.0f);

			for (size_t channel = 0; channel < 2; channel++)
			{
				float value = channels[channel][sample];
				if (drive_amount > 0.0f)
				{
					const float saturated =
						std::tanh(value * drive_gain) / std::sqrt(drive_gain);
					value += (saturated - value) * drive_amount;
				}

				value = run_stage(stages[channel][0], value, a1, a2, a3, mode);
				if (steep)
				{
					value =
						run_stage(stages[channel][1], value, a1, a2, a3, mode);
				}
				channels[channel][sample] = value;
			}
		}
		// land exactly on the targets so rounding doesn't accumulate
		g = target_g;
		k = target_k;
		drive = target_drive;
	}

private:
	struct Stage
	{
		float ic1 = 0.0f;
		float ic2 = 0.0f;
	};

	float run_stage(Stage& stage,
					const float input,
					const float a1,
					const float a2,
					const float a3,
					const int mode) const
	{
		const float v3 = input - stage.ic2;
		const float v1 = a1 * stage.ic1 + a2 * v3;
		const float v2 = stage.ic2 + a2 * stage.ic1 + a3 * v3;
		stage.ic1 = flush_denormal(2.0f * v1 - stage.ic1);
		stage.ic2 = flush_denormal(2.0f * v2 - stage.ic2);

		switch (mode)
		{
		case FILTER_LOW_PASS:
			return v2;
		case FILTER_BAND_PASS:
			return k * v1;
		case FILTER_HIGH_PASS:
			return input - k * v1 - v2;
		default:
			return input - k * v1;
		}
	}

	double sample_rate;
	bool first_block;

	// the smoothed values the coefficients are computed from
	float g = 0.0f;
	float k = 1.0f;
	float drive = 0.0f;

	// [channel][stage]
	std::array<std::array<Stage, 2>, 2> stages;
};

} // namespace

std::unique_ptr<EffectProcessor> make_filter_effect(const double sample_rate)
{
	return std::make_unique<FilterEffect>(sample_rate);
}

} // namespace fmpire
