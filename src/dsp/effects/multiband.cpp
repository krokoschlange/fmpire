#include "multiband.h"

#include "dsp_utils.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace fmpire
{

namespace
{

// parameter order, see multiband_params in fx_types.cpp
enum Param
{
	DEPTH,
	TIME,
	LOW_GAIN,
	MID_GAIN,
	HIGH_GAIN,
	LOW_CROSSOVER,
	HIGH_CROSSOVER,
	MIX,
};

constexpr size_t band_count = 3;

// levels in dB relative to full scale, measured per band
constexpr float down_threshold = -20.0f;
constexpr float up_threshold = -42.0f;
// how much of the distance to a threshold is compressed away at full depth
// (0.8 is a ratio of 5:1)
constexpr float max_down_slope = 0.8f;
constexpr float max_up_slope = 0.7f;
constexpr float knee_width = 10.0f;
constexpr float max_up_gain = 30.0f;
// below this the upward compression fades out, so the noise floor and the
// tails of the other effects aren't pulled up
constexpr float gate_low = -85.0f;
constexpr float gate_high = -65.0f;

// the time constants at "Time" = 1, in seconds
constexpr std::array<float, band_count> attack_seconds = {0.012f,
														  0.005f,
														  0.002f};
constexpr std::array<float, band_count> release_seconds = {0.15f, 0.12f, 0.08f};

constexpr float db_per_log2 = 6.0205999f;

// Second order Butterworth filter (zero delay feedback state variable filter),
// two of them in series are a Linkwitz-Riley filter of 4th order. Its
// coefficients can change every block without clicking.
class Svf
{
public:
	struct Coefficients
	{
		float a1 = 0.0f;
		float a2 = 0.0f;
		float a3 = 0.0f;
	};

	static Coefficients coefficients(const float frequency,
									 const double sample_rate)
	{
		constexpr float k = std::numbers::sqrt2_v<float>;
		const float g = std::tan(
			std::numbers::pi_v<float>
			* std::min(frequency, 0.45f * static_cast<float>(sample_rate))
			/ static_cast<float>(sample_rate));

		Coefficients c;
		c.a1 = 1.0f / (1.0f + g * (g + k));
		c.a2 = g * c.a1;
		c.a3 = g * c.a2;
		return c;
	}

	void clear()
	{
		ic1eq = 0.0f;
		ic2eq = 0.0f;
	}

	// Writes the low and the high pass output.
	void process(const Coefficients& c,
				 const float input,
				 float& low,
				 float& high)
	{
		constexpr float k = std::numbers::sqrt2_v<float>;
		const float v3 = input - ic2eq;
		const float v1 = c.a1 * ic1eq + c.a2 * v3;
		const float v2 = ic2eq + c.a2 * ic1eq + c.a3 * v3;
		ic1eq = flush_denormal(2.0f * v1 - ic1eq);
		ic2eq = flush_denormal(2.0f * v2 - ic2eq);
		low = v2;
		high = input - k * v1 - v2;
	}

private:
	float ic1eq = 0.0f;
	float ic2eq = 0.0f;
};

// Splits a signal at one frequency into a low and a high part that add up to
// the input again (apart from the phase shift, which is that of an allpass).
class Crossover
{
public:
	void clear()
	{
		for (Svf& stage : low_stages)
		{
			stage.clear();
		}
		for (Svf& stage : high_stages)
		{
			stage.clear();
		}
	}

	void process(const Svf::Coefficients& c,
				 const float input,
				 float& low,
				 float& high)
	{
		float unused;
		float first_low;
		float first_high;
		low_stages[0].process(c, input, first_low, unused);
		low_stages[1].process(c, first_low, low, unused);
		high_stages[0].process(c, input, unused, first_high);
		high_stages[1].process(c, first_high, unused, high);
	}

private:
	std::array<Svf, 2> low_stages;
	std::array<Svf, 2> high_stages;
};

// 0 below -knee/2, the input above +knee/2 and a smooth transition between
float soft_knee(const float x)
{
	if (x <= -0.5f * knee_width)
	{
		return 0.0f;
	}
	if (x >= 0.5f * knee_width)
	{
		return x;
	}
	const float shifted = x + 0.5f * knee_width;
	return shifted * shifted / (2.0f * knee_width);
}

float time_coefficient(const float seconds, const double sample_rate)
{
	return std::exp(-1.0f / (seconds * static_cast<float>(sample_rate)));
}

class MultibandEffect : public EffectProcessor
{
public:
	explicit MultibandEffect(const double sample_rate) :
		sample_rate(sample_rate),
		first_block(true)
	{
		reset();
	}

	void reset() override
	{
		for (auto& channel : crossovers)
		{
			for (Crossover& crossover : channel)
			{
				crossover.clear();
			}
		}
		for (auto& channel : aligners)
		{
			channel.clear();
		}
		envelopes.fill(0.0f);
	}

	void process(float* left,
				 float* right,
				 const size_t n,
				 const float* values,
				 const FxContext&) override
	{
		const float depth = std::clamp(values[DEPTH], 0.0f, 1.0f);
		const float down_slope = depth * max_down_slope;
		const float up_slope = depth * max_up_slope;
		const float time = values[TIME];

		const float low_crossover = values[LOW_CROSSOVER];
		// the bands must not collapse into each other
		const float high_crossover =
			std::max(values[HIGH_CROSSOVER], low_crossover * 1.5f);
		const Svf::Coefficients low_split =
			Svf::coefficients(low_crossover, sample_rate);
		const Svf::Coefficients high_split =
			Svf::coefficients(high_crossover, sample_rate);

		std::array<float, band_count> attack;
		std::array<float, band_count> release;
		for (size_t band = 0; band < band_count; band++)
		{
			attack[band] =
				time_coefficient(attack_seconds[band] * time, sample_rate);
			release[band] =
				time_coefficient(release_seconds[band] * time, sample_rate);
		}

		const std::array<float, band_count> target_gains = {
			db_to_gain(values[LOW_GAIN]),
			db_to_gain(values[MID_GAIN]),
			db_to_gain(values[HIGH_GAIN]),
		};
		if (first_block)
		{
			first_block = false;
			band_gains = target_gains;
		}
		std::array<float, band_count> gain_steps;
		for (size_t band = 0; band < band_count; band++)
		{
			gain_steps[band] =
				(target_gains[band] - band_gains[band]) / static_cast<float>(n);
		}

		float* const channels[2] = {left, right};
		for (size_t sample = 0; sample < n; sample++)
		{
			// [band][channel]
			std::array<std::array<float, 2>, band_count> bands;
			for (size_t channel = 0; channel < 2; channel++)
			{
				const float input = channels[channel][sample];

				float low;
				float rest;
				crossovers[channel][0].process(low_split, input, low, rest);

				float mid;
				float high;
				crossovers[channel][1].process(high_split, rest, mid, high);

				// the low band didn't go through the second crossover, which
				// would put it out of phase with the other two
				float low_of_low;
				float high_of_low;
				aligners[channel].process(high_split,
										  low,
										  low_of_low,
										  high_of_low);

				bands[0][channel] = low_of_low + high_of_low;
				bands[1][channel] = mid;
				bands[2][channel] = high;
			}

			float output_left = 0.0f;
			float output_right = 0.0f;
			for (size_t band = 0; band < band_count; band++)
			{
				const float level = std::max(std::fabs(bands[band][0]),
											 std::fabs(bands[band][1]));
				float& envelope = envelopes[band];
				const float coefficient =
					level > envelope ? attack[band] : release[band];
				envelope =
					flush_denormal(level + (envelope - level) * coefficient);

				const float level_db =
					db_per_log2 * std::log2(std::max(envelope, 1e-9f));
				const float down = soft_knee(level_db - down_threshold);
				const float up = soft_knee(up_threshold - level_db);
				const float gate =
					std::clamp((level_db - gate_low) / (gate_high - gate_low),
							   0.0f,
							   1.0f);

				const float gain_db =
					-down_slope * down
					+ std::min(up_slope * up, max_up_gain) * gate;
				const float gain = std::exp2(gain_db / db_per_log2);

				band_gains[band] += gain_steps[band];
				const float total = gain * band_gains[band];
				output_left += bands[band][0] * total;
				output_right += bands[band][1] * total;
			}

			left[sample] = output_left;
			right[sample] = output_right;
		}

		band_gains = target_gains;
	}

private:
	double sample_rate;
	bool first_block;

	// [channel][crossover]
	std::array<std::array<Crossover, 2>, 2> crossovers;
	std::array<Crossover, 2> aligners;
	std::array<float, band_count> envelopes;
	std::array<float, band_count> band_gains;
};

} // namespace

std::unique_ptr<EffectProcessor> make_multiband_effect(const double sample_rate)
{
	return std::make_unique<MultibandEffect>(sample_rate);
}

} // namespace fmpire
