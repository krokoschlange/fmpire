#ifndef WAVETABLE_H_INCLUDED
#define WAVETABLE_H_INCLUDED

#include "ref_counted.h"
#include "utils.h"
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

	// Linearly interpolated in both directions, like
	// sample(position, phase, true, true). `phase` has to be in [0, 1].
	inline float sample_row(const Row& at, const float phase) const
	{
		const float scaled = phase * width_float;
		// the unsigned compare also catches negative values and NaN
		uint32_t index = static_cast<uint32_t>(static_cast<int>(scaled));
		if (index > last_phase)
		{
			index = last_phase;
		}
		const float fraction = scaled - static_cast<float>(index);

		const float lower0 = at.lower[index];
		const float lower1 = at.lower[index + 1];
		const float upper0 = at.upper[index];
		const float upper1 = at.upper[index + 1];
		const float lower = lower0 + (lower1 - lower0) * fraction;
		const float upper = upper0 + (upper1 - upper0) * fraction;
		return lower + (upper - lower) * at.fraction;
	}

	void get_size(size_t& w, size_t& h) const;

	void update(uint32_t w, uint32_t h, std::vector<float>&& d);

private:
	// `height` rows of `stride` (= width + 1) samples: every row repeats its
	// first sample at the end, so interpolating at the end of a cycle needs no
	// wrap around.
	std::vector<float> data;
	size_t width;
	size_t height;
	size_t stride;
	float width_float;
	uint32_t last_phase;
};


} // namespace fmpire

#endif // WAVETABLE_H_INCLUDED
