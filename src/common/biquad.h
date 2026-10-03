#ifndef BIQUAD_H_INCLUDED
#define BIQUAD_H_INCLUDED

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace fmpire
{

// Normalized coefficients of a second order section (a0 = 1):
// y[n] = b0 x[n] + b1 x[n-1] + b2 x[n-2] - a1 y[n-1] - a2 y[n-2].
// Shared by the equalizer in the DSP and the response display in the UI, so the
// curve shows what is heard. Formulas from the RBJ audio EQ cookbook.
struct BiquadCoefficients
{
	float b0 = 1.0f;
	float b1 = 0.0f;
	float b2 = 0.0f;
	float a1 = 0.0f;
	float a2 = 0.0f;
};

namespace biquad_detail
{

inline BiquadCoefficients normalized(const double b0,
									 const double b1,
									 const double b2,
									 const double a0,
									 const double a1,
									 const double a2)
{
	BiquadCoefficients out;
	out.b0 = static_cast<float>(b0 / a0);
	out.b1 = static_cast<float>(b1 / a0);
	out.b2 = static_cast<float>(b2 / a0);
	out.a1 = static_cast<float>(a1 / a0);
	out.a2 = static_cast<float>(a2 / a0);
	return out;
}

// keeps the frequency below Nyquist, where the formulas break down
inline double w0_of(const double freq, const double sample_rate)
{
	return 2.0 * std::numbers::pi * std::clamp(freq, 1.0, 0.45 * sample_rate)
		 / sample_rate;
}

} // namespace biquad_detail

// Shelf slope of 1 (Q = 1/sqrt(2)): the steepest slope without overshoot.
inline BiquadCoefficients biquad_low_shelf(const double freq,
										   const double gain_db,
										   const double sample_rate)
{
	const double a = std::pow(10.0, gain_db / 40.0);
	const double w0 = biquad_detail::w0_of(freq, sample_rate);
	const double cos_w0 = std::cos(w0);
	const double alpha = std::sin(w0) / std::numbers::sqrt2_v<double>;
	const double beta = 2.0 * std::sqrt(a) * alpha;

	return biquad_detail::normalized(a * ((a + 1) - (a - 1) * cos_w0 + beta),
									 2 * a * ((a - 1) - (a + 1) * cos_w0),
									 a * ((a + 1) - (a - 1) * cos_w0 - beta),
									 (a + 1) + (a - 1) * cos_w0 + beta,
									 -2 * ((a - 1) + (a + 1) * cos_w0),
									 (a + 1) + (a - 1) * cos_w0 - beta);
}

inline BiquadCoefficients biquad_high_shelf(const double freq,
											const double gain_db,
											const double sample_rate)
{
	const double a = std::pow(10.0, gain_db / 40.0);
	const double w0 = biquad_detail::w0_of(freq, sample_rate);
	const double cos_w0 = std::cos(w0);
	const double alpha = std::sin(w0) / std::numbers::sqrt2_v<double>;
	const double beta = 2.0 * std::sqrt(a) * alpha;

	return biquad_detail::normalized(a * ((a + 1) + (a - 1) * cos_w0 + beta),
									 -2 * a * ((a - 1) + (a + 1) * cos_w0),
									 a * ((a + 1) + (a - 1) * cos_w0 - beta),
									 (a + 1) - (a - 1) * cos_w0 + beta,
									 2 * ((a - 1) - (a + 1) * cos_w0),
									 (a + 1) - (a - 1) * cos_w0 - beta);
}

inline BiquadCoefficients biquad_peaking(const double freq,
										 const double gain_db,
										 const double q,
										 const double sample_rate)
{
	const double a = std::pow(10.0, gain_db / 40.0);
	const double w0 = biquad_detail::w0_of(freq, sample_rate);
	const double cos_w0 = std::cos(w0);
	const double alpha = std::sin(w0) / (2.0 * std::max(q, 0.01));

	return biquad_detail::normalized(1 + alpha * a,
									 -2 * cos_w0,
									 1 - alpha * a,
									 1 + alpha / a,
									 -2 * cos_w0,
									 1 - alpha / a);
}

// Gain (not in dB) of the section at `freq`.
inline double biquad_magnitude_at(const BiquadCoefficients& coefficients,
								  const double freq,
								  const double sample_rate)
{
	const double w = 2.0 * std::numbers::pi * freq / sample_rate;
	const std::complex<double> z1 = std::polar(1.0, -w);
	const std::complex<double> z2 = z1 * z1;

	const std::complex<double> numerator =
		static_cast<double>(coefficients.b0)
		+ static_cast<double>(coefficients.b1) * z1
		+ static_cast<double>(coefficients.b2) * z2;
	const std::complex<double> denominator =
		1.0 + static_cast<double>(coefficients.a1) * z1
		+ static_cast<double>(coefficients.a2) * z2;
	return std::abs(numerator / denominator);
}

} // namespace fmpire

#endif // BIQUAD_H_INCLUDED
