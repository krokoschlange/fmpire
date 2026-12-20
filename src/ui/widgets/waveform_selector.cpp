#include "waveform_selector.h"

#include "Base.hpp"
#include "draw_operations.h"
#include "fmpire_window.h"
#include "wavetable.h"
#include "wavetable_creator.h"

#define WAVEFORM_DRAG_THRESHOLD 5

namespace fmpire
{

WaveformSelector::WaveformSelector(Widget* parent) :
	FMpireWidget(parent),
	wavetable(nullptr),
	wavetable_creator(nullptr),
	selected(0),
	dragging(-2),
	callback(nullptr)
{
}

WaveformSelector::~WaveformSelector() noexcept
{
}

void WaveformSelector::set_wavetable(Wavetable* const wt,
									 WavetableCreator* const creator)
{
	wavetable = wt;
	wavetable_creator = creator;
	selected = 0;
	repaint();
}

void WaveformSelector::set_callback(Callback* const cb)

{
	callback = cb;
}

void WaveformSelector::on_press(Button* const button)
{
	for (size_t i = 0; i < delete_buttons.size(); i++)
	{
		if ((Button*) delete_buttons[i] == button)
		{
			if (callback)
			{
				callback->remove_waveform(this, i);
				select_waveform(i);
				repaint();
			}
			return;
		}
	}
}

void WaveformSelector::select_waveform(size_t wf)
{
	size_t wt_width, wt_height;
	wavetable->get_size(wt_width, wt_height);
	if (wf >= wt_height)
	{
		wf = wt_height - 1;
	}
	selected = wf;

	if (callback)
	{
		callback->on_select(this, selected);
	}
	getParentWidget()->repaint();
}

void WaveformSelector::onDisplay()
{
	clip();

	const GraphicsContext& context = getGraphicsContext();
	float drawable_width = getWidth();
	if (wavetable)
	{
		size_t w, h;

		wavetable->get_size(w, h);
		float box_height = get_box_height();

		std::vector<Point<float>> points(drawable_width);

		for (size_t pos = 0; pos < h; pos++)
		{
			Corner corners = pos == 0
							   ? Corner::TOP
							   : (pos == h - 1 ? Corner::BOTTOM : Corner::NONE);

			const Rectangle<float> row(0,
									   pos * box_height,
									   getWidth(),
									   box_height);
			if (dragging >= 0 && pos == static_cast<size_t>(dragging))
			{
				// the row that is being dragged is left empty; its delete
				// button is hidden
				draw_well_frame(context, row, corners);
				continue;
			}
			const bool is_selected = selected == pos;
			fill_box(context,
					 row,
					 is_selected ? theme->accent_dim : theme->well,
					 control_radius(),
					 corners);
			draw_well_frame(context, row, corners);

			const bool interpolated =
				wavetable_creator && wavetable_creator->is_interpolated(pos);

			// derived waveforms can't be edited: hatch them and dim the curve.
			// on the selected row the accent wouldn't stand out
			Color curve_color = is_selected ? theme->text : theme->accent;
			if (interpolated)
			{
				draw_hatch(context,
						   Rectangle<float>(px(1),
											pos * box_height + px(1),
											getWidth() - px(2),
											box_height - px(2)));
				curve_color.alpha = 0.6f;
			}

			float rel_pos = (pos + 0.5f) / (h - 1);
			if (h == 1)
			{
				rel_pos = 0;
			}
			for (size_t smpl = 0; smpl < drawable_width; smpl++)
			{
				float phase = (float) smpl / drawable_width;
				float val = wavetable->sample(rel_pos, phase, false, false);
				val = 1 - val * 0.5 - 0.5;
				points[smpl].setX(smpl);
				points[smpl].setY((pos + val) * box_height);
			}

			curve_color.setFor(context, true);
			draw_line_string(context, points, line());

			draw_label(context,
					   std::to_string(pos + 1),
					   font_role::SMALL,
					   Rectangle<float>(px(metric::PADDING),
										pos * box_height,
										getWidth() - px(metric::PADDING),
										box_height),
					   theme->text,
					   Anchor::LEFT_CENTER);

			if (interpolated)
			{
				draw_label(context,
						   "INTERP",
						   font_role::SMALL,
						   Rectangle<float>(
							   0,
							   pos * box_height,
							   getWidth() - px(metric::CONTROL_HEIGHT + 10),
							   box_height),
						   theme->text_dim,
						   Anchor::RIGHT_CENTER);
			}
		}

		if (dragging >= 0)
		{
			Line<float> drop_line(0,
								  drop_index * get_box_height(),
								  getWidth(),
								  drop_index * get_box_height());

			theme->accent.setFor(context);
			drop_line.draw(context, stroke());
		}
	}

	update_delete_buttons();
}

bool WaveformSelector::onMouse(const MouseEvent& event)
{
	const bool is_handled = FMpireWidget::onMouse(event);
	if (!is_handled && contains_clipped(event.pos) && event.button == 1
		&& event.press)
	{
		float y = event.pos.getY();
		float box_size = get_box_height();
		select_waveform(y / box_size);
		dragging = -1;
		last_mouse_pos = event.pos;
		return true;
	}
	if (!event.press)
	{
		if (contains_clipped(event.pos) && dragging >= 0)
		{
			if (callback)
			{
				if (drop_index > selected)
				{
					drop_index--;
				}
				callback->on_waveform_moved(this, selected, drop_index);
				select_waveform(drop_index);
			}
			repaint();
		}
		drag_and_drop = nullptr;
		dragging = -2;
		update_delete_button_visibility();
		repaint();
	}
	return is_handled;
}

bool WaveformSelector::onMotion(const MotionEvent& event)
{
	if (dragging == -1)
	{
		float dx = event.pos.getX() - last_mouse_pos.getX();
		float dy = event.pos.getY() - last_mouse_pos.getY();
		if (dx * dx + dy * dy
			< WAVEFORM_DRAG_THRESHOLD * WAVEFORM_DRAG_THRESHOLD)
		{
			return FMpireWidget::onMotion(event);
		}

		dragging = selected;
		drag_and_drop =
			new WaveformDragAndDrop(getTopLevelWidget(), wavetable, selected);
		drag_and_drop->setSize(getWidth(), get_box_height());
		drag_and_drop->update_position(event.absolutePos);
		update_delete_button_visibility();
		repaint();
	}
	else if (dragging >= 0)
	{
		drop_index = event.pos.getY() / get_box_height() + 0.5;
	}
	return FMpireWidget::onMotion(event);
}

void WaveformSelector::onPositionChanged(const PositionChangedEvent& event)
{
	update_delete_button_positions();
}

void WaveformSelector::onResize(const ResizeEvent& event)
{
	update_delete_button_positions();
}

void WaveformSelector::update_delete_buttons()
{
	if (wavetable == nullptr)
	{
		return;
	}
	size_t wt_width, wt_height;
	wavetable->get_size(wt_width, wt_height);

	if (wt_height == delete_buttons.size())
	{
		return;
	}

	if (wt_height == 1)
	{
		delete_buttons.clear();
		return;
	}

	delete_buttons.resize(wt_height);

	for (size_t i = 0; i < wt_height; i++)
	{
		if (delete_buttons[i] == nullptr)
		{
			delete_buttons[i] = new Button(this);
			delete_buttons[i]->set_text("–");
			delete_buttons[i]->set_callback(this);
		}
	}
	update_delete_button_positions();
}

void WaveformSelector::update_delete_button_visibility()
{
	// no delete button on the row that is being dragged
	for (size_t i = 0; i < delete_buttons.size(); i++)
	{
		if (dragging >= 0 && i == static_cast<size_t>(dragging))
		{
			delete_buttons[i]->hide();
		}
		else
		{
			delete_buttons[i]->show();
		}
	}
}

void WaveformSelector::update_delete_button_positions()
{
	const float box_size = get_box_height();
	const float button_size = px(metric::CONTROL_HEIGHT);
	for (size_t i = 0; i < delete_buttons.size(); i++)
	{
		delete_buttons[i]->setAbsolutePos(
			getAbsolutePos()
			+ Point<int>(getWidth() - px(5) - button_size,
						 box_size * (i + 0.5f) - button_size * 0.5f));
		delete_buttons[i]->setWidth(button_size);
		delete_buttons[i]->setHeight(button_size);
	}
}

WaveformDragAndDrop::WaveformDragAndDrop(Widget* parent,
										 Wavetable* wt,
										 uint32_t idx) :
	FMpireWidget(parent),
	wavetable(wt),
	waveform_idx(idx)
{
}

WaveformDragAndDrop::~WaveformDragAndDrop() noexcept
{
}

void WaveformDragAndDrop::onDisplay()
{
	const GraphicsContext& context = getGraphicsContext();

	clip_rounded_box(context,
					 0,
					 0,
					 getWidth(),
					 getHeight(),
					 control_radius(),
					 0);

	draw_well(context, bounds());

	size_t drawable_width = getWidth();
	std::vector<Point<float>> points(drawable_width);

	size_t wt_width, wt_height;
	wavetable->get_size(wt_width, wt_height);

	float rel_pos = (waveform_idx + 0.5f) / (wt_height - 1);
	if (wt_height == 1)
	{
		rel_pos = 0;
	}

	for (size_t smpl = 0; smpl < drawable_width; smpl++)
	{
		float phase = (float) smpl / drawable_width;
		float val = wavetable->sample(rel_pos, phase, false, false);
		val = 1 - val * 0.5 - 0.5;
		points[smpl].setX(smpl);
		points[smpl].setY(val * getHeight());
	}

	theme->accent.setFor(context);
	draw_line_string(context, points, line());

	draw_label(context,
			   std::to_string(waveform_idx + 1),
			   font_role::SMALL,
			   Rectangle<float>(px(metric::PADDING),
								0,
								getWidth() - px(metric::PADDING),
								getHeight()),
			   theme->text,
			   Anchor::LEFT_CENTER);

	draw_frame(context, bounds(), theme->accent, control_radius());
}

bool WaveformDragAndDrop::onMotion(const MotionEvent& event)
{
	update_position(event.absolutePos);

	return false;
}

void WaveformDragAndDrop::update_position(Point<double> absolutePos)
{
	uint32_t window_width = getWindow().getWidth();
	uint32_t window_height = getWindow().getHeight();

	float pos_x = absolutePos.getX() + px(5);
	if (pos_x + getWidth() > window_width)
	{
		pos_x = absolutePos.getX() - px(5) - getWidth();
	}

	float pos_y =
		std::min<float>(absolutePos.getY(), window_height - getHeight());

	setAbsolutePos(pos_x, pos_y);
}

} // namespace fmpire
