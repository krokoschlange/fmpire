#include "fx_model.h"

#include "state_manager.h"
#include "utils.h"

#include <algorithm>
#include <cmath>

namespace fmpire
{

FxModel::FxModel(StateManager& state_mgr) :
	state_manager(state_mgr)
{
}

void FxModel::add_listener(Listener* const listener)
{
	listeners.push_back(listener);
}

void FxModel::remove_listener(Listener* const listener)
{
	listeners.erase(std::remove(listeners.begin(), listeners.end(), listener),
					listeners.end());
}

void FxModel::notify()
{
	const std::vector<Listener*> current = listeners;
	for (Listener* const listener : current)
	{
		listener->on_fx_changed();
	}
}

void FxModel::notify_param(const size_t id)
{
	const std::vector<Listener*> current = listeners;
	for (Listener* const listener : current)
	{
		listener->on_fx_param_changed(id);
	}
}

void FxModel::parse_state(std::string_view& state)
{
	for (Slot& slot : slots)
	{
		slot.exists = false;
	}
	order.clear();

	// like the DSP: the saved order comes first in the state, the slots after
	// it
	std::vector<uint8_t> saved_order;
	while (!state.empty())
	{
		if (state.starts_with(FX_ORDER_DATA_STRING))
		{
			state.remove_prefix(FX_ORDER_DATA_STRING.size());
			saved_order = decode_fx_order(state);
		}
		else if (state.starts_with(FX_DATA_STRING))
		{
			state.remove_prefix(FX_DATA_STRING.size());
			const uint8_t id = decode_fx_id(state);
			FxSlotSettings settings;
			settings.decode(state);

			if (id < slots.size())
			{
				if (!slots[id].exists)
				{
					order.push_back(id);
				}
				slots[id].exists = true;
				slots[id].settings = settings;
			}
		}
		else
		{
			break;
		}
	}

	std::vector<uint8_t> new_order;
	std::array<bool, FMPIRE_FX_MAX_SLOTS> placed{};
	for (const uint8_t id : saved_order)
	{
		if (id < slots.size() && slots[id].exists && !placed[id])
		{
			placed[id] = true;
			new_order.push_back(id);
		}
	}
	for (const uint8_t id : order)
	{
		if (!placed[id])
		{
			placed[id] = true;
			new_order.push_back(id);
		}
	}
	order = std::move(new_order);

	notify();
}

bool FxModel::has_slot(const size_t id) const
{
	return id < slots.size() && slots[id].exists;
}

const FxSlotSettings& FxModel::get_slot(const size_t id) const
{
	return slots[id].settings;
}

std::string FxModel::slot_key(const size_t id, const std::string& sub_key) const
{
	return std::string(KEY_FX_PREFIX) + std::to_string(id) + "/" + sub_key;
}

void FxModel::send_slot(const size_t id)
{
	state_manager.set_state(slot_key(id, KEY_FX_CREATE),
							slots[id].settings.encode());
}

void FxModel::send_order()
{
	state_manager.set_state(std::string(KEY_FX_PREFIX) + KEY_FX_ORDER,
							encode_fx_order(order));
}

bool FxModel::add_slot(const FxType type)
{
	for (size_t id = 0; id < slots.size(); id++)
	{
		if (slots[id].exists)
		{
			continue;
		}

		slots[id].exists = true;
		slots[id].settings = FxSlotSettings(type);
		order.push_back(static_cast<uint8_t>(id));

		// the DSP appends new slots to its order as well
		send_slot(id);
		notify();
		return true;
	}
	return false;
}

void FxModel::remove_slot(const size_t id)
{
	if (!has_slot(id))
	{
		return;
	}

	slots[id].exists = false;
	std::erase(order, static_cast<uint8_t>(id));
	state_manager.get_modulation().remove_routes_of_fx_slot(id);

	state_manager.set_state(slot_key(id, KEY_FX_REMOVE), "");
	notify();
}

void FxModel::set_type(const size_t id, const FxType type)
{
	if (!has_slot(id) || slots[id].settings.type == type)
	{
		return;
	}

	const bool enabled = slots[id].settings.enabled;
	slots[id].settings = FxSlotSettings(type);
	slots[id].settings.enabled = enabled;
	state_manager.get_modulation().remove_routes_of_fx_slot(id);

	send_slot(id);
	notify();
}

void FxModel::set_enabled(const size_t id, const bool enabled)
{
	if (!has_slot(id))
	{
		return;
	}

	slots[id].settings.enabled = enabled;

	const uint8_t value = enabled ? 1 : 0;
	state_manager.set_state(slot_key(id, KEY_FX_ENABLED),
							encode_base64(&value, sizeof(value)));
	notify_param(id);
}

void FxModel::set_param(const size_t id, const size_t index, const float value)
{
	if (!has_slot(id) || !std::isfinite(value))
	{
		return;
	}

	FxSlotSettings& settings = slots[id].settings;
	const FxTypeInfo& info = fx_type_info(settings.type);
	if (index >= info.param_count)
	{
		return;
	}

	const FxParamInfo& param = info.params[index];
	settings.values[index] = std::clamp(value, param.min, param.max);

	state_manager.set_state(
		slot_key(id, std::string(KEY_FX_PARAM) + std::to_string(index)),
		encode_base64(reinterpret_cast<const uint8_t*>(&value), sizeof(value)));
	notify_param(id);
}

void FxModel::move_slot(const size_t id, const int steps)
{
	const auto found = std::find(order.begin(), order.end(), id);
	if (found == order.end())
	{
		return;
	}

	const int position = static_cast<int>(found - order.begin());
	const int target =
		std::clamp(position + steps, 0, static_cast<int>(order.size()) - 1);
	if (target == position)
	{
		return;
	}

	order.erase(found);
	order.insert(order.begin() + target, static_cast<uint8_t>(id));

	send_order();
	notify();
}

} // namespace fmpire
