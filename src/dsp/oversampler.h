#ifndef OVERSAMPLER_H_INCLUDED
#define OVERSAMPLER_H_INCLUDED

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace fmpire
{

// Doubles the sample rate for one channel and brings it back down, so a
// nonlinear process in between (a waveshaper) creates its harmonics at the
// higher rate, where the ones above the old Nyquist frequency are filtered out
// instead of folding back into the audible range. Two of them in a row make 4x.
//
// Both directions use the same linear phase halfband FIR filter (a Kaiser
// windowed sinc): every other tap is zero, and the odd output of the upsampler
// is just a delayed copy of the input, so each direction takes about half the
// taps of the filter. The pair delays the signal by latency() samples.
//
// Usage per sample: up(in, a, b), process a and b (in this order), then
// out = down(a, b).
class HalfbandStage
{
public:
	// half_length must be odd; the filter has 2 * half_length + 1 taps. More
	// taps make the transition between pass and stop band narrower (and the
	// latency longer), beta sets how far down the stop band goes.
	HalfbandStage(const size_t half_length, const float beta) :
		half_length(half_length),
		taps(half_length + 1),
		input_history(pow2_at_least(half_length + 1), 0.0f),
		input_mask(input_history.size() - 1),
		input_position(0),
		output_history(pow2_at_least(2 * half_length + 1), 0.0f),
		output_mask(output_history.size() - 1),
		output_position(0)
	{
		// the taps at even indices; the center tap (0.5) is at the odd index
		// half_length
		float sum = 0.0f;
		const float window_scale = 1.0f / bessel_i0(beta);
		for (size_t tap = 0; tap <= half_length; tap++)
		{
			const float offset =
				static_cast<float>(2 * tap) - static_cast<float>(half_length);
			const float position = offset / static_cast<float>(half_length);
			const float window =
				bessel_i0(
					beta
					* std::sqrt(std::max(0.0f, 1.0f - position * position)))
				* window_scale;

			const float argument = std::numbers::pi_v<float> * offset * 0.5f;
			taps[tap] = 0.5f * std::sin(argument) / argument * window;
			sum += taps[tap];
		}

		// a signal at DC has to come out unchanged
		for (float& tap : taps)
		{
			tap *= 0.5f / sum;
		}
	}

	// in samples at the rate the stage is used at (its lower rate)
	size_t latency() const { return half_length; }

	void reset()
	{
		std::fill(input_history.begin(), input_history.end(), 0.0f);
		std::fill(output_history.begin(), output_history.end(), 0.0f);
	}

	// One sample at the lower rate in, two at the higher rate out.
	void up(const float input, float& first, float& second)
	{
		input_position = (input_position + 1) & input_mask;
		input_history[input_position] = input;

		float sum = 0.0f;
		for (size_t tap = 0; tap <= half_length; tap++)
		{
			sum += taps[tap] * input_at(tap);
		}
		first = 2.0f * sum;
		second = input_at((half_length - 1) / 2);
	}

	// Two samples at the higher rate in, one at the lower rate out.
	float down(const float first, const float second)
	{
		push_output(first);

		float sum = 0.5f * output_at(half_length);
		for (size_t tap = 0; tap <= half_length; tap++)
		{
			sum += taps[tap] * output_at(2 * tap);
		}

		push_output(second);
		return sum;
	}

private:
	size_t half_length;
	std::vector<float> taps;

	std::vector<float> input_history;
	size_t input_mask;
	size_t input_position;
	std::vector<float> output_history;
	size_t output_mask;
	size_t output_position;

	static size_t pow2_at_least(const size_t size)
	{
		size_t result = 1;
		while (result < size)
		{
			result *= 2;
		}
		return result;
	}

	// zeroth order modified Bessel function of the first kind
	static float bessel_i0(const float x)
	{
		float sum = 1.0f;
		float term = 1.0f;
		for (int k = 1; k < 50; k++)
		{
			const float factor = x / (2.0f * static_cast<float>(k));
			term *= factor * factor;
			sum += term;
			if (term < 1e-9f * sum)
			{
				break;
			}
		}
		return sum;
	}

	float input_at(const size_t age) const
	{
		return input_history[(input_position - age) & input_mask];
	}

	void push_output(const float value)
	{
		output_position = (output_position + 1) & output_mask;
		output_history[output_position] = value;
	}

	float output_at(const size_t age) const
	{
		return output_history[(output_position - age) & output_mask];
	}
};

} // namespace fmpire

#endif // OVERSAMPLER_H_INCLUDED
