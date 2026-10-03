#include "reverb.h"

#include "dsp_utils.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace fmpire
{

namespace
{

// parameter order, see reverb_params in fx_types.cpp
enum Param
{
	SIZE,
	DECAY,
	DAMPING,
	PRE_DELAY,
	WIDTH,
	MODULATION,
	MIX,
};

constexpr size_t line_count = 8;
constexpr size_t diffuser_count = 4;

// Delay lengths at 44.1 kHz for size 1, chosen to share no common factors so
// the echoes of the lines don't line up.
constexpr std::array<float, line_count> line_lengths =
	{1051, 1181, 1327, 1493, 1637, 1789, 1951, 2113};
constexpr std::array<size_t, diffuser_count> diffuser_lengths = {142,
																 107,
																 379,
																 277};
constexpr float diffuser_gain = 0.5f;

// the size parameter scales the lengths between these factors
constexpr float min_size_factor = 0.5f;
constexpr float max_size_factor = 1.5f;

// signs the input is distributed to the lines with, so it isn't along the one
// direction the feedback matrix only flips
constexpr std::array<float, line_count> input_signs =
	{1, -1, 1, 1, -1, -1, 1, -1};

constexpr float input_gain = 0.4f;
constexpr float output_gain = 0.5f;

constexpr float max_pre_delay_seconds = 0.2f;
// how far (in samples at 44.1 kHz) the modulation can move a line's length
constexpr float max_modulation = 12.0f;

// An eight line feedback delay network: the input is smeared by a few
// allpasses, fed into the delay lines, and what comes out of the lines is
// damped, attenuated to give the requested decay time and mixed back into all
// lines with a Householder matrix (which keeps the energy, so only the decay
// gain takes it out). Slowly modulated lengths keep the tail from ringing at
// fixed frequencies.
class ReverbEffect : public EffectProcessor
{
public:
	explicit ReverbEffect(const double sample_rate) :
		sample_rate(sample_rate),
		rate_scale(static_cast<float>(sample_rate) / 44100.0f),
		size_slew(smoothing_coefficient(0.25f, sample_rate)),
		pre_delay_line(static_cast<size_t>(max_pre_delay_seconds
										   * static_cast<float>(sample_rate))
					   + 4),
		first_block(true)
	{
		const float modulation_margin = max_modulation * rate_scale + 4.0f;
		for (size_t line = 0; line < line_count; line++)
		{
			lines.emplace_back(static_cast<size_t>(
				line_lengths[line] * max_size_factor * rate_scale
				+ modulation_margin));

			// each line gets its own phase and a rate between 0.1 and 0.4 Hz
			lfo_phase[line] = static_cast<float>(line) / line_count;
			lfo_increment[line] = (0.1f + 0.043f * static_cast<float>(line))
								/ static_cast<float>(sample_rate);
		}
		for (const size_t length : diffuser_lengths)
		{
			diffusers.emplace_back(static_cast<size_t>(length * rate_scale) + 1,
								   diffuser_gain);
		}
		reset();
	}

	void reset() override
	{
		pre_delay_line.clear();
		for (DelayLine& line : lines)
		{
			line.clear();
		}
		for (Allpass& diffuser : diffusers)
		{
			diffuser.clear();
		}
		damping_state.fill(0.0f);
	}

	void process(float* left,
				 float* right,
				 const size_t n,
				 const float* values,
				 const FxContext&) override
	{
		const float target_size = min_size_factor
								+ (max_size_factor - min_size_factor)
									  * std::clamp(values[SIZE], 0.0f, 1.0f);
		if (first_block)
		{
			first_block = false;
			size_factor = target_size;
		}

		const float decay = std::clamp(values[DECAY], 0.2f, 20.0f);
		const float damping = one_pole_coefficient(
			std::clamp(values[DAMPING],
					   1000.0f,
					   0.45f * static_cast<float>(sample_rate)),
			sample_rate);
		const float pre_delay = std::clamp(
			values[PRE_DELAY] * 0.001f * static_cast<float>(sample_rate),
			1.0f,
			max_pre_delay_seconds * static_cast<float>(sample_rate));
		const float width = std::clamp(values[WIDTH], 0.0f, 1.0f);
		const float modulation_depth =
			std::clamp(values[MODULATION], 0.0f, 1.0f) * max_modulation
			* rate_scale;

		// the gain that takes a line 60 dB down after the decay time, for the
		// length it has at the start of the block
		std::array<float, line_count> decay_gain;
		for (size_t line = 0; line < line_count; line++)
		{
			const float length = line_lengths[line] * size_factor * rate_scale;
			decay_gain[line] = std::pow(
				10.0f,
				-3.0f * length / (decay * static_cast<float>(sample_rate)));
		}

		for (size_t sample = 0; sample < n; sample++)
		{
			size_factor += (target_size - size_factor) * size_slew;

			const float input = 0.5f * (left[sample] + right[sample]);
			float diffused = pre_delay_line.read(pre_delay);
			pre_delay_line.push(input);
			for (Allpass& diffuser : diffusers)
			{
				diffused = diffuser.process(diffused);
			}

			std::array<float, line_count> outputs;
			float sum = 0.0f;
			for (size_t line = 0; line < line_count; line++)
			{
				lfo_phase[line] += lfo_increment[line];
				lfo_phase[line] -= std::floor(lfo_phase[line]);

				const float length =
					line_lengths[line] * size_factor * rate_scale
					+ modulation_depth
						  * std::sin(2.0f * std::numbers::pi_v<float>
									 * lfo_phase[line]);
				outputs[line] = lines[line].read(std::max(length, 1.0f));

				damping_state[line] +=
					damping * (outputs[line] - damping_state[line]);
				damping_state[line] = flush_denormal(damping_state[line]);
				sum += damping_state[line] * decay_gain[line];
			}

			// Householder: every line gets its own value minus 2/N of the sum
			const float mixed_sum = sum * (2.0f / line_count);
			for (size_t line = 0; line < line_count; line++)
			{
				const float fed_back =
					damping_state[line] * decay_gain[line] - mixed_sum;
				lines[line].push(flush_denormal(
					fed_back + diffused * input_gain * input_signs[line]));
			}

			// even lines to the left, odd ones to the right
			const float wet_left =
				output_gain
				* (outputs[0] - outputs[2] + outputs[4] - outputs[6]);
			const float wet_right =
				output_gain
				* (outputs[1] - outputs[3] + outputs[5] - outputs[7]);

			const float middle = 0.5f * (wet_left + wet_right);
			const float side = 0.5f * (wet_left - wet_right) * width;
			left[sample] = middle + side;
			right[sample] = middle - side;
		}
	}

private:
	double sample_rate;
	float rate_scale;
	float size_slew;
	DelayLine pre_delay_line;
	bool first_block;

	std::vector<DelayLine> lines;
	std::vector<Allpass> diffusers;

	// the smoothed size parameter, as a factor of the line lengths
	float size_factor = 1.0f;

	std::array<float, line_count> lfo_phase;
	std::array<float, line_count> lfo_increment;
	std::array<float, line_count> damping_state;
};

} // namespace

std::unique_ptr<EffectProcessor> make_reverb_effect(const double sample_rate)
{
	return std::make_unique<ReverbEffect>(sample_rate);
}

} // namespace fmpire
