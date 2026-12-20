#include "fx_page.h"

#include "state_manager.h"

#include <algorithm>
#include <string>

namespace fmpire
{

FxPage::FxPage(Widget* parent, StateManager& state_mgr) :
	GridContainer(parent),
	model(state_mgr.get_fx())
{
	add_fixed_row(metric::CONTROL_HEIGHT + metric::GAP, 0, metric::GAP);
	add_row(12, 0, 0);
	add_column(1, 0, 0);

	toolbar = new GridContainer(this);
	toolbar->add_row(1, 0, 0);
	put(toolbar, 0, 0);

	for (size_t index = 0; index < static_cast<size_t>(FxType::COUNT); index++)
	{
		const FxType type = static_cast<FxType>(index);
		if (!fx_type_available(type))
		{
			continue;
		}

		Ref<Button> button = new Button(toolbar);
		button->set_text(std::string("+ ") + fx_type_info(type).short_name);
		button->set_callback(this);

		// as wide as the text needs, up to a limit
		toolbar->add_column(1, 0, 0);
		toolbar->put(button, 0, add_buttons.size());
		add_buttons.push_back(button);
		add_types.push_back(type);
	}
	// takes only what the buttons don't want (a tiny weight: the space is
	// shared in proportion to the weights)
	toolbar->add_column(0.01f, 0, 0);

	scroll = new ScrollContainer(this);
	scroll->set_scroll_mode(ScrollContainer::VERTICAL);
	put(scroll, 1, 0);

	list = new FxSlotList(scroll, state_mgr);

	model.add_listener(this);
	on_fx_changed();
}

FxPage::~FxPage() noexcept
{
	model.remove_listener(this);
}

void FxPage::on_fx_changed()
{
	list->rebuild();
	update_scroll_area();
	repaint();
}

void FxPage::on_press(Button* const button)
{
	for (size_t index = 0; index < add_buttons.size(); index++)
	{
		if (static_cast<Button*>(add_buttons[index]) == button)
		{
			model.add_slot(add_types[index]);
			return;
		}
	}
}

void FxPage::onResize(const ResizeEvent& event)
{
	GridContainer::onResize(event);

	if (list)
	{
		// the panels' heights depend on the UI scale
		list->rebuild();
		update_scroll_area();
	}
}

void FxPage::update_scroll_area()
{
	// never smaller than the visible part, so the list can show its hint
	scroll->set_scroll_area(0,
							std::max(list->get_content_height(),
									 static_cast<float>(scroll->getHeight())));
}

} // namespace fmpire
