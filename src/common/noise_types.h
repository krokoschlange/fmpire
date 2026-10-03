#ifndef NOISE_TYPES_H_INCLUDED
#define NOISE_TYPES_H_INCLUDED

#include <array>
#include <cstddef>
#include <cstdint>

namespace fmpire
{

// The kinds of noise an oscillator in noise mode can produce. Append only: the
// index is stored in the state.
enum class NoiseType : uint8_t
{
	WHITE,  // flat spectrum
	PINK,   // -3 dB/octave
	BROWN,  // -6 dB/octave
	BLUE,   // +3 dB/octave
	VIOLET, // +6 dB/octave
	COUNT
};

constexpr size_t noise_type_count = static_cast<size_t>(NoiseType::COUNT);

constexpr std::array<const char*, noise_type_count> noise_type_names =
	{"White", "Pink", "Brown", "Blue", "Violet"};

} // namespace fmpire

#endif // NOISE_TYPES_H_INCLUDED
