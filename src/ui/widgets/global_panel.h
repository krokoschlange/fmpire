#ifndef FMPIRE_GLOBAL_PANEL_H_INCLUDED
#define FMPIRE_GLOBAL_PANEL_H_INCLUDED

#include "button.h"
#include "knob.h"
#include "relative_container.h"
#include "state_manager.h"

namespace fmpire
{

// The controls that belong to the whole plugin rather than to a page: the
// portamento toggle and glide time and the master volume. Lives in the top
// bar, so it is visible on every page.
class GlobalPanel :
	public RelativeContainer,
	public Knob::Callback,
	public Button::Callback,
	public StateManager::GlobalListener
{
public:
	GlobalPanel(Widget* parent, StateManager& state_mgr);
	virtual ~GlobalPanel() noexcept;

	void on_global_param_changed(const GlobalParam param,
								 const float value) override;

	void drag_started(Knob* const knob) override;
	void drag_ended(Knob* const knob) override;
	void value_changed(Knob* const knob, const float value) override;

	void on_press(Button* const button) override;
	void on_release(Button* const button) override;

private:
	StateManager& state_manager;
	Ref<Button> portamento_button;
	Ref<Knob> portamento_time_knob;
	Ref<Knob> volume_knob;

	// the knob of a parameter, nullptr if it has none
	Knob* knob_of(const GlobalParam param) const;
	GlobalParam param_of(Knob* const knob) const;

	void setup_knob(Knob* const knob,
					const GlobalParam param,
					const char* const label,
					const char* const tooltip);
	void set_portamento(const bool enabled);
};

} // namespace fmpire

#endif // FMPIRE_GLOBAL_PANEL_H_INCLUDED
