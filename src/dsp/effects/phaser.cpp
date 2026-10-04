#include "phaser.h"

#include "dsp_utils.h"
#include "utils.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace fmpire
{

namespace
{

// parameter order, see phaser_params in fx_types.cpp
enum Param
{
	RATE,
	DEPTH,
	CENTER,
	FEEDBACK,
	SPREAD,
	MIX,
	STAGES,
};

constexpr size_t max_stages = 12;
constexpr float max_feedback = 0.95f;

// the sweep reaches this many octaves around the center frequency at full depth
constexpr float sweep_octaves = 3.0f;

// A chain of first order allpass filters whose corner frequency sweeps up and
// down: each pair of stages puts a notch into the spectrum, and the dry signal
// blended in by the instance makes them audible. Left and right sweep with an
// offset in phase.
class PhaserEffect : public EffectProcessor
{
public:
	explicit PhaserEffect(const double sample_rate) :
		sample_rate(sample_rate),
		first_block(true)
	{
		reset();
	}

	void reset() override
	{
		for (auto& channel : states)
		{
			channel.fill(0.0f);
		}
		feedback_state.fill(0.0f);
	}

	void process(float* left,
				 float* right,
				 const size_t n,
				 const float* values,
				 const FxContext&) override
	{
		const size_t stages =
			std::clamp<size_t>(2 * (static_cast<size_t>(values[STAGES]) + 1),
							   2,
							   max_stages);
		const float feedback =
			std::clamp(values[FEEDBACK], -max_feedback, max_feedback);
		const float depth = std::clamp(values[DEPTH], 0.0f, 1.0f);
		const float spread = std::clamp(values[SPREAD], 0.0f, 1.0f) * 0.5f;
		const float center = values[CENTER];

		// the sweep position at the end of the block; the coefficient glides
		// there over the block
		phase += static_cast<float>(n) * values[RATE]
			   / static_cast<float>(sample_rate);
		phase = wrap_unit(phase);

		std::array<float, 2> steps;
		for (size_t channel = 0; channel < 2; channel++)
		{
			const float sweep =
				std::sin(2.0f * std::numbers::pi_v<float>
						 * (phase + spread * static_cast<float>(channel)));
			const float frequency =
				std::clamp(center * std::exp2(sweep * depth * sweep_octaves),
						   20.0f,
						   0.45f * static_cast<float>(sample_rate));

			const float t = std::tan(std::numbers::pi_v<float> * frequency
									 / static_cast<float>(sample_rate));
			const float target = (t - 1.0f) / (t + 1.0f);
			if (first_block)
			{
				coefficient[channel] = target;
			}
			steps[channel] =
				(target - coefficient[channel]) / static_cast<float>(n);
		}
		first_block = false;

		float* const channels[2] = {left, right};
		for (size_t sample = 0; sample < n; sample++)
		{
			for (size_t channel = 0; channel < 2; channel++)
			{
				coefficient[channel] += steps[channel];
				const float a = coefficient[channel];

				float signal = channels[channel][sample]
							 + feedback * feedback_state[channel];
				for (size_t stage = 0; stage < stages; stage++)
				{
					float& state = states[channel][stage];
					const float result = a * signal + state;
					state = flush_denormal(signal - a * result);
					signal = result;
				}

				// the soft limit keeps strong feedback from blowing up
				feedback_state[channel] = flush_denormal(tanh_fast(signal));
				channels[channel][sample] = signal;
			}
		}
	}

private:
	double sample_rate;
	bool first_block;

	float phase = 0.0f;
	std::array<float, 2> coefficient{};

	// [channel][stage]
	std::array<std::array<float, max_stages>, 2> states;
	std::array<float, 2> feedback_state;
};

} // namespace

std::unique_ptr<EffectProcessor> make_phaser_effect(const double sample_rate)
{
	return std::make_unique<PhaserEffect>(sample_rate);
}

} // namespace fmpire
