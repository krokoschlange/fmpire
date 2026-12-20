#include "fmpire_ui.h"

#include <algorithm>

#include "fx_page.h"
#include "global_panel.h"
#include "grid_container.h"
#include "keyboard_bar.h"
#include "modulation_matrix.h"
#include "oscillator_page.h"
#include "source_list_page.h"
#include "tooltip.h"
#include "wavetable_editor.h"

namespace fmpire
{

FMpireUI::FMpireUI() :
	FMpireWindow(this),
	state_manager(this)
{
	grid = new GridContainer(this);
	grid->setAbsolutePos(0, 0);
	grid->setSize(100, 100);

	grid->add_fixed_row(100, 0, 3);
	grid->add_row(3, 0, 0);
	grid->add_fixed_row(90, 3, 0);
	grid->add_column(1, 0, 0);

	// the tabs in the middle half, the global settings in the right quarter
	top_bar = new GridContainer(grid);
	top_bar->add_column(0.25f, 0, 0);
	top_bar->add_column(0.5f, 0, 0);
	top_bar->add_column(0.25f, 20, 10);
	top_bar->add_fixed_row(5, 0, 0);
	top_bar->add_row(1, 0, 0);
	top_bar->add_fixed_row(5, 0, 0);
	grid->put(top_bar, 0, 0);

	tab_selector = new Selector(top_bar);
	tab_selector->add_option("OSC");
	tab_selector->add_option("MOD");
	tab_selector->add_option("FX");
	tab_selector->add_option("WT");
	tab_selector->set_callback(this);
	tab_selector->set_font_role(font_role::NAV);
	top_bar->put(tab_selector, 0, 1, 3, 1);

	// in the top bar, so it stays visible on every page
	global_panel = new GlobalPanel(top_bar, state_manager);
	top_bar->put(global_panel, 1, 2);

	oscillator_page = new OscillatorPage(grid, state_manager);
	grid->put(oscillator_page, 1, 0);

	mod_page = new SourceListPage(grid, state_manager, "");
	mod_page->set_body(new ModulationMatrix(mod_page, state_manager));
	grid->put(mod_page, 1, 0);

	fx_page = new SourceListPage(grid, state_manager, "");
	fx_page->set_body(new FxPage(fx_page, state_manager));
	grid->put(fx_page, 1, 0);

	wavetable_editor = new WavetableEditor(grid, state_manager);
	grid->put(wavetable_editor, 1, 0);

	// not part of the tabs, so it stays visible on every page
	keyboard_bar = new KeyboardBar(grid);
	keyboard_bar->set_callback(this);
	grid->put(keyboard_bar, 2, 0);

	setSize(1024, 768);


	reinit_tooltip();
	get_tooltip().hide();

	switch_to_tab(0);
	repaint();
}

FMpireUI::~FMpireUI() noexcept
{
}

void FMpireUI::parameterChanged(uint32_t index, float value)
{
	if (index < FMPIRE_MACRO_COUNT)
	{
		state_manager.on_macro_changed(index, value);
	}
	else if (size_t slot = 0; parameter_route_meter(index, slot))
	{
		state_manager.get_modulation().set_route_meter(slot, value);
	}
	else if (index >= FMPIRE_PLAYHEAD_BASE && index < FMPIRE_EXTRA_METER_BASE)
	{
		state_manager.get_modulation().set_playhead(index
														- FMPIRE_PLAYHEAD_BASE,
													value);
	}
}

void FMpireUI::stateChanged(const char* key, const char* value)
{
	d_stdout("state change %s %s", key, value);
	std::string_view str_view(value);
	state_manager.state_changed(key, str_view);
}

void FMpireUI::uiIdle()
{
	get_tooltip().idle();
	keyboard_bar->idle();
}

void FMpireUI::uiFileBrowserSelected(const char* filename)
{
	state_manager.on_file_browser_selected(filename);
}

void FMpireUI::onDisplay()
{
	// the window isn't cleared between frames otherwise, and what a widget no
	// longer draws would stay on screen
	ThemeCollection::themes[0].background.setFor(getGraphicsContext());
	Rectangle<double>(0, 0, getWidth(), getHeight()).draw(getGraphicsContext());
}

bool FMpireUI::onMouse(const MouseEvent& event)
{
	FMpireWidget* const previous_focus = get_focus();
	bool is_handled = UI::onMouse(event);

	if (event.press && previous_focus && get_focus() == previous_focus)
	{
		// the press didn't move focus elsewhere: drop it unless the press
		// landed on the focused widget itself
		if (!is_handled
			|| !previous_focus->getAbsoluteArea().contains(event.pos))
		{
			previous_focus->repaint();
			set_focus(nullptr);
		}
	}

	if (!event.press && event.button == 1)
	{
		set_mouse_grab(nullptr);
	}

	return is_handled;
}

bool FMpireUI::onMotion(const MotionEvent& event)
{
	get_tooltip().handle_motion(event);

	if (FMpireWidget* const grab = get_mouse_grab())
	{
		MotionEvent grabbed = event;
		grabbed.pos =
			Point<double>(event.absolutePos.getX() - grab->getAbsoluteX()
							  + grab->getMargin().getX(),
						  event.absolutePos.getY() - grab->getAbsoluteY()
							  + grab->getMargin().getY());
		if (grab->handle_grabbed_motion(grabbed))
		{
			return true;
		}
	}

	return UI::onMotion(event);
}

void FMpireUI::onResize(const ResizeEvent& ev)
{
	// one scale for both directions, so that everything keeps its shape (and
	// every padding stays the same on all sides) however the window is resized
	set_ui_scale(std::min(ev.size.getWidth() / design_width,
						  ev.size.getHeight() / design_height));

	if (grid == nullptr)
	{
		return;
	}

	grid->setSize(ev.size);
}

void FMpireUI::switch_to_tab(const int tab)
{
	oscillator_page->hide();
	mod_page->hide();
	fx_page->hide();
	wavetable_editor->hide();
	switch (tab)
	{
	case 0:
		oscillator_page->show();
		break;
	case 1:
		mod_page->show();
		break;
	case 2:
		fx_page->show();
		break;
	case 3:
		wavetable_editor->show();
		break;
	default:
		break;
	}
	tab_selector->select(tab);
	repaint();
}

void FMpireUI::on_selected(Selector* const selector,
						   const int index,
						   const std::string& option)
{
	switch_to_tab(index);
}

void FMpireUI::on_key_pressed(PianoKeyboard* const keyboard,
							  const int note,
							  const int velocity)
{
	sendNote(0, note, velocity);
}

void FMpireUI::on_key_released(PianoKeyboard* const keyboard, const int note)
{
	sendNote(0, note, 0);
}

} // namespace fmpire

START_NAMESPACE_DISTRHO

UI* createUI()
{
	return new fmpire::FMpireUI();
}

END_NAMESPACE_DISTRHO
