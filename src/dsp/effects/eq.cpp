#include "eq.h"

#include "biquad.h"
#include "dsp_utils.h"
#include "fx_response.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace fmpire
{

namespace
{

constexpr size_t band_count = 4;

// One biquad per channel. The coefficients glide from the previous block's to
// the new ones so moving a knob or a modulation doesn't click.
struct Band
{
	BiquadCoefficients current;
	BiquadCoefficients target;
	std::array<float, 2> z1{};
	std::array<float, 2> z2{};
};

class EqEffect : public EffectProcessor
{
public:
	explicit EqEffect(const double sample_rate) :
		sample_rate(sample_rate),
		first_block(true)
	{
		reset();
	}

	void reset() override
	{
		for (Band& band : bands)
		{
			band.z1.fill(0.0f);
			band.z2.fill(0.0f);
		}
	}

	void process(float* left,
				 float* right,
				 const size_t n,
				 const float* values,
				 const FxContext&) override
	{
		for (size_t index = 0; index < band_count; index++)
		{
			bands[index].target = eq_band(values, index, sample_rate);
		}
		const float target_output = db_to_gain(values[EQ_OUTPUT]);

		if (first_block)
		{
			first_block = false;
			for (Band& band : bands)
			{
				band.current = band.target;
			}
			output = target_output;
		}

		const float inverse_n = 1.0f / static_cast<float>(n);
		std::array<BiquadCoefficients, band_count> steps;
		for (size_t index = 0; index < band_count; index++)
		{
			const BiquadCoefficients& from = bands[index].current;
			const BiquadCoefficients& to = bands[index].target;
			steps[index].b0 = (to.b0 - from.b0) * inverse_n;
			steps[index].b1 = (to.b1 - from.b1) * inverse_n;
			steps[index].b2 = (to.b2 - from.b2) * inverse_n;
			steps[index].a1 = (to.a1 - from.a1) * inverse_n;
			steps[index].a2 = (to.a2 - from.a2) * inverse_n;
		}
		const float output_step = (target_output - output) * inverse_n;

		float* const channels[2] = {left, right};
		for (size_t sample = 0; sample < n; sample++)
		{
			output += output_step;

			for (size_t index = 0; index < band_count; index++)
			{
				Band& band = bands[index];
				BiquadCoefficients& c = band.current;
				const BiquadCoefficients& step = steps[index];
				c.b0 += step.b0;
				c.b1 += step.b1;
				c.b2 += step.b2;
				c.a1 += step.a1;
				c.a2 += step.a2;

				for (size_t channel = 0; channel < 2; channel++)
				{
					// transposed direct form II
					const float input = channels[channel][sample];
					const float result = c.b0 * input + band.z1[channel];
					band.z1[channel] = flush_denormal(
						c.b1 * input - c.a1 * result + band.z2[channel]);
					band.z2[channel] =
						flush_denormal(c.b2 * input - c.a2 * result);
					channels[channel][sample] = result;
				}
			}

			channels[0][sample] *= output;
			channels[1][sample] *= output;
		}

		for (Band& band : bands)
		{
			band.current = band.target;
		}
		output = target_output;
	}

private:
	double sample_rate;
	bool first_block;
	float output = 1.0f;
	std::array<Band, band_count> bands;
};

} // namespace

std::unique_ptr<EffectProcessor> make_eq_effect(const double sample_rate)
{
	return std::make_unique<EqEffect>(sample_rate);
}

} // namespace fmpire
