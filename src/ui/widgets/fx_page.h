#ifndef FX_PAGE_H_INCLUDED
#define FX_PAGE_H_INCLUDED

#include "button.h"
#include "fx_model.h"
#include "fx_slot_list.h"
#include "grid_container.h"
#include "scroll_container.h"

#include <vector>

namespace fmpire
{
class StateManager;

// The body of the FX tab: a row of buttons to add an effect to the end of the
// chain, and the scrollable list of the effects in the chain.
class FxPage :
	public GridContainer,
	public FxModel::Listener,
	public Button::Callback
{
public:
	FxPage(Widget* parent, StateManager& state_mgr);
	virtual ~FxPage() noexcept;

	virtual void on_fx_changed() override;

	virtual void on_press(Button* const button) override;

	virtual void on_release(Button* const button) override {}

protected:
	void onResize(const ResizeEvent& event) override;

private:
	FxModel& model;

	Ref<GridContainer> toolbar;
	std::vector<Ref<Button>> add_buttons;
	std::vector<FxType> add_types;

	Ref<ScrollContainer> scroll;
	Ref<FxSlotList> list;

	void update_scroll_area();
};

} // namespace fmpire

#endif // FX_PAGE_H_INCLUDED
