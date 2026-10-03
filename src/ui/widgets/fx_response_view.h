#ifndef FX_RESPONSE_VIEW_H_INCLUDED
#define FX_RESPONSE_VIEW_H_INCLUDED

#include "fmpire_widget.h"
#include "fx_model.h"
#include "modulation_model.h"

#include <string>
#include <vector>

namespace fmpire
{
class StateManager;

// The frequency response of a filter or equalizer slot: a curve over a
// logarithmic frequency axis, computed with the same formulas as the DSP (see
// fx_response.h). When a parameter is being modulated, a second curve shows
// where the modulation currently moves it.
//
// The curve is also an editor: the bands of the equalizer and the cutoff of the
// filter have handles on it. Dragging a handle sideways changes its
// frequency, up and down its gain (the resonance of the filter); the mouse
// wheel over a handle changes the width of a peaking band (the resonance of the
// filter, too). Everything goes through the model like the knobs, which follow.
class FxResponseView :
	public FMpireWidget,
	public FxModel::Listener,
	public ModulationModel::Listener
{
public:
	FxResponseView(Widget* parent, StateManager& state_mgr);
	virtual ~FxResponseView() noexcept;

	// Whether there is a response to show for the effect.
	static bool supports(const FxType type);

	// Shows slot `id`, if it is an effect that has a response.
	void bind(const size_t id);

	virtual void on_fx_changed() override;
	virtual void on_fx_param_changed(const size_t id) override;

	virtual void on_modulation_changed() override;
	virtual void on_route_meter_changed(const size_t slot) override;

protected:
	void onDisplay() override;
	bool onMouse(const MouseEvent& event) override;
	bool onMotion(const MotionEvent& event) override;
	bool onScroll(const ScrollEvent& event) override;

private:
	// the area the curve is drawn in and how frequencies and gains map to it
	struct Plot
	{
		float left;
		float right;
		float top;
		float bottom;
		float db_min;
		float db_max;
		float db_step;

		float x_of(const float frequency) const;
		float y_of(const float db) const;
		float frequency_at(const float x) const;
		float db_at(const float y) const;
	};

	// something on the curve that can be dragged
	struct Handle
	{
		// the parameters it edits; the gain of a band, or for the filter the
		// resonance, and the width of a peaking band (-1 if it has none)
		size_t frequency_param;
		size_t gain_param;
		int width_param;
		bool is_resonance;
		const char* label;
		const char* name;
		// where it is, in widget coordinates
		float x;
		float y;
	};

	FxModel& model;
	ModulationModel& modulation;

	size_t slot_id;
	bool bound;

	// the handle under the mouse and the one being dragged (-1: none)
	int hovered;
	int dragging;
	// from the mouse to the center of the handle when it was grabbed, so it
	// doesn't jump
	float grab_x;
	float grab_y;
	float last_mouse_y;

	Plot plot() const;
	std::vector<Handle> handles(const Plot& plot) const;
	int handle_at(const double x, const double y) const;
	void drag_to(const double x, const double y);
	std::string describe(const Handle& handle) const;
};

} // namespace fmpire

#endif // FX_RESPONSE_VIEW_H_INCLUDED
