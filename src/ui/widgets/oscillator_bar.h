#ifndef OSCILLATOR_BAR_H_INCLUDED
#define OSCILLATOR_BAR_H_INCLUDED

#include "grid_container.h"

#include "defines.h"

#include <array>

namespace fmpire
{
class Border;
class OscillatorSettings;
class ScrollContainer;
class StateManager;

// All oscillator panels side by side in a horizontally scrolling area that
// shows three of them at a time.
class OscillatorBar : public GridContainer
{
public:
	OscillatorBar(Widget* parent, StateManager& state_mgr);
	virtual ~OscillatorBar() noexcept;

protected:
	void onResize(const ResizeEvent& event) override;

private:
	// how many panels fit in the visible area
	static constexpr size_t visible_oscillators = 3;

	Ref<ScrollContainer> scroll;
	Ref<GridContainer> content;
	std::array<Ref<Border>, FMPIRE_OSC_COUNT> borders;
	std::array<Ref<OscillatorSettings>, FMPIRE_OSC_COUNT> oscillator_settings;

	void update_scroll_area();
};


} // namespace fmpire

#endif // OSCILLATOR_BAR_H_INCLUDED
