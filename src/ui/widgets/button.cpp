#include "button.h"

#include "draw_operations.h"
#include "fmpire_window.h"

namespace fmpire
{
Button::Button(Widget* parent) :
	FMpireWidget(parent),
	state(State::NORMAL),
	is_toggle(false),
	text(""),
	callback(nullptr)
{
}

Button::~Button() noexcept
{
}

void Button::set_toggle(const bool toggle)
{
	is_toggle = toggle;
}

void Button::set_text(const std::string& txt)
{
	text = txt;
	repaint();
}

void Button::set_enabled(const bool enabled)
{
	if (state == State::DISABLED && enabled)
	{
		state = State::NORMAL;
		repaint();
	}
	else if (state != State::DISABLED && !enabled)
	{
		state = State::DISABLED;
		repaint();
	}
}

void Button::set_pressed(const bool pressed)
{
	if (pressed)
	{
		state = State::PRESS;
		repaint();
	}
	else if (!pressed && state == State::PRESS)
	{
		state = State::NORMAL;
		repaint();
	}
}

void Button::set_callback(Callback* cb)
{
	callback = cb;
}

void Button::onDisplay()
{
	clip();

	const GraphicsContext& context = getGraphicsContext();

	ControlState look = ControlState::IDLE;
	switch (state)
	{
	case State::DISABLED:
		look = ControlState::DISABLED;
		break;
	case State::NORMAL:
		break;
	case State::HOVER:
		look = ControlState::HOVER;
		break;
	case State::PRESS:
		look = ControlState::ACTIVE;
		break;
	}
	draw_control(context, bounds(), look);
	draw_label(context,
			   text,
			   font_role::BODY,
			   bounds(),
			   state == State::DISABLED ? theme->text_dim : theme->text);
}

bool Button::onMouse(const MouseEvent& event)
{
	if (state == State::DISABLED)
	{
		return false;
	}
	if (contains_clipped(event.pos) && event.button == 1 && event.press)
	{
		bool is_press = true;
		if (state != State::PRESS)
		{
			state = State::PRESS;
		}
		else if (is_toggle)
		{
			state = State::NORMAL;
			is_press = false;
		}

		repaint();

		if (callback && is_press)
		{
			callback->on_press(this);
		}
		else if (callback && !is_press)
		{
			callback->on_release(this);
		}
		return true;
	}
	else if (state == State::PRESS && event.button == 1 && !event.press
			 && !is_toggle)
	{
		state = State::NORMAL;
		repaint();
		if (callback)
		{
			callback->on_release(this);
		}
		return true;
	}
	return false;
}

bool Button::onMotion(const MotionEvent& event)
{
	if (!is_toggle && state == State::PRESS)
	{
		return true;
	}
	if (contains_clipped(event.pos))
	{
		if (state == State::NORMAL)
		{
			state = State::HOVER;
			repaint();
		}
		return true;
	}
	if (!contains_clipped(event.pos) && state == State::HOVER)
	{
		state = State::NORMAL;
		repaint();
	}
	return false;
}


} // namespace fmpire
