#ifndef FMPIRE_THEME_H_INCLUDED
#define FMPIRE_THEME_H_INCLUDED

#include "Color.hpp"

#include <string>

namespace fmpire
{

// The colours of the UI, named by what they are used for. Widgets never write
// colours of their own, so that the same thing looks the same everywhere.
struct Theme
{
	Color background;    // the window
	Color surface;       // panels
	Color well;          // plots, lists, text fields
	Color raised;        // idle controls
	Color hover;         // hovered controls, knob tracks
	Color border;        // frames and grid lines
	Color border_strong; // axis, zero and sustain lines
	Color text;          // values and titles
	Color text_dim;      // captions, disabled
	Color accent;        // on, values, curves
	Color accent_dim;    // selected list row
	// Modulation and automation (knob mod ring, armed source, playhead),
	// distinct from the accent of on/selected.
	Color modulation;
	Color key_white; // the keys of the piano
	Color key_black;
	std::string font;
};

class ThemeCollection
{
public:
	static Theme themes[5];
};

// Line widths, radii, distances in design pixels (see FMpireWidget::px).
namespace metric
{
// frames, grid lines and miniature previews
constexpr float LINE = 1.0f;
// editable curves, playheads, carets, drop lines
constexpr float STROKE = 2.0f;
constexpr float PANEL_RADIUS = 6.0f;
constexpr float CONTROL_RADIUS = 4.0f;
// between two panels
constexpr float GAP = 4.0f;
// inside a panel
constexpr float PADDING = 6.0f;
// around a control, so that neighbouring ones don't merge
constexpr float CONTROL_INSET = 1.0f;
// Every button, selector, number box and text field gets a slot of this
// height (the insets included), whatever room the layout around it has.
constexpr float CONTROL_HEIGHT = 26.0f;
// from the edge of a panel's widget to the controls in it
constexpr float PANEL_INSET = GAP * 0.5f + CONTROL_INSET * 2.0f;
// the share of a number box's width that a label in front of it takes, where
// several are stacked and their boxes should line up
constexpr float LABEL_PROPORTION = 0.3f;
// value arc and modulation ring of a knob
constexpr float KNOB_ARC = 4.0f;
constexpr float KNOB_RING = 2.0f;
constexpr float HATCH_SPACING = 8.0f;
constexpr float HATCH_ALPHA = 0.2f;
} // namespace metric

// Named font sizes (in px, at a 1.0 UI scale / 1024x768 design reference)
// shared by every widget, so that text of the same visual weight ends up the
// same size everywhere instead of each widget picking its own fraction of its
// own local size.
namespace font_role
{
constexpr float NAV = 28.0f;   // the tabs
constexpr float TITLE = 18.0f; // panel headers, banners
constexpr float BODY = 13.0f;  // buttons, selectors, values
constexpr float SMALL = 11.0f; // knob labels, captions, list rows, tooltip
} // namespace font_role

} // namespace fmpire

#endif // FMPIRE_THEME_H_INCLUDED
