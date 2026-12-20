#ifndef FX_CHAIN_H_INCLUDED
#define FX_CHAIN_H_INCLUDED

#include "defines.h"
#include "global_params.h"
#include "lfo_clock.h"
#include "mod_source.h"
#include "modulator_voice.h"
#include "patch.h"

#include <array>
#include <bitset>
#include <cstdint>
#include <vector>

namespace fmpire
{

// Runs the effects of a patch, in the patch's order, over the mixed output of
// the voices, and applies the master volume after them. Audio thread only. The
// effects themselves (and their memory) live in the patch's FxInstances, the
// chain only drives them.
//
// The effects come after the voices, so there is no voice whose modulators
// could drive their parameters. The chain has a playback state of its own for
// every modulator instead (like one more voice that is always there): the
// LFOs and envelopes restart with every new note and release when the last key
// is let go; velocity, key and poly aftertouch are those of the newest note.
// Like in the voices, a legato note (portamento gliding on) doesn't restart
// them.
//
// The same modulation drives the global settings (TargetType::GLOBAL_PARAM):
// the master volume is applied here, the portamento time is read from
// get_global_offset when a note starts.
class FXChain
{
public:
	explicit FXChain(const GlobalSources& global_sources);
	virtual ~FXChain() noexcept;

	// Has to run every block, also when no voice is sounding, so the tails of
	// delays and reverbs keep ringing.
	void run(const Patch& patch,
			 float** inout,
			 const uint32_t frames,
			 const float bpm,
			 const float sample_rate,
			 const LfoClock& lfo_clock);

	// Clears the memory of all effects of the patch.
	void reset(const Patch& patch);

	// The notes that are played. Called from the MIDI handling of a block,
	// before run(); the modulators react at the start of run(). A legato note
	// carries on the voice of a held key instead of starting one.
	void note_on(const int note, const float velocity, const bool legato);
	void note_off(const int note);
	void all_notes_off();
	void set_poly_pressure(const int note, const float pressure);

	// What the routes added to an effect parameter (see fx_target_object) in
	// the last block, in knob units before clamping; for showing it in the UI.
	float get_modulation_offset(const size_t target_object) const;

	// The same for a global setting (a GlobalParam), in normalized units.
	float get_global_offset(const size_t param) const;

	// The playhead of modulator `id` in the chain's own playback state, or -1
	// if it isn't playing (the chain only plays the modulators while effect
	// parameters are routed).
	float get_playhead(const Patch& patch, const size_t id) const;

private:
	const GlobalSources& globals;
	VoiceSources sources;

	std::vector<ModulatorVoice> modulator_voices;

	std::bitset<128> held_notes;
	int last_note;
	bool restart_pending;
	bool release_pending;

	// per effect parameter: slot * FMPIRE_FX_MAX_PARAMS + parameter
	std::array<float, FMPIRE_FX_MAX_SLOTS * FMPIRE_FX_MAX_PARAMS> offsets;
	// per GlobalParam
	std::array<float, global_param_count> global_offsets;
	// the master gain reached, which each block moves towards its target
	float master_gain;
	bool offsets_cleared;
	// whether the modulators were advanced in the last block
	bool running;

	// Brings the modulators in line with the patch and the notes since the
	// last block. Grows the playback state if the patch has more modulators
	// than ever before (the only allocation on the audio thread, like in
	// Voice::set_patch).
	void update_modulators(const Patch& patch, const float sample_rate);

	// The master volume (modulated) for the block that starts at `start`.
	void apply_master_volume(const Patch& patch,
							 float** inout,
							 const size_t start,
							 const size_t n);

	// Advances the modulators by `n` samples and works out what the routes add
	// to the effect and global parameters for the block.
	void update_modulation(const Patch& patch,
						   const size_t start,
						   const size_t n,
						   const float bpm,
						   const LfoClock& lfo_clock);
};

} // namespace fmpire

#endif // FX_CHAIN_H_INCLUDED
