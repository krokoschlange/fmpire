#ifndef FMPIRE_WIDGET_H_INCLUDED
#define FMPIRE_WIDGET_H_INCLUDED

#include "Geometry.hpp"
#include "SubWidget.hpp"

#include "draw_operations.h"
#include "ref_counted.h"
#include "theme.h"

namespace fmpire
{
class FMpireWindow;

class FMpireWidget : public SubWidget, public RefCounted
{
public:
	FMpireWidget(Widget* parent);
	virtual ~FMpireWidget() noexcept;

	virtual void set_clip_area(Rectangle<float> area,
							   const float cr,
							   const Corner cc);

	inline Rectangle<float> get_clip_area() const { return clip_area; }

	virtual void on_focus_lost() {}

	// A control that has no effect in the current state (e.g. the pitch of a
	// noise oscillator): it is drawn hatched and ignores the mouse.
	void set_irrelevant(const bool value);
	inline bool is_irrelevant() const { return irrelevant; }

	// Gives the widget a motion event that was not found by DPF's own
	// dispatch (see FMpireWindow::set_mouse_grab); `event.pos` is relative to
	// the widget, as in onMotion.
	bool handle_grabbed_motion(const MotionEvent& event)
	{
		return onMotion(event);
	}

	inline float get_clip_radius() const { return clip_radius; }

	inline Corner get_clip_corners() const { return clip_corners; }

	template<typename T> inline bool contains_clipped(const Point<T>& pos) const
	{
		return contains_clipped(pos.getX(), pos.getY());
	}

	template<typename T> inline bool contains_clipped(T x, T y) const
	{
		bool is_in_clip_area =
			clip_area == Rectangle<float>()
				? true
				: clip_area.contains(x + getAbsoluteX(), y + getAbsoluteY());

		// not contains(x, y): its template is only defined in DPF's SubWidget.cpp,
		// and only the Point version is instantiated for double there (an
		// optimized build can't link the other one)
		return is_in_clip_area && contains(Point<T>(x, y));
	}

protected:
	Theme* theme;

	// Scaling: all sizes, paddings and line widths are written in design
	// pixels (at the 1024x768 reference size, see FMpireWindow) and turned into
	// actual pixels with the window's single scale factor, so they stay uniform
	// in every direction however the window is resized.
	float px(float design_px) const;
	// px() rounded to whole pixels (never negative), for layout.
	int ipx(float design_px) const;
	// theme->line_* and theme->corner_radius, scaled
	float line_very_thin() const;
	float line_thin() const;
	float line_thick() const;
	float corner_radius() const;

	void show_tooltip(const std::string& text,
					  float x,
					  float y,
					  const bool pin = false);
	void update_tooltip(const std::string& text);
	void unpin_tooltip();

	void clip();

	// The hatching of an irrelevant control, to be drawn last.
	void draw_irrelevant_overlay(const GraphicsContext& context) const;

	FMpireWindow* window;

	bool irrelevant = false;

	Rectangle<float> clip_area;
	float clip_radius;
	Corner clip_corners;
};

} // namespace fmpire

#endif // FMPIRE_WIDGET_H_INCLUDED
