#include "chorus.h"

#include "dsp_utils.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace fmpire
{

namespace
{

// parameter order, see chorus_params in fx_types.cpp
enum Param
{
	RATE,
	DEPTH,
	DELAY,
	SPREAD,
	MIX,
	VOICES,
};

constexpr size_t max_voices = 4;

// the longest base delay of the parameter, plus what the modulation adds
constexpr float max_delay_seconds = 0.065f;

// How much of the base delay the modulation can swing at full depth. Below 1
// so the delay never reaches zero.
constexpr float max_depth = 0.9f;

// Each voice is a delay line read at a time that an LFO sweeps around the base
// delay (which makes its pitch wobble); the voices' LFOs run apart in phase and
// the right channel's runs ahead by the spread.
class ChorusEffect : public EffectProcessor
{
public:
	explicit ChorusEffect(const double sample_rate) :
		sample_rate(sample_rate),
		slew(smoothing_coefficient(0.03f, sample_rate)),
		left_line(static_cast<size_t>(max_delay_seconds
									  * static_cast<float>(sample_rate))
				  + 4),
		right_line(static_cast<size_t>(max_delay_seconds
									   * static_cast<float>(sample_rate))
				   + 4),
		first_block(true)
	{
	}

	void reset() override
	{
		left_line.clear();
		right_line.clear();
	}

	void process(float* left,
				 float* right,
				 const size_t n,
				 const float* values,
				 const FxContext&) override
	{
		const float increment = values[RATE] / static_cast<float>(sample_rate);
		const float depth = std::clamp(values[DEPTH], 0.0f, 1.0f) * max_depth;
		const float target_delay =
			values[DELAY] * 0.001f * static_cast<float>(sample_rate);
		const size_t voices =
			std::clamp<size_t>(static_cast<size_t>(values[VOICES]) + 1,
							   1,
							   max_voices);
		const float spread = std::clamp(values[SPREAD], 0.0f, 1.0f) * 0.5f;

		if (first_block)
		{
			first_block = false;
			delay = target_delay;
		}

		const float scale = 1.0f / static_cast<float>(voices);
		for (size_t sample = 0; sample < n; sample++)
		{
			delay += (target_delay - delay) * slew;

			phase += increment;
			phase -= std::floor(phase);

			float sum_left = 0.0f;
			float sum_right = 0.0f;
			for (size_t voice = 0; voice < voices; voice++)
			{
				const float voice_phase =
					phase + static_cast<float>(voice) * scale;
				sum_left += left_line.read(modulated_delay(voice_phase, depth));
				sum_right += right_line.read(
					modulated_delay(voice_phase + spread, depth));
			}

			left_line.push(left[sample]);
			right_line.push(right[sample]);
			left[sample] = sum_left * scale;
			right[sample] = sum_right * scale;
		}
	}

private:
	double sample_rate;
	float slew;
	DelayLine left_line;
	DelayLine right_line;
	bool first_block;

	// the LFO phase (0..1) and the smoothed base delay, in samples
	float phase = 0.0f;
	float delay = 1.0f;

	float modulated_delay(const float lfo_phase, const float depth) const
	{
		const float swing =
			std::sin(2.0f * std::numbers::pi_v<float> * lfo_phase);
		return std::max(delay * (1.0f + depth * swing), 1.0f);
	}
};

} // namespace

std::unique_ptr<EffectProcessor> make_chorus_effect(const double sample_rate)
{
	return std::make_unique<ChorusEffect>(sample_rate);
}

} // namespace fmpire
