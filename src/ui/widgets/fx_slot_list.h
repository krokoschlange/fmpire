#ifndef FX_SLOT_LIST_H_INCLUDED
#define FX_SLOT_LIST_H_INCLUDED

#include "fmpire_widget.h"
#include "fx_model.h"
#include "fx_slot_panel.h"

#include <string>
#include <vector>

namespace fmpire
{
class StateManager;

// The effect panels of the chain below each other. Meant to sit in a vertical
// ScrollContainer, which sizes it to at least get_content_height().
//
// Panels are created when the chain needs more of them and then kept (hidden
// when unused), see FxSlotPanel.
class FxSlotList : public FMpireWidget, public FxSlotPanel::DragListener
{
public:
	FxSlotList(Widget* parent, StateManager& state_mgr);
	virtual ~FxSlotList() noexcept;

	// Shows one panel per slot of the model, in chain order.
	void rebuild();

	// Height of all panels together, in pixels.
	float get_content_height() const { return content_height; }

	// Dragging a panel by its grip: shows where it would go, and moves the
	// effect there when it is let go.
	virtual void on_panel_drag_moved(
		FxSlotPanel* const panel,
		const Point<double>& absolute_pos) override;
	virtual void on_panel_drag_ended(
		FxSlotPanel* const panel,
		const Point<double>& absolute_pos) override;

protected:
	void onDisplay() override;
	void onPositionChanged(const PositionChangedEvent& event) override;
	void onResize(const ResizeEvent& event) override;

private:
	StateManager& state_manager;
	FxModel& model;

	std::vector<Ref<FxSlotPanel>> panels;
	size_t shown;
	float content_height;

	// the panel being dragged and the place it would go to: its index in the
	// chain once it is taken out and put back in
	FxSlotPanel* dragged;
	size_t drop_index;
	// Where the drag started (the mouse relative to the top left corner of the
	// panel), and the copy of the panel that follows the mouse once it has
	// moved far enough to be a drag and not a click, at the same distance from
	// the mouse.
	Point<double> drag_origin;
	Point<double> drag_grab_offset;
	Ref<FxSlotPanel> drag_ghost;

	void layout();
	// index of a panel among the shown ones, `shown` if it isn't one
	size_t index_of(const FxSlotPanel* const panel) const;
	// the place the dragged panel would go to with the mouse at `absolute_y`:
	// the number of other panels that are above it
	size_t drop_index_at(const size_t dragged_index,
						 const float absolute_y) const;
};

} // namespace fmpire

#endif // FX_SLOT_LIST_H_INCLUDED
