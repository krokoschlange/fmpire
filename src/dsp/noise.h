#ifndef NOISE_H_INCLUDED
#define NOISE_H_INCLUDED

#include "noise_types.h"

#include <cstdint>

namespace fmpire
{

// A fast white noise source (xorshift32): uniform in [-1, 1).
class NoiseSource
{
public:
	void seed(const uint32_t value)
	{
		state = value != 0 ? value : 0x9e3779b9u;
	}

	inline float white()
	{
		state ^= state << 13;
		state ^= state >> 17;
		state ^= state << 5;
		return static_cast<float>(static_cast<int32_t>(state))
			 * (1.0f / 2147483648.0f);
	}

private:
	uint32_t state = 0x9e3779b9u;
};

// The filter state that colours white noise; one per noise stream. All types
// come out at about the level of white noise (RMS) so switching between them
// doesn't change the loudness much.
struct NoiseColor
{
	float pink0 = 0.0f;
	float pink1 = 0.0f;
	float pink2 = 0.0f;
	float brown = 0.0f;
	float last_white = 0.0f;
	float last_pink = 0.0f;

	void reset() { *this = NoiseColor(); }

	inline float next(const NoiseType type, NoiseSource& source)
	{
		const float white = source.white();
		switch (type)
		{
		case NoiseType::PINK:
			return pink(white);
		case NoiseType::BROWN:
			// leaky integrator
			brown = (brown + white * 0.02f) / 1.02f;
			return brown * brown_gain;
		case NoiseType::BLUE:
		{
			// the difference of two neighbouring pink samples: +3 dB/octave
			const float now = pink(white);
			const float out = (now - last_pink) * blue_gain;
			last_pink = now;
			return out;
		}
		case NoiseType::VIOLET:
		{
			// the difference of two neighbouring white samples: +6 dB/octave
			const float out = (white - last_white) * violet_gain;
			last_white = white;
			return out;
		}
		default:
			return white;
		}
	}

private:
	// gains that bring the RMS to that of white noise, measured
	static constexpr float pink_gain = 0.337f;
	static constexpr float brown_gain = 10.08f;
	static constexpr float blue_gain = 1.66f;
	static constexpr float violet_gain = 0.707f;

	// Paul Kellet's economy pink noise filter
	inline float pink(const float white)
	{
		pink0 = 0.99765f * pink0 + white * 0.0990460f;
		pink1 = 0.96300f * pink1 + white * 0.2965164f;
		pink2 = 0.57000f * pink2 + white * 1.0526913f;
		return (pink0 + pink1 + pink2 + white * 0.1848f) * pink_gain;
	}
};

} // namespace fmpire

#endif // NOISE_H_INCLUDED
