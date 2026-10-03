#include "distortion.h"

#include "dsp_utils.h"
#include "oversampler.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace fmpire
{

namespace
{

// parameter order, see distortion_params in fx_types.cpp
enum Param
{
	DRIVE,
	BIAS,
	TONE,
	OUTPUT,
	MIX,
	SHAPE,
	OVERSAMPLING,
};

enum Shape
{
	SOFT,
	HARD,
	FOLD,
	ASYMMETRIC,
};

// the filters of the oversampling: the first one doubles the sample rate and
// has to leave the audio band alone and stop everything above the old Nyquist
// frequency (a narrow transition, so many taps); the second one doubles it
// again and has more room, so it is short
constexpr size_t main_half_length = 31;
constexpr float main_beta = 8.0f;
constexpr size_t inner_half_length = 7;
constexpr float inner_beta = 6.0f;

constexpr float max_tone = 20000.0f;
constexpr float min_tone = 200.0f;

float shape_sample(const float x, const int shape)
{
	switch (shape)
	{
	case HARD:
		return std::clamp(x, -1.0f, 1.0f);
	case FOLD:
		// follows the input up to 1 and folds back beyond
		return std::sin(x * (std::numbers::pi_v<float> * 0.5f));
	case ASYMMETRIC:
		// the negative half saturates later than the positive one
		return x >= 0.0f ? std::tanh(x) : 1.5f * std::tanh(x / 1.5f);
	default:
		return std::tanh(x);
	}
}

class DistortionEffect : public EffectProcessor
{
public:
	explicit DistortionEffect(const double sample_rate) :
		sample_rate(sample_rate),
		main_stages{HalfbandStage(main_half_length, main_beta),
					HalfbandStage(main_half_length, main_beta)},
		inner_stages{HalfbandStage(inner_half_length, inner_beta),
					 HalfbandStage(inner_half_length, inner_beta)},
		smoothing(smoothing_coefficient(0.005f, sample_rate)),
		dc_coefficient(1.0f - one_pole_coefficient(20.0f, sample_rate)),
		first_block(true)
	{
		reset();
	}

	void reset() override
	{
		dc_input.fill(0.0f);
		dc_output.fill(0.0f);
		tone_state.fill(0.0f);
		for (HalfbandStage& stage : main_stages)
		{
			stage.reset();
		}
		for (HalfbandStage& stage : inner_stages)
		{
			stage.reset();
		}
	}

	// the delay of the filters of the oversampling in the current mode: the
	// second stage runs at twice the rate of the first, so counts half
	float latency() const override { return current_latency; }

	float max_latency() const override
	{
		return static_cast<float>(main_half_length)
			 + 0.5f * static_cast<float>(inner_half_length);
	}

	void process(float* left,
				 float* right,
				 const size_t n,
				 const float* values,
				 const FxContext&) override
	{
		const int shape = static_cast<int>(values[SHAPE]);

		const int new_oversampling =
			std::clamp(static_cast<int>(values[OVERSAMPLING]), 0, 2);
		if (new_oversampling != oversampling)
		{
			// the filters have only seen the signal while they were in use
			oversampling = new_oversampling;
			for (HalfbandStage& stage : main_stages)
			{
				stage.reset();
			}
			for (HalfbandStage& stage : inner_stages)
			{
				stage.reset();
			}
			current_latency =
				oversampling == 0
					? 0.0f
					: static_cast<float>(main_half_length)
						  + (oversampling == 2
								 ? 0.5f * static_cast<float>(inner_half_length)
								 : 0.0f);
		}

		const float target_drive = db_to_gain(values[DRIVE]);
		const float target_bias = values[BIAS];
		const float target_output = db_to_gain(values[OUTPUT]);
		const float target_tone = one_pole_coefficient(
			std::clamp(
				values[TONE],
				min_tone,
				std::min(max_tone, 0.45f * static_cast<float>(sample_rate))),
			sample_rate);

		if (first_block)
		{
			first_block = false;
			drive = target_drive;
			bias = target_bias;
			output = target_output;
			tone = target_tone;
		}

		float* const channels[2] = {left, right};
		for (size_t sample = 0; sample < n; sample++)
		{
			drive += (target_drive - drive) * smoothing;
			bias += (target_bias - bias) * smoothing;
			output += (target_output - output) * smoothing;
			tone += (target_tone - tone) * smoothing;

			for (size_t channel = 0; channel < 2; channel++)
			{
				const float shaped =
					shape_oversampled(channel,
									  channels[channel][sample] * drive + bias,
									  shape);

				// the bias and the asymmetric shape add an offset
				const float blocked = shaped - dc_input[channel]
									+ dc_coefficient * dc_output[channel];
				dc_input[channel] = shaped;
				dc_output[channel] = flush_denormal(blocked);

				tone_state[channel] += tone * (blocked - tone_state[channel]);
				tone_state[channel] = flush_denormal(tone_state[channel]);

				channels[channel][sample] = tone_state[channel] * output;
			}
		}
	}

private:
	double sample_rate;

	// one set of filters per channel
	std::array<HalfbandStage, 2> main_stages;
	std::array<HalfbandStage, 2> inner_stages;
	// 0 = off, 1 = 2x, 2 = 4x
	int oversampling = 0;
	float current_latency = 0.0f;

	float smoothing;
	float dc_coefficient;
	bool first_block;

	// the smoothed parameters
	float drive = 1.0f;
	float bias = 0.0f;
	float output = 1.0f;
	float tone = 1.0f;

	std::array<float, 2> dc_input;
	std::array<float, 2> dc_output;
	std::array<float, 2> tone_state;

	// the waveshaper at the oversampled rate: the sample is split into two
	// (four) at a higher rate, shaped one by one, and filtered back down
	float shape_oversampled(const size_t channel,
							const float x,
							const int shape)
	{
		if (oversampling == 0)
		{
			return shape_sample(x, shape);
		}

		float first = 0.0f;
		float second = 0.0f;
		main_stages[channel].up(x, first, second);
		if (oversampling == 1)
		{
			return main_stages[channel].down(shape_sample(first, shape),
											 shape_sample(second, shape));
		}

		const float first_shaped = shape_inner(channel, first, shape);
		const float second_shaped = shape_inner(channel, second, shape);
		return main_stages[channel].down(first_shaped, second_shaped);
	}

	float shape_inner(const size_t channel, const float x, const int shape)
	{
		float first = 0.0f;
		float second = 0.0f;
		inner_stages[channel].up(x, first, second);
		return inner_stages[channel].down(shape_sample(first, shape),
										  shape_sample(second, shape));
	}
};

} // namespace

std::unique_ptr<EffectProcessor> make_distortion_effect(
	const double sample_rate)
{
	return std::make_unique<DistortionEffect>(sample_rate);
}

} // namespace fmpire
