#ifndef FMPIRE_WINDOW_H_INCLUDED
#define FMPIRE_WINDOW_H_INCLUDED

#include "tooltip.h"
#include "TopLevelWidget.hpp"

namespace fmpire
{

class FMpireWindow
{
public:
	FMpireWindow(TopLevelWidget* tlw);
	virtual ~FMpireWindow() noexcept;

	Tooltip& get_tooltip();

	void set_focus(FMpireWidget* widget);

	FMpireWidget* get_focus() const { return focus; }

	// While a widget is being dragged it takes the mouse motion before any
	// other widget: DPF offers a motion event to the widgets in reverse order
	// of creation and stops at the first that returns true, so a button
	// created later and under the pointer would otherwise swallow it. The
	// grab ends with the release of the left button (see FMpireUI::onMouse).
	void set_mouse_grab(FMpireWidget* widget) { mouse_grab = widget; }

	FMpireWidget* get_mouse_grab() const { return mouse_grab; }

	void set_ui_scale(float scale) { ui_scale = scale; }

	float get_ui_scale() const { return ui_scale; }

protected:
	void reinit_tooltip();

private:
	Tooltip* tooltip;
	FMpireWidget* focus;
	FMpireWidget* mouse_grab;

	TopLevelWidget* top_level_widget;

	float ui_scale = 1.0f;
};

} // namespace fmpire

#endif // FMPIRE_WINDOW_H_INCLUDED
