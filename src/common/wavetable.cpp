#include "wavetable.h"

#include "FftRealPair.hpp"
#include "utils.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace fmpire
{

Wavetable::Wavetable() :
	width(0),
	height(0),
	stride(1),
	width_float(0.0f),
	last_phase(0),
	level_size(0),
	last_level(0),
	harmonics_float(0.0f)
{
}

Wavetable::~Wavetable() noexcept
{
}

Wavetable::Row Wavetable::row(const float position) const
{
	Row at;
	if (data.empty())
	{
		return at;
	}

	const float scaled =
		std::clamp(position, 0.0f, 1.0f) * static_cast<float>(height - 1);
	const size_t lower =
		std::min(static_cast<size_t>(static_cast<int>(scaled)), height - 1);
	const size_t upper = std::min(lower + 1, height - 1);
	at.lower = data.data() + lower * stride;
	at.upper = data.data() + upper * stride;
	at.fraction = scaled - static_cast<float>(lower);
	return at;
}

float Wavetable::sample(const float position,
						const float phase,
						const bool interp_waves,
						const bool interp_phase) const
{
	const Row at = row(position);
	if (!at)
	{
		return 0;
	}

	// any phase is fine (phase modulation goes below 0 and above 1)
	const float wrapped_phase = wrap_unit(phase);

	if (interp_waves && interp_phase)
	{
		return sample_row(at, wrapped_phase);
	}

	const float scaled = wrapped_phase * width_float;
	const uint32_t index =
		std::min(static_cast<uint32_t>(static_cast<int>(scaled)), last_phase);
	if (interp_waves)
	{
		return lerp(at.lower[index], at.upper[index], at.fraction);
	}
	if (interp_phase)
	{
		return lerp(at.lower[index],
					at.lower[index + 1],
					scaled - static_cast<float>(index));
	}
	return at.lower[index];
}

void Wavetable::get_size(size_t& w, size_t& h) const
{
	w = width;
	h = height;
}

void Wavetable::update(uint32_t w,
					   uint32_t h,
					   std::vector<float>&& d,
					   bool band_limit)
{
	width = w;
	height = h;
	stride = static_cast<size_t>(w) + 1;
	width_float = static_cast<float>(w);
	last_phase = w > 0 ? w - 1 : 0;
	level_size = stride * h;
	last_level = 0;
	harmonics_float = static_cast<float>(w / 2);

	if (w == 0 || h == 0 || d.size() < static_cast<size_t>(w) * h)
	{
		data.clear();
		return;
	}

	// down to the level with only the fundamental
	if (band_limit)
	{
		while ((w / 2) >> (last_level + 1) > 0)
		{
			last_level++;
		}
	}

	data.resize(level_size * (last_level + 1));
	for (size_t y = 0; y < h; y++)
	{
		const float* const source = d.data() + y * w;
		float* const target = data.data() + y * stride;
		std::copy(source, source + w, target);
		target[w] = source[0];
	}

	if (last_level > 0)
	{
		build_levels();
	}
}

void Wavetable::build_levels()
{
	std::vector<double> spectrum_real, spectrum_imag, real, imag;
	for (size_t y = 0; y < height; y++)
	{
		const float* const source = data.data() + y * stride;
		spectrum_real.assign(source, source + width);
		spectrum_imag.assign(width, 0.0);
		Fft::transform(spectrum_real, spectrum_imag);

		for (size_t level = 1; level <= last_level; level++)
		{
			// the harmonics that stay, and their mirror images
			const size_t harmonics = (width / 2) >> level;
			real = spectrum_real;
			imag = spectrum_imag;
			std::fill(real.begin() + harmonics + 1,
					  real.end() - harmonics,
					  0.0);
			std::fill(imag.begin() + harmonics + 1,
					  imag.end() - harmonics,
					  0.0);
			Fft::inverseTransform(real, imag);

			float* const target = data.data() + level * level_size + y * stride;
			for (size_t x = 0; x < width; x++)
			{
				// the inverse transform doesn't scale
				target[x] = static_cast<float>(real[x] / width);
			}
			target[width] = target[0];
		}
	}
}


} // namespace fmpire
