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

float FMpireWidget::line_very_thin() const
{
	return px(theme->line_very_thin);
}

float FMpireWidget::line_thin() const
{
	return px(theme->line_thin);
}

float FMpireWidget::line_thick() const
{
	return px(theme->line_thick);
}

float FMpireWidget::corner_radius() const
{
	return px(theme->corner_radius);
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
	Color hatch_color = theme->foreground;
	hatch_color.alpha = 0.5f;
	hatch_color.setFor(context, true);
	fill_hatch(context, 0, 0, getWidth(), getHeight(), px(6), px(1));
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
