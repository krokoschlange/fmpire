#include "image_button.h"

#include "draw_operations.h"
#include "fmpire_window.h"

namespace fmpire
{
ImageButton::ImageButton(Widget* parent) :
	Button(parent),
	disabled_image(nullptr),
	normal_image(nullptr),
	hover_image(nullptr),
	press_image(nullptr)
{
}

ImageButton::~ImageButton() noexcept
{
}

void ImageButton::onDisplay()
{
	clip();

	const GraphicsContext& context = getGraphicsContext();

	ControlState look = ControlState::IDLE;
	Image* img = nullptr;
	switch (state)
	{
	case State::DISABLED:
		look = ControlState::DISABLED;
		img = disabled_image;
		break;
	case State::NORMAL:
		img = normal_image;
		break;
	case State::HOVER:
		look = ControlState::HOVER;
		img = hover_image;
		break;
	case State::PRESS:
		look = ControlState::ACTIVE;
		img = press_image;
		break;
	}
	draw_control(context, bounds(), look);

	if (img == nullptr && normal_image != nullptr)
	{
		img = normal_image;
	}
	if (img)
	{
		float img_x = getWidth() / 2 - img->getWidth() / 2;
		float img_y = getHeight() / 2 - img->getHeight() / 2;
		img->drawAt(context, img_x, img_y);
	}
	else
	{
		draw_label(context,
				   text,
				   font_role::BODY,
				   bounds(),
				   state == State::DISABLED ? theme->text_dim : theme->text);
	}
}

} // namespace fmpire
