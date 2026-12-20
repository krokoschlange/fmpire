#include "fmpire_widget.h"

#include <algorithm>
#include <cmath>

#include "draw_operations.h"
#include "fmpire_ui.h"
#include "fmpire_window.h"
#include "SubWidget.hpp"
#include "tooltip.h"

namespace fmpire
{

FMpireWidget::FMpireWidget(Widget* parent) :
	SubWidget(parent),
	theme(&ThemeCollection::themes[0]),
	window(static_cast<FMpireUI*>(getTopLevelWidget())),
	clip_radius(0)
{
}

FMpireWidget::~FMpireWidget() noexcept
{
}

float FMpireWidget::px(const float design_px) const
{
	return window->px(design_px);
}

int FMpireWidget::ipx(const float design_px) const
{
	return std::max(0, static_cast<int>(std::lround(px(design_px))));
}

float FMpireWidget::line() const
{
	return px(metric::LINE);
}

float FMpireWidget::stroke() const
{
	return px(metric::STROKE);
}

float FMpireWidget::panel_radius() const
{
	return px(metric::PANEL_RADIUS);
}

float FMpireWidget::control_radius() const
{
	return px(metric::CONTROL_RADIUS);
}

Rectangle<float> FMpireWidget::bounds() const
{
	return Rectangle<float>(0, 0, getWidth(), getHeight());
}

void FMpireWidget::fill_box(const GraphicsContext& context,
							const Rectangle<float>& box,
							Color color,
							const float radius,
							const Corner corners) const
{
	color.setFor(context, true);
	fill_rounded_box(context,
					 box.getX(),
					 box.getY(),
					 box.getWidth(),
					 box.getHeight(),
					 radius,
					 0,
					 corners);
}

void FMpireWidget::draw_frame(const GraphicsContext& context,
							  const Rectangle<float>& box,
							  Color color,
							  const float radius,
							  const Corner corners,
							  const float line_width) const
{
	color.setFor(context, true);
	draw_rounded_box(context,
					 box.getX(),
					 box.getY(),
					 box.getWidth(),
					 box.getHeight(),
					 radius,
					 line_width > 0.0f ? line_width : line(),
					 corners);
}

void FMpireWidget::draw_panel(const GraphicsContext& context,
							  const Rectangle<float>& box) const
{
	fill_box(context, box, theme->surface, panel_radius());
}

void FMpireWidget::draw_well(const GraphicsContext& context,
							 const Rectangle<float>& box,
							 const Corner corners) const
{
	fill_box(context, box, theme->well, control_radius(), corners);
}

void FMpireWidget::draw_well_frame(const GraphicsContext& context,
								   const Rectangle<float>& box,
								   const Corner corners) const
{
	draw_frame(context, box, theme->border, control_radius(), corners);
}

const Color& FMpireWidget::control_color(const ControlState state) const
{
	switch (state)
	{
	case ControlState::HOVER:
		return theme->hover;
	case ControlState::ACTIVE:
		return theme->accent;
	case ControlState::DISABLED:
		return theme->surface;
	case ControlState::IDLE:
	default:
		return theme->raised;
	}
}

Rectangle<float> FMpireWidget::control_box(const Rectangle<float>& box) const
{
	const float inset = px(metric::CONTROL_INSET);
	return Rectangle<float>(box.getX() + inset,
							box.getY() + inset,
							box.getWidth() - 2.0f * inset,
							box.getHeight() - 2.0f * inset);
}

void FMpireWidget::draw_control(const GraphicsContext& context,
								const Rectangle<float>& box,
								const ControlState state) const
{
	fill_box(context, control_box(box), control_color(state), control_radius());
}

float FMpireWidget::font_size(const float role_size) const
{
	return scaled_font_size(role_size, window->get_ui_scale());
}

void FMpireWidget::draw_label(const GraphicsContext& context,
							  const std::string& text,
							  const float role_size,
							  const Rectangle<float>& box,
							  Color color,
							  const Anchor anchor,
							  const bool full_center) const
{
	float x = box.getX() + box.getWidth() * 0.5f;
	float y = box.getY() + box.getHeight() * 0.5f;
	switch (anchor)
	{
	case Anchor::TOP_LEFT:
	case Anchor::LEFT_CENTER:
	case Anchor::BOTTOM_LEFT:
		x = box.getX();
		break;
	case Anchor::TOP_RIGHT:
	case Anchor::RIGHT_CENTER:
	case Anchor::BOTTOM_RIGHT:
		x = box.getX() + box.getWidth();
		break;
	default:
		break;
	}
	switch (anchor)
	{
	case Anchor::TOP_LEFT:
	case Anchor::TOP_CENTER:
	case Anchor::TOP_RIGHT:
		y = box.getY();
		break;
	case Anchor::BOTTOM_LEFT:
	case Anchor::BOTTOM_CENTER:
	case Anchor::BOTTOM_RIGHT:
		y = box.getY() + box.getHeight();
		break;
	default:
		break;
	}

	color.setFor(context, true);
	draw_text_clipped(context,
					  text.c_str(),
					  theme->font.c_str(),
					  font_size(role_size),
					  anchor,
					  x,
					  y,
					  box.getX(),
					  box.getY(),
					  box.getWidth(),
					  box.getHeight(),
					  full_center);
}

void FMpireWidget::draw_hatch(const GraphicsContext& context,
							  const Rectangle<float>& box) const
{
	Color color = theme->text_dim;
	color.alpha = metric::HATCH_ALPHA;
	color.setFor(context, true);
	fill_hatch(context,
			   box.getX(),
			   box.getY(),
			   box.getWidth(),
			   box.getHeight(),
			   px(metric::HATCH_SPACING),
			   line());
}

void FMpireWidget::set_irrelevant(const bool value)
{
	if (irrelevant != value)
	{
		irrelevant = value;
		repaint();
	}
}

void FMpireWidget::draw_irrelevant_overlay(const GraphicsContext& context) const
{
	draw_hatch(context, bounds());
}

void FMpireWidget::set_clip_area(Rectangle<float> area,
								 const float cr,
								 const Corner cc)
{
	clip_area = area;
	clip_radius = cr;
	clip_corners = cc;

	std::list<DGL::SubWidget*> children = getChildren();
	for (std::list<DGL::SubWidget*>::iterator it = children.begin();
		 it != children.end();
		 it++)
	{
		((FMpireWidget*) *it)->set_clip_area(area, cr, cc);
	}
}

void FMpireWidget::show_tooltip(const std::string& text,
								float x,
								float y,
								const bool pin)
{
	Tooltip& tooltip = window->get_tooltip();
	tooltip.request(text, x, y, pin);
}

void FMpireWidget::update_tooltip(const std::string& text)
{
	window->get_tooltip().set_text(text);
}

void FMpireWidget::unpin_tooltip()
{
	window->get_tooltip().unpin();
}

void FMpireWidget::clip()
{
	if (clip_area == Rectangle<float>())
	{
		return;
	}

	clip_rounded_box(getGraphicsContext(),
					 clip_area.getX() - getAbsoluteX(),
					 clip_area.getY() - getAbsoluteY(),
					 clip_area.getWidth(),
					 clip_area.getHeight(),
					 clip_radius,
					 0);
}

} // namespace fmpire
