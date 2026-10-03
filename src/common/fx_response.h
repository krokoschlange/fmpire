#ifndef FX_RESPONSE_H_INCLUDED
#define FX_RESPONSE_H_INCLUDED

#include "biquad.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace fmpire
{

// The parameter order of the filter and the equalizer (see filter_params and
// eq_params in fx_types.cpp), and what is needed to work out their frequency
// response. Shared by the DSP and the UI so the curve that is drawn is the one
// that is heard.

enum FilterParam
{
	FILTER_MODE,
	FILTER_CUTOFF,
	FILTER_RESONANCE,
	FILTER_SLOPE,
	FILTER_DRIVE,
};

enum FilterMode
{
	FILTER_LOW_PASS,
	FILTER_BAND_PASS,
	FILTER_HIGH_PASS,
	FILTER_NOTCH,
};

constexpr float filter_min_cutoff = 20.0f;
constexpr float filter_max_cutoff = 20000.0f;

// Resonance 0..1 maps to Q 0.5..20. A 24 dB filter is two identical stages,
// which multiply their peaks, so each gets a smaller Q to land near the same
// peak height.
inline float filter_stage_q(const float resonance, const bool steep)
{
	const float q = 0.5f * std::pow(40.0f, std::clamp(resonance, 0.0f, 1.0f));
	return steep ? std::max(0.5f, std::sqrt(q * 0.7071f)) : q;
}

// Gain (not in dB) of the filter at `freq`, without the drive.
inline double filter_response(const float* values,
							  const double freq,
							  const double sample_rate)
{
	const int mode = static_cast<int>(values[FILTER_MODE]);
	const bool steep = values[FILTER_SLOPE] >= 0.5f;
	const double k = 1.0 / filter_stage_q(values[FILTER_RESONANCE], steep);

	const double cutoff = std::clamp<double>(
		values[FILTER_CUTOFF],
		filter_min_cutoff,
		std::min<double>(filter_max_cutoff, 0.49 * sample_rate));

	// the filter is the bilinear transform of the analog state variable
	// filter, so the analog response at the frequency ratio of the warped
	// frequencies is its response
	const double x =
		std::tan(std::numbers::pi * std::min(freq, 0.499 * sample_rate)
				 / sample_rate)
		/ std::tan(std::numbers::pi * cutoff / sample_rate);

	const std::complex<double> denominator(1.0 - x * x, x * k);
	std::complex<double> numerator;
	switch (mode)
	{
	case FILTER_LOW_PASS:
		numerator = 1.0;
		break;
	case FILTER_BAND_PASS:
		numerator = std::complex<double>(0.0, x * k);
		break;
	case FILTER_HIGH_PASS:
		numerator = -x * x;
		break;
	default:
		numerator = 1.0 - x * x;
		break;
	}

	const double magnitude = std::abs(numerator / denominator);
	return steep ? magnitude * magnitude : magnitude;
}

enum EqParam
{
	EQ_LOW_FREQ,
	EQ_LOW_GAIN,
	EQ_MID1_FREQ,
	EQ_MID1_GAIN,
	EQ_MID1_Q,
	EQ_MID2_FREQ,
	EQ_MID2_GAIN,
	EQ_MID2_Q,
	EQ_HIGH_FREQ,
	EQ_HIGH_GAIN,
	EQ_OUTPUT,
};

constexpr size_t eq_band_count = 4;

// The sections of the equalizer: low shelf, two peaks, high shelf.
inline BiquadCoefficients eq_band(const float* values,
								  const size_t band,
								  const double sample_rate)
{
	switch (band)
	{
	case 0:
		return biquad_low_shelf(values[EQ_LOW_FREQ],
								values[EQ_LOW_GAIN],
								sample_rate);
	case 1:
		return biquad_peaking(values[EQ_MID1_FREQ],
							  values[EQ_MID1_GAIN],
							  values[EQ_MID1_Q],
							  sample_rate);
	case 2:
		return biquad_peaking(values[EQ_MID2_FREQ],
							  values[EQ_MID2_GAIN],
							  values[EQ_MID2_Q],
							  sample_rate);
	default:
		return biquad_high_shelf(values[EQ_HIGH_FREQ],
								 values[EQ_HIGH_GAIN],
								 sample_rate);
	}
}

// Gain (not in dB) of the equalizer at `freq`, including the output gain.
inline double eq_response(const float* values,
						  const double freq,
						  const double sample_rate)
{
	double gain = std::pow(10.0, values[EQ_OUTPUT] / 20.0);
	for (size_t band = 0; band < eq_band_count; band++)
	{
		gain *= biquad_magnitude_at(eq_band(values, band, sample_rate),
									freq,
									sample_rate);
	}
	return gain;
}

} // namespace fmpire

#endif // FX_RESPONSE_H_INCLUDED
