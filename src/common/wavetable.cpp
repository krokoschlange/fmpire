#include "wavetable.h"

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
	last_phase(0)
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

void Wavetable::update(uint32_t w, uint32_t h, std::vector<float>&& d)
{
	width = w;
	height = h;
	stride = static_cast<size_t>(w) + 1;
	width_float = static_cast<float>(w);
	last_phase = w > 0 ? w - 1 : 0;

	if (w == 0 || h == 0 || d.size() < static_cast<size_t>(w) * h)
	{
		data.clear();
		return;
	}

	data.resize(stride * h);
	for (size_t y = 0; y < h; y++)
	{
		const float* const source = d.data() + y * w;
		float* const target = data.data() + y * stride;
		std::copy(source, source + w, target);
		target[w] = source[0];
	}
}


} // namespace fmpire
