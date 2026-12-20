#include "label.h"

#include "draw_operations.h"
#include "fmpire_window.h"

namespace fmpire
{

Label::Label(Widget* parent) :
	FMpireWidget(parent)
{
}

Label::~Label() noexcept
{
}

void Label::set_text(std::string txt)
{
	text = txt;
	repaint();
}

void Label::onDisplay()
{
	clip();

	const GraphicsContext& context = getGraphicsContext();

	if (caption)
	{
		draw_label(context,
				   text,
				   font_role::SMALL,
				   Rectangle<float>(px(5), 0, getWidth() - px(5), getHeight()),
				   theme->text_dim,
				   Anchor::LEFT_CENTER,
				   true);
		return;
	}
	draw_label(context, text, font_role_size, bounds(), theme->text);
}

void Label::set_font_role(const float role_size)
{
	font_role_size = role_size;
	repaint();
}

void Label::set_caption(const bool is_caption)
{
	caption = is_caption;
	repaint();
}

} // namespace fmpire
