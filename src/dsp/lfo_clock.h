#ifndef LFO_CLOCK_H_INCLUDED
#define LFO_CLOCK_H_INCLUDED

#include "modulator.h"

#include <cstddef>
#include <vector>

namespace fmpire
{

// The phase of the LFOs that don't restart with a note: global ones run free
// for the whole plugin, synced ones follow the musical time of the host. All
// voices and the effect chain read the same clock, so they agree on the phase.
// The speed is the base speed of the LFO; modulating it (MOD_FREQ) only works
// for LFOs that start with the note. Audio thread only.
class LfoClock
{
public:
	LfoClock();

	// Start of a block: `quarters` and `seconds` are the host position if the
	// transport is rolling and tells it, negative otherwise (the clock then
	// runs on its own, at the tempo for quarter notes).
	void begin_block(const std::vector<Modulator>& modulators,
					 const size_t frames,
					 const double quarters,
					 const double seconds,
					 const float bpm,
					 const float sample_rate);

	// Phase (0..1) of modulator `id` at a sample of the current block.
	double get_phase(const size_t id, const size_t sample) const;

private:
	struct Entry
	{
		double phase = 0.0; // at the start of the block
		double step = 0.0;  // per sample
	};

	std::vector<Entry> entries;
	std::vector<double> global_phases;
	// the position of a stopped transport, so synced LFOs keep running
	double free_quarters;
	double free_seconds;
};

} // namespace fmpire

#endif // LFO_CLOCK_H_INCLUDED
