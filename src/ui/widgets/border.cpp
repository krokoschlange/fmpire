#include "border.h"

namespace fmpire
{

Border::Border(Widget* parent) :
	FMpireWidget(parent)
{
}

Border::~Border()
{
}

void Border::onDisplay()
{
	clip();

	// half the gap on each side, so two panels next to each other are a whole
	// gap apart
	const float inset = px(metric::GAP) * 0.5f;
	draw_panel(getGraphicsContext(),
			   Rectangle<float>(inset,
								inset,
								getWidth() - 2.0f * inset,
								getHeight() - 2.0f * inset));
}

// the child sits inside the panel, not on its edge
int Border::child_inset() const
{
	return ipx(metric::PANEL_INSET);
}

void Border::onPositionChanged(const PositionChangedEvent& event)
{
	if (getChildren().size() == 0)
	{
		return;
	}
	getChildren().front()->setAbsolutePos(event.pos.getX() + child_inset(),
										  event.pos.getY() + child_inset());
}

void Border::onResize(const ResizeEvent& event)
{
	if (getChildren().size() == 0)
	{
		return;
	}
	const int inset = child_inset();
	getChildren().front()->setAbsolutePos(getAbsoluteX() + inset,
										  getAbsoluteY() + inset);
	getChildren().front()->setSize(
		std::max(static_cast<int>(event.size.getWidth()) - 2 * inset, 0),
		std::max(static_cast<int>(event.size.getHeight()) - 2 * inset, 0));
}

} // namespace fmpire
