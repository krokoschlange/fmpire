#include "global_panel.h"

#include <cstdio>
#include <string>

namespace fmpire
{

namespace
{

std::string format_global_param(const GlobalParam param, const float value)
{
	char text[32];
	switch (param)
	{
	case GlobalParam::MASTER_VOLUME:
		if (value <= global_param_info(param).min)
		{
			return "-inf dB";
		}
		std::snprintf(text, sizeof(text), "%.1f dB", value);
		break;
	case GlobalParam::PORTAMENTO_TIME:
		if (value < 1.0f)
		{
			std::snprintf(text, sizeof(text), "%.0f ms", value * 1000.0f);
		}
		else
		{
			std::snprintf(text, sizeof(text), "%.2f s", value);
		}
		break;
	default:
		std::snprintf(text, sizeof(text), "%.2f", value);
		break;
	}
	return text;
}

} // namespace

GlobalPanel::GlobalPanel(Widget* parent, StateManager& state_mgr) :
	GridContainer(parent),
	state_manager(state_mgr)
{
	// a button above the middle of the left knob, two knobs side by side
	add_column(0.34f, 0, 0);
	add_column(0.32f, 0, 0);
	add_column(0.34f, 0, 0);
	add_row(1, 0, 0);
	add_fixed_row(metric::CONTROL_HEIGHT, 0, 0);
	add_row(1, 0, 0);

	portamento_button = new Button(this);
	portamento_button->set_toggle(true);
	portamento_button->set_text("PORTA");
	portamento_button->set_pressed(
		state_manager.get_global_param(GlobalParam::PORTAMENTO_ENABLED)
		>= 0.5f);
	portamento_button->set_callback(this);
	put(portamento_button, 1, 0);

	portamento_time_knob = new Knob(this);
	setup_knob(portamento_time_knob,
			   GlobalParam::PORTAMENTO_TIME,
			   "Glide",
			   "Portamento time");
	put(portamento_time_knob, 0, 1, 3, 1);

	volume_knob = new Knob(this);
	setup_knob(volume_knob,
			   GlobalParam::MASTER_VOLUME,
			   "Volume",
			   "Master volume");
	put(volume_knob, 0, 2, 3, 1);

	state_manager.add_global_listener(this);
}

GlobalPanel::~GlobalPanel() noexcept
{
	state_manager.remove_global_listener(this);
}

void GlobalPanel::setup_knob(Knob* const knob,
							 const GlobalParam param,
							 const char* const label,
							 const char* const tooltip)
{
	const GlobalParamInfo& info = global_param_info(param);
	knob->set_callback(this);
	knob->set_label(label);
	knob->set_tooltip(tooltip);
	if (info.modulatable)
	{
		// the routes of a macro/LFO/envelope are how these are automated
		knob->set_mod_target(state_manager.get_modulation(),
							 TargetType::GLOBAL_PARAM,
							 static_cast<size_t>(param));
	}
	knob->set_default_value(global_param_to_norm(info, info.def));
	knob->set_value_formatter(
		[param](const float norm)
		{
			return format_global_param(
				param,
				global_param_from_norm(global_param_info(param), norm));
		});
	knob->set_value(
		global_param_to_norm(info, state_manager.get_global_param(param)));
}

Knob* GlobalPanel::knob_of(const GlobalParam param) const
{
	switch (param)
	{
	case GlobalParam::MASTER_VOLUME:
		return volume_knob;
	case GlobalParam::PORTAMENTO_TIME:
		return portamento_time_knob;
	default:
		return nullptr;
	}
}

GlobalParam GlobalPanel::param_of(Knob* const knob) const
{
	return knob == static_cast<Knob*>(portamento_time_knob)
			 ? GlobalParam::PORTAMENTO_TIME
			 : GlobalParam::MASTER_VOLUME;
}

void GlobalPanel::on_global_param_changed(const GlobalParam param,
										  const float value)
{
	if (param == GlobalParam::PORTAMENTO_ENABLED)
	{
		portamento_button->set_pressed(value >= 0.5f);
	}
	else if (Knob* const knob = knob_of(param))
	{
		knob->set_value(global_param_to_norm(global_param_info(param), value));
	}
}

void GlobalPanel::drag_started(Knob* const)
{
}

void GlobalPanel::drag_ended(Knob* const)
{
}

void GlobalPanel::value_changed(Knob* const knob, const float value)
{
	const GlobalParam param = param_of(knob);
	state_manager.set_global_param(
		param,
		global_param_from_norm(global_param_info(param), value));
}

void GlobalPanel::set_portamento(const bool enabled)
{
	state_manager.set_global_param(GlobalParam::PORTAMENTO_ENABLED,
								   enabled ? 1.0f : 0.0f);
}

void GlobalPanel::on_press(Button* const)
{
	set_portamento(true);
}

void GlobalPanel::on_release(Button* const)
{
	set_portamento(false);
}

} // namespace fmpire
