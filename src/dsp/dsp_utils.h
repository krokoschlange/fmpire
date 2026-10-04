#ifndef DSP_UTILS_H_INCLUDED
#define DSP_UTILS_H_INCLUDED

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

#include "utils.h"

namespace fmpire
{

// Keeps the tiny values that decaying feedback paths end up with from turning
// into denormals (which are very slow on some CPUs).
inline float flush_denormal(const float value)
{
	return std::fabs(value) < 1e-20f ? 0.0f : value;
}

// Coefficient of a one-pole smoother that reaches ~63% of a step after
// `seconds`.
inline float smoothing_coefficient(const float seconds,
								   const double sample_rate)
{
	return 1.0f - std::exp(-1.0f / (seconds * static_cast<float>(sample_rate)));
}

// Coefficient of a one-pole low pass with the given cutoff.
inline float one_pole_coefficient(const float cutoff, const double sample_rate)
{
	return 1.0f
		 - std::exp(-2.0f * std::numbers::pi_v<float>
					* cutoff / static_cast<float>(sample_rate));
}

// 2^x with a relative error of about 1e-7, without a library call (x is
// clamped to what a float can hold).
inline float exp2_fast(float x)
{
	x = std::clamp(x, -125.0f, 125.0f);
	const float whole = floor_fast(x + 0.5f);
	const float f = x - whole; // -0.5 .. 0.5
	const float poly =
		1.0f
		+ f
			  * (0.69314718f
				 + f
					   * (0.24022651f
						  + f
								* (0.05550411f
								   + f
										 * (0.00961813f
											+ f
												  * (0.00133336f
													 + f * 0.00015403f)))));
	// 2^whole through the exponent bits
	const int32_t exponent = static_cast<int32_t>(whole) + 127;
	return poly * std::bit_cast<float>(exponent << 23);
}

// sin(2 * pi * turns), with an error below 1e-7, for LFOs of any phase
inline float sin_turns(const float turns)
{
	// to -0.5 .. 0.5, then folded so the angle stays within a quarter turn
	float q = turns - floor_fast(turns + 0.5f);
	q = q > 0.25f ? 0.5f - q : (q < -0.25f ? -0.5f - q : q);
	const float angle = q * (2.0f * std::numbers::pi_v<float>);
	const float squared = angle * angle;
	return angle
		 * (1.0f
			+ squared
				  * (-1.0f / 6.0f
					 + squared
						   * (1.0f / 120.0f
							  + squared
									* (-1.0f / 5040.0f
									   + squared
											 * (1.0f / 362880.0f
												+ squared
													  * (-1.0f
														 / 39916800.0f))))));
}

// tanh with an error around 1e-7 (the sound of a waveshaper is made of what it
// does to the signal, so this one stays as accurate as the library's).
inline float tanh_fast(const float x)
{
	const float e = exp2_fast(std::clamp(x, -9.0f, 9.0f) * 2.8853901f);
	return (e - 1.0f) / (e + 1.0f);
}

inline float db_to_gain(const float db)
{
	return std::pow(10.0f, db / 20.0f);
}

// A ring buffer to read the past from, with linear interpolation for delays
// that aren't a whole number of samples. Allocates only in the constructor.
class DelayLine
{
public:
	explicit DelayLine(const size_t max_delay) :
		write(0)
	{
		size_t size = 4;
		while (size < max_delay + 4)
		{
			size *= 2;
		}
		buffer.assign(size, 0.0f);
		mask = size - 1;
	}

	void clear() { std::fill(buffer.begin(), buffer.end(), 0.0f); }

	void push(const float value)
	{
		buffer[write] = value;
		write = (write + 1) & mask;
	}

	// The sample pushed `delay` pushes ago (1 = the last one), for
	// 1 <= delay <= the max_delay of the constructor.
	float read(const float delay) const
	{
		const size_t whole = static_cast<size_t>(delay);
		const float fraction = delay - static_cast<float>(whole);

		const size_t newer = (write - whole) & mask;
		const size_t older = (newer - 1) & mask;
		return buffer[newer] + (buffer[older] - buffer[newer]) * fraction;
	}

private:
	std::vector<float> buffer;
	size_t mask;
	size_t write;
};

// Schroeder allpass: flat magnitude, smears the phase (and so the transients).
class Allpass
{
public:
	Allpass(const size_t length, const float coefficient) :
		line(length),
		length(static_cast<float>(length)),
		gain(coefficient)
	{
	}

	void clear() { line.clear(); }

	float process(const float input)
	{
		const float delayed = line.read(length);
		const float stored = input + gain * delayed;
		line.push(stored);
		return delayed - gain * stored;
	}

private:
	DelayLine line;
	float length;
	float gain;
};

} // namespace fmpire

#endif // DSP_UTILS_H_INCLUDED
