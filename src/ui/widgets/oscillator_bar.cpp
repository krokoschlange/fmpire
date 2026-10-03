#include "oscillator_bar.h"

#include "border.h"
#include "oscillator_settings.h"
#include "scroll_container.h"

namespace fmpire
{

OscillatorBar::OscillatorBar(Widget* parent, StateManager& state_mgr) :
	GridContainer(parent)
{
	add_row(1, 0, 0, 0, 0);
	add_column(1, 0, 0, 0, 0);

	scroll = new ScrollContainer(this);
	scroll->set_scroll_mode(ScrollContainer::HORIZONTAL);
	put(scroll, 0, 0);

	content = new GridContainer(scroll);
	content->add_row(1, 0, 0, 0, 0);

	for (size_t osc_idx = 0; osc_idx < oscillator_settings.size(); osc_idx++)
	{
		content->add_column(1, 0, 0, 0, 0);

		borders[osc_idx] = new Border(content);
		content->put(borders[osc_idx], 0, osc_idx);

		oscillator_settings[osc_idx] =
			new OscillatorSettings(content, osc_idx, state_mgr);
		content->put(oscillator_settings[osc_idx], 0, osc_idx);
	}
	update_scroll_area();
}

OscillatorBar::~OscillatorBar() noexcept
{
}

void OscillatorBar::onResize(const ResizeEvent& event)
{
	GridContainer::onResize(event);
	update_scroll_area();
}

void OscillatorBar::update_scroll_area()
{
	scroll->set_scroll_area(static_cast<float>(scroll->getWidth())
								* oscillator_settings.size() / visible_oscillators,
							0);
}

} // namespace fmpire
