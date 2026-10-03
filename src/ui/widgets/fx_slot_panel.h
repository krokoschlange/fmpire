#ifndef FX_SLOT_PANEL_H_INCLUDED
#define FX_SLOT_PANEL_H_INCLUDED

#include "button.h"
#include "defines.h"
#include "fmpire_widget.h"
#include "fx_model.h"
#include "fx_response_view.h"
#include "knob.h"
#include "modulation_model.h"
#include "selector.h"

#include <array>
#include <string>
#include <vector>

namespace fmpire
{
class StateManager;

// One effect of the chain: a header with a selector for the kind of effect and
// the buttons to switch it on and off and to remove it, a grip to drag it to
// another place in the chain, a frequency response for the filter and the
// equalizer, and a control for every parameter, generated from the effect's
// FxTypeInfo: a knob, or a selector for a parameter that picks one of several
// choices.
//
// A panel is not tied to one slot: bind() shows another slot (also one with a
// different effect), so the page keeps a pool of panels and never has to
// destroy a widget while one of its buttons is still handling a click.
class FxSlotPanel :
	public FMpireWidget,
	public Knob::Callback,
	public Button::Callback,
	public Selector::Callback,
	public FxModel::Listener
{
public:
	FxSlotPanel(Widget* parent, StateManager& state_mgr);
	virtual ~FxSlotPanel() noexcept;

	// A panel is dragged by the grip at the left of its header to move its
	// effect to another place in the chain; the list the panels are in decides
	// where it would go and does the move.
	struct DragListener
	{
		// the mouse is at `absolute_pos` (in window coordinates) while dragging
		virtual void on_panel_drag_moved(FxSlotPanel* const panel,
										 const Point<double>& absolute_pos) = 0;
		virtual void on_panel_drag_ended(FxSlotPanel* const panel,
										 const Point<double>& absolute_pos) = 0;
	};

	void set_drag_listener(DragListener* const listener);

	// the id of the slot the panel shows
	size_t get_slot_id() const { return slot_id; }

	// A ghost is a copy of a panel that is shown while the original is being
	// dragged: it looks the same, but is opaque and doesn't react to the mouse.
	void set_ghost(const bool is_ghost);

	// A blank panel is the one that is being dragged, while its ghost is
	// shown: it is painted over and its controls are hidden, so what is moving
	// is obvious. Un-blanking shows the slot again.
	void set_blank(const bool is_blank);

	// Shows the slot `id`, which is number `position` of `count` in the chain.
	void bind(const size_t id, const size_t position, const size_t count);

	// Height this panel needs for the slot it shows, in pixels.
	float get_content_height() const;

	virtual void drag_started(Knob* const knob) override {}

	virtual void drag_ended(Knob* const knob) override {}

	virtual void value_changed(Knob* const knob, const float value) override;

	virtual void on_press(Button* const button) override;
	virtual void on_release(Button* const button) override;

	// The structure of the chain is handled by the list (it rebinds the
	// panels); a parameter that was edited elsewhere (the handles of the
	// response view) moves its knob here.
	virtual void on_fx_changed() override {}

	virtual void on_fx_param_changed(const size_t id) override;

	virtual void on_selected(Selector* const selector,
							 const int index,
							 const std::string& option) override;

protected:
	bool onMouse(const MouseEvent& event) override;
	bool onMotion(const MotionEvent& event) override;
	void onDisplay() override;
	void onPositionChanged(const PositionChangedEvent& event) override;
	void onResize(const ResizeEvent& event) override;

private:
	FxModel& model;
	ModulationModel& modulation;

	size_t slot_id;
	std::string title;
	// the effect shown, null before the first bind()
	const FxTypeInfo* info;
	bool has_response;
	size_t param_count;

	// Where a parameter's control sits in the grid of the panel, in cells
	// (a knob is one cell, a selector takes as many as its options need).
	struct Cell
	{
		size_t row = 0;
		size_t column = 0;
		size_t width = 1;
	};

	std::array<Cell, FMPIRE_FX_MAX_PARAMS> cells;
	size_t row_count;
	// per row: where it starts below the header (and the response), in pixels
	// at UI scale 1, and whether it only holds selectors, which need less
	// height than knobs
	std::array<float, FMPIRE_FX_MAX_PARAMS> row_tops;
	std::array<bool, FMPIRE_FX_MAX_PARAMS> row_selector_only;
	float rows_height;

	// True while the controls are being set from the model.
	bool refreshing;

	DragListener* drag_listener;
	bool dragging;
	bool ghost;
	bool blank;

	// where the panel is in the chain, as of the last bind()
	size_t chain_position;
	size_t chain_count;

	Ref<Button> enable_button;
	Ref<Button> remove_button;
	// the effects the type selector offers, in the order of its options
	std::vector<FxType> type_choices;
	Ref<Selector> type_selector;
	Ref<FxResponseView> response_view;
	// every parameter has both, only the one that fits its kind is shown
	std::array<Ref<Knob>, FMPIRE_FX_MAX_PARAMS> knobs;
	std::array<Ref<Selector>, FMPIRE_FX_MAX_PARAMS> selectors;

	// distance of the controls from the top of the panel, in pixels
	float body_top() const;
	void layout_children();
};

} // namespace fmpire

#endif // FX_SLOT_PANEL_H_INCLUDED
