#ifndef FMPIRE_HPP_INCLUDED
#define FMPIRE_HPP_INCLUDED

#include "DistrhoPlugin.hpp"

#include "defines.h"
#include "fx_chain.h"
#include "fx_instance.h"
#include "fx_types.h"
#include "global_params.h"
#include "lfo_clock.h"
#include "mod_source.h"
#include "modulator.h"
#include "oscillator.h"
#include "patch.h"
#include "triple_buffer.h"
#include "voice.h"

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <queue>
#include <vector>

USE_NAMESPACE_DISTRHO

namespace fmpire
{

class FMpire : public Plugin, public Voice::VoiceEndedCallback
{
public:
	FMpire();
	virtual ~FMpire() noexcept;

protected:
	const char* getLabel() const override;
	const char* getDescription() const override;
	const char* getMaker() const override;
	const char* getHomePage() const override;
	const char* getLicense() const override;
	uint32_t getVersion() const override;
	int64_t getUniqueId() const override;

	// The first FMPIRE_MACRO_COUNT parameters are the macros: host-automatable
	// modulation sources that can be routed to any target like an LFO or
	// envelope. After them come FMPIRE_METER_COUNT hidden output parameters,
	// one per route slot, that report to the UI how far the route's target is
	// currently modulated, and FMPIRE_PLAYHEAD_COUNT ones for the playhead of
	// each modulator (see publish_meters). FMPIRE_EXTRA_METER_COUNT more meters
	// follow for the route slots after the first FMPIRE_METER_COUNT. The global
	// settings (master volume, portamento) are state and modulation targets,
	// not parameters.
	void initParameter(uint32_t index, Parameter& parameter) override;
	float getParameterValue(uint32_t index) const override;
	void setParameterValue(uint32_t index, float value) override;

	void initState(uint32_t index, State& state) override;

	String getState(const char* key) const override;
	void setState(const char* key, const char* value) override;

	// The effects are built for one sample rate, so a change rebuilds them
	// (their tails are lost). activate() clears the tails of a new run.
	void activate() override;
	void sampleRateChanged(double new_sample_rate) override;

	void run(const float** inputs,
			 float** outputs,
			 uint32_t frames,
			 const MidiEvent* midiEvents,
			 uint32_t midiEventCount) override;

private:
	// Threading: setState() is called from non-realtime threads (UI, worker,
	// host) at any time, unsynchronized with run(). The audio thread therefore
	// only ever reads a Patch, which is built completely by a state thread and
	// handed over through a triple buffer (so nothing piles up while run() isn't
	// being called). The state side keeps its own copy of the state (the members
	// below `state_mutex`), which is what patches are built from and what
	// getState() serializes.

	bool sync_time;
	uint64_t self_frame;

	// the patch of the block that is being rendered (audio thread)
	const Patch* block_patch;

	// Portamento is monophonic: the keys that are held, in the order they were
	// pressed (the last one sounds), and the voice that plays the sounding
	// one. A key pressed while another is held glides on in that voice (legato),
	// letting go of the sounding key goes back to the one pressed before it.
	// Kept up to date with portamento off, too.
	std::array<uint8_t, 128> held_keys;
	size_t held_key_count;
	Voice* mono_voice;

	GlobalSources global_sources;

	std::array<Voice, FMPIRE_VOICE_COUNT> voices;

	float current_bpm;
	LfoClock lfo_clock;

	FXChain fx_chain;
	std::atomic<bool> fx_reset_pending;

	std::array<Voice*, 128> voice_map;
	std::queue<Voice*> free_voice_queue;

	// the voice the modulation display follows
	Voice* last_started_voice;
	std::array<std::atomic<float>, FMPIRE_ROUTE_METER_COUNT> route_meters;
	std::array<std::atomic<float>, FMPIRE_PLAYHEAD_COUNT> playheads;

	// Audio thread, after the voices ran: reports the modulation for each route
	// slot and the playhead of each modulator in the newest voice (0 and -1
	// when there is no voice).
	void publish_meters(const Patch& patch);

	TripleBuffer<Patch> patches;

	// state side, guarded by state_mutex
	struct ModulatorShadow
	{
		bool exists = false;
		ModulatorSettings settings;
		Curve curve;
		// what the audio side gets: the baked modulator
		Modulator modulator;
	};

	mutable std::mutex state_mutex;
	std::array<OscillatorState, FMPIRE_OSC_COUNT> oscillator_states;
	std::vector<ModulatorShadow> modulator_shadows;
	std::vector<std::optional<RouteSettings>> route_shadows;
	uint32_t modulator_generation;
	GlobalSettings global_shadow;

	// The effect slots by id, and the order of the existing ones in the chain.
	// The instance is the effect's memory: it is created here (not on the audio
	// thread), shared with the patches and run only by the audio thread.
	struct FxShadow
	{
		bool exists = false;
		FxSlotSettings settings;
		std::shared_ptr<FxInstance> instance;
	};

	std::array<FxShadow, FMPIRE_FX_MAX_SLOTS> fx_shadows;
	std::vector<uint8_t> fx_order;
	double fx_sample_rate;

	// Called with state_mutex held.
	bool load_modulator(const size_t id, std::string_view& state);
	void update_modulator(const size_t id);
	void remove_modulator(const size_t id);
	bool load_route(RouteSettings settings);
	void set_modulator_state(std::string_view key, std::string_view& state);
	void set_route_state(std::string_view key, std::string_view& state);

	// Creating a slot that exists with the same effect only updates its
	// settings, so the effect keeps its memory; another effect replaces it.
	void load_fx_slot(const size_t id, const FxSlotSettings& settings);
	// the routes that modulate parameters of the slot
	void remove_routes_of_fx_slot(const size_t id);
	void remove_fx_slot(const size_t id);
	// Ids that don't exist are ignored, existing slots missing in `order` keep
	// their relative order at the end.
	void set_fx_order(const std::vector<uint8_t>& order);
	void set_fx_state(std::string_view key, std::string_view& state);
	void set_global_state(std::string_view key, std::string_view& state);
	void rebuild_fx_instances();
	void restore_everything(std::string_view& state);

	// Rebuilds `patch` completely from the state side.
	void build_patch(Patch& patch) const;

	void on_midi_event(const MidiEvent& event);
	void on_note_off(const uint32_t offset, const int note);
	void on_note_on(const uint32_t offset,
					const int note,
					const float velocity);
	void on_poly_aftertouch(const uint32_t offset,
							const int note,
							const float pressure);
	void on_mono_aftertouch(const uint32_t offset, const float pressure);
	void on_pitch_wheel_change(const uint32_t offset, const float value);

	void on_midi_control(const uint32_t offset,
						 const uint8_t message,
						 const uint8_t value);
	// Portamento: the voice of the sounding key moves on to `note`.
	void glide_mono_voice(const int note);
	void remove_held_key(const int note);
	float portamento_time() const;
	void on_all_sound_off();
	void on_all_notes_off();

	void on_voice_ended(Voice* const voice) override;
};

} // namespace fmpire

START_NAMESPACE_DISTRHO

Plugin* createPlugin()
{
	return new fmpire::FMpire();
}

END_NAMESPACE_DISTRHO

#endif // FMPIRE_HPP_INCLUDED
