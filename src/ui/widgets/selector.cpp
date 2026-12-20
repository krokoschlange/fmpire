#include "selector.h"

#include "draw_operations.h"
#include "fmpire_window.h"

namespace fmpire
{

Selector::Selector(Widget* parent) :
	FMpireWidget(parent),
	selected(0),
	hover(-1),
	font_role_size(font_role::BODY),
	callback(nullptr)
{
}

Selector::~Selector() noexcept
{
}

void Selector::add_option(std::string option)
{
	options.push_back(option);
	repaint();
}

void Selector::remove_option(std::string option)
{
	std::remove(options.begin(), options.end(), option);
	repaint();
}

void Selector::clear_options()
{
	options.clear();
	repaint();
}

void Selector::select(const int index, const bool emit_callback)
{
	selected = index;
	if (emit_callback && callback)
	{
		callback->on_selected(this, selected, options[selected]);
	}
	repaint();
}

void Selector::set_callback(Callback* cb)
{
	callback = cb;
}

void Selector::set_font_role(const float role_size)
{
	font_role_size = role_size;
	repaint();
}

void Selector::onDisplay()
{
	clip();

	if (options.empty())
	{
		return;
	}

	const GraphicsContext& context = getGraphicsContext();

	// one track with a segment per option
	const Rectangle<float> track = control_box(bounds());
	fill_box(context,
			 track,
			 control_color(ControlState::IDLE),
			 control_radius());

	const int count = static_cast<int>(options.size());
	const float segment_width = track.getWidth() / count;
	const auto segment = [&](const int index)
	{
		return Rectangle<float>(track.getX() + segment_width * index,
								track.getY(),
								segment_width,
								track.getHeight());
	};
	const auto fill_segment = [&](const int index, const ControlState state)
	{
		if (index < 0 || index >= count)
		{
			return;
		}
		Corner corners = Corner::NONE;
		if (index == 0)
		{
			corners |= Corner::LEFT;
		}
		if (index == count - 1)
		{
			corners |= Corner::RIGHT;
		}
		fill_box(context,
				 segment(index),
				 control_color(state),
				 control_radius(),
				 corners);
	};

	fill_segment(hover, ControlState::HOVER);
	fill_segment(selected, ControlState::ACTIVE);

	theme->border.setFor(context);
	for (int opt = 1; opt < count; opt++)
	{
		const float x = track.getX() + segment_width * opt;
		Line<float>(x, track.getY(), x, track.getY() + track.getHeight())
			.draw(context, line());
	}

	for (int opt = 0; opt < count; opt++)
	{
		draw_label(context,
				   options[opt],
				   font_role_size,
				   segment(opt),
				   theme->text);
	}
}

bool Selector::onMouse(const MouseEvent& event)
{
	if (!contains_clipped(event.pos))
	{
		return false;
	}
	if (event.press)
	{
		float box_width = (float) getWidth() / options.size();
		int index = event.pos.getX() / box_width;
		index = std::min<int>(std::max<int>(index, 0), options.size() - 1);
		select(index, true);
		return true;
	}
	return false;
}

bool Selector::onMotion(const MotionEvent& event)
{
	if (contains_clipped(event.pos))
	{
		float box_width = (float) getWidth() / options.size();
		hover = event.pos.getX() / box_width;
		hover = std::min<int>(std::max<int>(hover, 0), options.size() - 1);
		repaint();
		return true;
	}
	else if (!contains_clipped(event.pos) && hover >= 0)
	{
		hover = -1;
		repaint();
		return true;
	}
	return false;
}


} // namespace fmpire
