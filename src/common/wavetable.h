#ifndef WAVETABLE_H_INCLUDED
#define WAVETABLE_H_INCLUDED

#include "ref_counted.h"
#include "utils.h"
#include <bit>
#include <cstdint>
#include <vector>

namespace fmpire
{

class Wavetable : public RefCounted
{
public:
	Wavetable();
	virtual ~Wavetable() noexcept;

	float sample(const float position,
				 const float phase,
				 const bool interp_waves = true,
				 const bool interp_phase = false) const;

	// What a lookup needs from the wavetable position: the two rows to
	// interpolate between and how far between them. It is the same for every
	// voice that plays at that position, so it is worked out once and each
	// voice then only does the (cheap) phase part with sample_row().
	struct Row
	{
		const float* lower = nullptr;
		const float* upper = nullptr;
		float fraction = 0.0f;

		// false for an empty wavetable, which only plays silence
		explicit operator bool() const { return lower != nullptr; }
	};

	Row row(const float position) const;

	// Which band limited copy of the table a note plays, so that no harmonic
	// of the waveform folds back into the audible range. Level 0 is the table
	// itself, every further level keeps half as many harmonics.
	struct Band
	{
		size_t offset = 0;  // of the level, from the pointers of a Row
		float blend = 0.0f; // how far towards the level after it
	};

	// `ratio` is the frequency of the note divided by the highest frequency a
	// harmonic may have. Always level 0 for a table without levels.
	inline Band band(const float ratio) const
	{
		// how many times too many harmonics level 0 has
		const float excess = ratio * harmonics_float;
		const uint32_t bits = std::bit_cast<uint32_t>(excess);
		// the level is the exponent, rounded up
		const int level = static_cast<int>(bits >> 23) - 126;

		Band result;
		if (level >= static_cast<int>(last_level))
		{
			result.offset = last_level * level_size;
		}
		else if (level >= 0)
		{
			result.offset = static_cast<size_t>(level) * level_size;
			// Over the last part of a level, fade to the next one, so a glide
			// switches without a step. The mantissa (1..2) says how far up in
			// the level the note is.
			const float mantissa =
				std::bit_cast<float>((bits & 0x007fffffu) | 0x3f800000u);
			if (mantissa > fade_start)
			{
				result.blend = (mantissa - fade_start) / (2.0f - fade_start);
			}
		}
		return result;
	}

	// Linearly interpolated in both directions, like
	// sample(position, phase, true, true). `phase` has to be in [0, 1].
	inline float sample_row(const Row& at, const float phase) const
	{
		return sample_row(at, phase, Band());
	}

	inline float sample_row(const Row& at,
							const float phase,
							const Band& band) const
	{
		const float scaled = phase * width_float;
		// the unsigned compare also catches negative values and NaN
		uint32_t index = static_cast<uint32_t>(static_cast<int>(scaled));
		if (index > last_phase)
		{
			index = last_phase;
		}
		const float fraction = scaled - static_cast<float>(index);
		const size_t first = band.offset + index;

		float result = interpolate(at, first, fraction);
		if (band.blend > 0.0f)
		{
			const float next = interpolate(at, first + level_size, fraction);
			result += (next - result) * band.blend;
		}
		return result;
	}

	void get_size(size_t& w, size_t& h) const;

	// `band_limit` also builds the levels for band(), which only playback
	// needs.
	void update(uint32_t w,
				uint32_t h,
				std::vector<float>&& d,
				bool band_limit = false);

private:
	// where in a level (as a mantissa, 1..2) the fade to the next one starts:
	// an eighth of an octave before its end
	static constexpr float fade_start = 1.834f;

	// The levels one after the other, each `height` rows of `stride`
	// (= width + 1) samples: every row repeats its first sample at the end, so
	// interpolating at the end of a cycle needs no wrap around.
	std::vector<float> data;
	size_t width;
	size_t height;
	size_t stride;
	float width_float;
	uint32_t last_phase;
	size_t level_size;
	uint32_t last_level;
	float harmonics_float; // of level 0

	inline float interpolate(const Row& at,
							 const size_t index,
							 const float fraction) const
	{
		const float lower0 = at.lower[index];
		const float lower1 = at.lower[index + 1];
		const float upper0 = at.upper[index];
		const float upper1 = at.upper[index + 1];
		const float lower = lower0 + (lower1 - lower0) * fraction;
		const float upper = upper0 + (upper1 - upper0) * fraction;
		return lower + (upper - lower) * at.fraction;
	}

	// fills the levels after the first one
	void build_levels();
};


} // namespace fmpire

#endif // WAVETABLE_H_INCLUDED
