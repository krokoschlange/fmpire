#ifndef FX_MODEL_H_INCLUDED
#define FX_MODEL_H_INCLUDED

#include "fx_types.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace fmpire
{
class StateManager;

// The UI's copy of the effect chain: which slots exist, in which order, and
// their settings. It is the only thing the effect widgets edit; it sends the
// `fx/...` state keys itself and is rebuilt from the full state when one is
// loaded (the DSP never echoes single changes back).
class FxModel
{
public:
	struct Listener
	{
		virtual ~Listener() = default;

		// Slots were added, removed, reordered or got another effect, or the
		// whole chain was replaced by a loaded state.
		virtual void on_fx_changed() = 0;

		// The enabled flag or a parameter of slot `id` was edited (this does
		// not mean the structure changed).
		virtual void on_fx_param_changed(const size_t id) {}
	};

	explicit FxModel(StateManager& state_mgr);

	void add_listener(Listener* const listener);
	void remove_listener(Listener* const listener);

	// Replaces the chain by the effect sections of a full state. Stops at the
	// first section that isn't one.
	void parse_state(std::string_view& state);

	// slot ids in processing order
	const std::vector<uint8_t>& get_order() const { return order; }

	bool has_slot(const size_t id) const;
	// only valid if has_slot(id)
	const FxSlotSettings& get_slot(const size_t id) const;

	// false when all slots are in use
	bool add_slot(const FxType type);
	void remove_slot(const size_t id);
	// Resets the parameters to the new effect's defaults.
	void set_type(const size_t id, const FxType type);
	void set_enabled(const size_t id, const bool enabled);
	// `value` is the actual value in the unit of the parameter (not normalized)
	void set_param(const size_t id, const size_t index, const float value);
	// moves the slot `steps` places later (negative: earlier) in the chain
	void move_slot(const size_t id, const int steps);

private:
	struct Slot
	{
		bool exists = false;
		FxSlotSettings settings;
	};

	StateManager& state_manager;
	std::array<Slot, FMPIRE_FX_MAX_SLOTS> slots;
	std::vector<uint8_t> order;
	std::vector<Listener*> listeners;

	std::string slot_key(const size_t id, const std::string& sub_key) const;
	void send_slot(const size_t id);
	void send_order();
	void notify();
	void notify_param(const size_t id);
};

} // namespace fmpire

#endif // FX_MODEL_H_INCLUDED
