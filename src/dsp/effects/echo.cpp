#include "echo.h"

#include "dsp_utils.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace fmpire
{

namespace
{

// parameter order, see echo_params in fx_types.cpp
enum Param
{
	TIME,
	FEEDBACK,
	TONE,
	LOW_CUT,
	MIX,
	PING_PONG,
	SYNC,
	DIVISION,
};

constexpr float max_delay_seconds = 5.0f;
constexpr float max_feedback = 0.95f;

// lengths of the note choices of the Division parameter, in quarter notes
constexpr float division_beats[] =
	{0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 4.0f};

class EchoEffect : public EffectProcessor
{
public:
	explicit EchoEffect(const double sample_rate) :
		sample_rate(sample_rate),
		max_delay(max_delay_seconds * static_cast<float>(sample_rate)),
		slew(smoothing_coefficient(0.08f, sample_rate)),
		left_line(static_cast<size_t>(max_delay) + 4),
		right_line(static_cast<size_t>(max_delay) + 4),
		first_block(true)
	{
		reset();
	}

	void reset() override
	{
		left_line.clear();
		right_line.clear();
		low_pass.fill(0.0f);
		high_pass.fill(0.0f);
	}

	void process(float* left,
				 float* right,
				 const size_t n,
				 const float* values,
				 const FxContext& context) override
	{
		float seconds = values[TIME] * 0.001f;
		if (values[SYNC] >= 0.5f)
		{
			const size_t division =
				std::clamp<size_t>(static_cast<size_t>(values[DIVISION]),
								   0,
								   std::size(division_beats) - 1);
			seconds =
				division_beats[division] * 60.0f / std::max(context.bpm, 1.0f);
		}
		const float target_delay =
			std::clamp(seconds * static_cast<float>(sample_rate),
					   2.0f,
					   max_delay);

		const float feedback = std::clamp(values[FEEDBACK], 0.0f, max_feedback);
		const float nyquist_limit = 0.45f * static_cast<float>(sample_rate);
		const float low_pass_coefficient =
			one_pole_coefficient(std::clamp(values[TONE], 20.0f, nyquist_limit),
								 sample_rate);
		const float high_pass_coefficient = one_pole_coefficient(
			std::clamp(values[LOW_CUT], 20.0f, nyquist_limit),
			sample_rate);
		const bool ping_pong = values[PING_PONG] >= 0.5f;

		if (first_block)
		{
			first_block = false;
			delay = target_delay;
		}

		for (size_t sample = 0; sample < n; sample++)
		{
			// the delay time glides (and changes the pitch of what rings) so a
			// jump of the knob or the tempo doesn't click
			delay += (target_delay - delay) * slew;

			const float echo_left = left_line.read(delay);
			const float echo_right = right_line.read(delay);

			const float repeat_left = filter(0,
											 echo_left,
											 low_pass_coefficient,
											 high_pass_coefficient);
			const float repeat_right = filter(1,
											  echo_right,
											  low_pass_coefficient,
											  high_pass_coefficient);

			if (ping_pong)
			{
				// the input goes into the left line only, then the repeats
				// bounce between the lines
				left_line.push(0.5f * (left[sample] + right[sample])
							   + feedback * repeat_right);
				right_line.push(feedback * repeat_left);
			}
			else
			{
				left_line.push(left[sample] + feedback * repeat_left);
				right_line.push(right[sample] + feedback * repeat_right);
			}

			left[sample] = echo_left;
			right[sample] = echo_right;
		}
	}

private:
	double sample_rate;
	float max_delay;
	float slew;
	DelayLine left_line;
	DelayLine right_line;
	bool first_block;

	// the smoothed delay time, in samples
	float delay = 2.0f;

	// the filters in the feedback path, per channel
	std::array<float, 2> low_pass;
	std::array<float, 2> high_pass;

	float filter(const size_t channel,
				 const float input,
				 const float low_pass_coefficient,
				 const float high_pass_coefficient)
	{
		low_pass[channel] += low_pass_coefficient * (input - low_pass[channel]);
		low_pass[channel] = flush_denormal(low_pass[channel]);

		// a high pass is the input minus its own low pass
		high_pass[channel] +=
			high_pass_coefficient * (low_pass[channel] - high_pass[channel]);
		high_pass[channel] = flush_denormal(high_pass[channel]);

		return low_pass[channel] - high_pass[channel];
	}
};

} // namespace

std::unique_ptr<EffectProcessor> make_echo_effect(const double sample_rate)
{
	return std::make_unique<EchoEffect>(sample_rate);
}

} // namespace fmpire
