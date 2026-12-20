#include "oscillator_page.h"

namespace fmpire
{

OscillatorPage::OscillatorPage(Widget* parent, StateManager& state_mgr) :
	GridContainer(parent)
{
	// the oscillators take what the modulator editor leaves: its settings
	// column is seven rows of controls and two knobs
	add_row(1, 0, 0);
	add_fixed_row(7 * metric::CONTROL_HEIGHT + 6 * metric::PANEL_INSET + 46,
				  0,
				  0);
	add_column(1, 0, 0);

	oscillator_bar = new OscillatorBar(this, state_mgr);
	put(oscillator_bar, 0, 0);

	modulator_editor = new ModulatorEditor(this, state_mgr);
	put(modulator_editor, 1, 0);
}

OscillatorPage::~OscillatorPage() noexcept
{
}

} // namespace fmpire
