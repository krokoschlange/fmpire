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

// What a control (button, selector segment, number box) shows.
enum class ControlState
{
	IDLE,
	HOVER,
	ACTIVE, // pressed, switched on, selected
	DISABLED,
};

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

		// not contains(x, y): its template is only defined in DPF's
		// SubWidget.cpp, and only the Point version is instantiated for double
		// there (an optimized build can't link the other one)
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
	// the metric:: line widths and radii, scaled
	float line() const;
	float stroke() const;
	float panel_radius() const;
	float control_radius() const;

	// The whole widget.
	Rectangle<float> bounds() const;

	// The design language: widgets put themselves together from these.
	void fill_box(const GraphicsContext& context,
				  const Rectangle<float>& box,
				  Color color,
				  float radius,
				  Corner corners = Corner::ALL) const;
	// a border on the inside of the box, `line_width` 0 for a normal frame
	void draw_frame(const GraphicsContext& context,
					const Rectangle<float>& box,
					Color color,
					float radius,
					Corner corners = Corner::ALL,
					float line_width = 0.0f) const;
	void draw_panel(const GraphicsContext& context,
					const Rectangle<float>& box) const;
	// The background of a plot, list or text field; its frame is drawn last,
	// on top of the content.
	void draw_well(const GraphicsContext& context,
				   const Rectangle<float>& box,
				   Corner corners = Corner::ALL) const;
	void draw_well_frame(const GraphicsContext& context,
						 const Rectangle<float>& box,
						 Corner corners = Corner::ALL) const;
	// The colour of a control in `state`; draw_control fills it, a bit inside
	// the box.
	const Color& control_color(ControlState state) const;
	void draw_control(const GraphicsContext& context,
					  const Rectangle<float>& box,
					  ControlState state) const;
	Rectangle<float> control_box(const Rectangle<float>& box) const;
	// Text in one of the font_role:: sizes, placed in `box` by `anchor` and
	// clipped to it.
	void draw_label(const GraphicsContext& context,
					const std::string& text,
					float role_size,
					const Rectangle<float>& box,
					Color color,
					Anchor anchor = Anchor::CENTER,
					bool full_center = false) const;
	float font_size(float role_size) const;
	// Marks content that is derived or without effect.
	void draw_hatch(const GraphicsContext& context,
					const Rectangle<float>& box) const;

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
