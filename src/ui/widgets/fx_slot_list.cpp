#include "fx_slot_list.h"

#include "Color.hpp"
#include "draw_operations.h"
#include "fmpire_window.h"
#include "state_manager.h"

#include <algorithm>

namespace fmpire
{

namespace
{
constexpr float panel_margin = 4.0f;
constexpr float panel_gap = 6.0f;

// how far the mouse has to move before a press on the grip is a drag
constexpr double drag_threshold = 4.0;
} // namespace

FxSlotList::FxSlotList(Widget* parent, StateManager& state_mgr) :
	FMpireWidget(parent),
	state_manager(state_mgr),
	model(state_mgr.get_fx()),
	shown(0),
	content_height(0),
	dragged(nullptr),
	drop_index(0)
{
}

FxSlotList::~FxSlotList() noexcept
{
}

void FxSlotList::rebuild()
{
	const std::vector<uint8_t>& order = model.get_order();

	while (panels.size() < order.size())
	{
		Ref<FxSlotPanel> panel = new FxSlotPanel(this, state_manager);
		panel->set_drag_listener(this);
		panels.push_back(panel);
	}
	// the panels are rebound, so a drag in progress is over
	dragged = nullptr;
	drag_ghost = nullptr;

	shown = order.size();
	for (size_t index = 0; index < panels.size(); index++)
	{
		if (index < shown)
		{
			panels[index]->bind(order[index], index, shown);
			panels[index]->show();
		}
		else
		{
			panels[index]->hide();
		}
	}

	layout();
	repaint();
}

void FxSlotList::layout()
{
	const float scale = window->get_ui_scale();
	const int margin = static_cast<int>(panel_margin * scale);
	const int gap = static_cast<int>(panel_gap * scale);

	int y = margin;
	for (size_t index = 0; index < shown; index++)
	{
		const int height =
			static_cast<int>(panels[index]->get_content_height());
		panels[index]->setAbsolutePos(getAbsoluteX() + margin,
									  getAbsoluteY() + y);
		panels[index]->setSize(
			std::max(1, static_cast<int>(getWidth()) - 2 * margin),
			height);
		y += height + gap;
	}
	content_height = y;
}

size_t FxSlotList::index_of(const FxSlotPanel* const panel) const
{
	for (size_t index = 0; index < shown; index++)
	{
		if (static_cast<FxSlotPanel*>(panels[index]) == panel)
		{
			return index;
		}
	}
	return shown;
}

size_t FxSlotList::drop_index_at(const size_t dragged_index,
								 const float absolute_y) const
{
	size_t index = 0;
	for (size_t other = 0; other < shown; other++)
	{
		const float center =
			panels[other]->getAbsoluteY() + panels[other]->getHeight() * 0.5f;
		if (other != dragged_index && absolute_y > center)
		{
			index++;
		}
	}
	return index;
}

void FxSlotList::on_panel_drag_moved(FxSlotPanel* const panel,
									 const Point<double>& absolute_pos)
{
	const size_t index = index_of(panel);
	if (index >= shown || !model.has_slot(panel->get_slot_id()))
	{
		return;
	}

	if (dragged != panel)
	{
		// the press on the grip
		dragged = panel;
		drag_origin = absolute_pos;
		drag_grab_offset =
			Point<double>(panel->getAbsoluteX() - absolute_pos.getX(),
						  panel->getAbsoluteY() - absolute_pos.getY());
		drag_ghost = nullptr;
	}
	drop_index = drop_index_at(index, absolute_pos.getY());

	const double dx = absolute_pos.getX() - drag_origin.getX();
	const double dy = absolute_pos.getY() - drag_origin.getY();
	if (!drag_ghost && dx * dx + dy * dy >= drag_threshold * drag_threshold)
	{
		// a second panel for the same slot, over everything else (it is a
		// child of the top-level widget), that only looks like the dragged one
		// the original is blanked out, so it is clear what is being moved
		panel->set_blank(true);

		drag_ghost = new FxSlotPanel(getTopLevelWidget(), state_manager);
		drag_ghost->set_ghost(true);
		drag_ghost->bind(panel->get_slot_id(), index, shown);
		drag_ghost->setSize(panel->getWidth(), panel->getHeight());
	}
	if (drag_ghost)
	{
		drag_ghost->setAbsolutePos(
			static_cast<int>(absolute_pos.getX() + drag_grab_offset.getX()),
			static_cast<int>(absolute_pos.getY() + drag_grab_offset.getY()));
	}
	repaint();
}

void FxSlotList::on_panel_drag_ended(FxSlotPanel* const panel,
									 const Point<double>& absolute_pos)
{
	const size_t index = index_of(panel);
	dragged = nullptr;
	drag_ghost = nullptr;
	panel->set_blank(false);
	repaint();
	if (index >= shown)
	{
		return;
	}

	const size_t target = drop_index_at(index, absolute_pos.getY());
	if (target != index)
	{
		// the model changes the chain, which rebuilds the list
		model.move_slot(panel->get_slot_id(),
						static_cast<int>(target) - static_cast<int>(index));
	}
}

void FxSlotList::onDisplay()
{
	clip();

	const GraphicsContext& context = getGraphicsContext();

	if (shown > 0)
	{
		if (dragged && drag_ghost)
		{
			// the line moves, and the window isn't cleared between frames, so
			// start from a clean background (a bit in from the border of the
			// scroll area)
			const float inset = 2.0f * window->get_ui_scale();
			Color(0, 0, 0).setFor(context);
			fill_rounded_box(context,
							 inset,
							 inset,
							 getWidth() - 2.0f * inset,
							 getHeight() - 2.0f * inset,
							 0);
		}

		// the line where the dragged panel would be put: in front of the
		// panel that is at the drop index once the dragged one is taken out
		if (dragged && drag_ghost && shown > 1)
		{
			const float gap = panel_gap * window->get_ui_scale();

			const FxSlotPanel* before = nullptr;
			const FxSlotPanel* last = nullptr;
			size_t count = 0;
			for (size_t index = 0; index < shown; index++)
			{
				const FxSlotPanel* const panel = panels[index];
				if (panel == dragged)
				{
					continue;
				}
				if (count == drop_index)
				{
					before = panel;
					break;
				}
				last = panel;
				count++;
			}

			const float line_y =
				before ? before->getAbsoluteY() - getAbsoluteY() - gap * 0.5f
					   : last->getAbsoluteY() + last->getHeight()
							 - getAbsoluteY() + gap * 0.5f;
			theme->highlight.setFor(context);
			Line<float>(panel_margin * window->get_ui_scale(),
						line_y,
						getWidth() - panel_margin * window->get_ui_scale(),
						line_y)
				.draw(context, theme->line_thick);
		}
		return;
	}

	theme->foreground.setFor(context);
	draw_text_clipped(context,
					  "No effects yet. Add one with the buttons above.",
					  theme->font.c_str(),
					  scaled_font_size(font_role::BODY, window->get_ui_scale()),
					  Anchor::CENTER,
					  getWidth() / 2,
					  getHeight() / 2,
					  0,
					  0,
					  getWidth(),
					  getHeight());
}

void FxSlotList::onPositionChanged(const PositionChangedEvent& event)
{
	layout();
}

void FxSlotList::onResize(const ResizeEvent& event)
{
	layout();
}

} // namespace fmpire
