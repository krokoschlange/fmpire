#ifndef DSP_UTILS_H_INCLUDED
#define DSP_UTILS_H_INCLUDED

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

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
