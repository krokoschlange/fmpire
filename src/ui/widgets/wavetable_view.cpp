#include "wavetable_view.h"

#include "draw_operations.h"
#include "noise_types.h"
#include "state_manager.h"
#include "wavetable.h"
#include "wavetable_creator.h"

#include <algorithm>

namespace fmpire
{

WavetableView::WavetableView(Widget* parent,
							 const size_t idx,
							 const Wavetable& wt,
							 StateManager& state_mgr) :
	GridContainer(parent),
	index(idx),
	single(false),
	noise(false),
	wavetable_pos(0.0f),
	wavetable(wt),
	state_manager(state_mgr)
{
	// a strip at the top for the edit button / the noise type selector
	add_column(1, 5, 0);
	add_fixed_column(55, 0, 5);
	add_fixed_row(metric::CONTROL_HEIGHT + 5, 5, 0);
	add_row(1, 0, 0);

	edit_button = new Button(this);
	edit_button->set_text("Edit");
	edit_button->set_callback(this);
	put(edit_button, 0, 1);

	noise_selector = new Selector(this);
	for (const char* name : noise_type_names)
	{
		noise_selector->add_option(name);
	}
	noise_selector->setVisible(false);
	put(noise_selector, 0, 0, 1, 2);

	state_manager.get_modulation().add_listener(this);
}

WavetableView::~WavetableView() noexcept
{
	state_manager.get_modulation().remove_listener(this);
}

void WavetableView::set_wavetable_pos(float wt_pos)
{
	wavetable_pos = wt_pos;
	repaint();
}

void WavetableView::set_noise(const bool noise_mode)
{
	noise = noise_mode;
	edit_button->setVisible(!noise);
	noise_selector->setVisible(noise);
	repaint();
}

void WavetableView::set_noise_type(const int type)
{
	noise_type =
		static_cast<size_t>(std::clamp<int>(type, 0, noise_type_count - 1));
	noise_selector->select(static_cast<int>(noise_type));
	repaint();
}

void WavetableView::set_noise_callback(Selector::Callback* callback)
{
	noise_selector->set_callback(callback);
}

void WavetableView::on_modulation_changed()
{
	repaint();
}

void WavetableView::on_route_meter_changed(const size_t slot)
{
	const RouteSettings* route = state_manager.get_modulation().get_route(slot);
	if (route && route->target == TargetType::OSC_WT_POS
		&& route->target_object == index)
	{
		repaint();
	}
}

float WavetableView::current_pos() const
{
	const float offset =
		state_manager.get_modulation().get_target_meter(TargetType::OSC_WT_POS,
														index);
	return std::clamp(wavetable_pos + offset, 0.0f, 1.0f);
}

void WavetableView::on_press(Button* const button)
{
	if (button == edit_button)
	{
		state_manager.edit_wavetable(index);
	}
}

void WavetableView::on_release(Button* const button)
{
}

void draw_waveform(const GraphicsContext& context,
				   const Wavetable& wavetable,
				   const float position,
				   const float x,
				   const float y,
				   const float width,
				   const float height,
				   const float line_width)
{
	size_t w, h;
	wavetable.get_size(w, h);
	w = std::max<size_t>(2, w);
	size_t smpls = w;
	std::vector<Point<float>> line(smpls);
	for (size_t smpl = 0; smpl < smpls; smpl++)
	{
		float phase = (float) smpl / (float) (smpls - 1);
		float value = 1 - wavetable.sample(position, phase) * 0.5 - 0.5;
		line[smpl].setX(x + phase * width);
		line[smpl].setY(y + value * height);
	}
	draw_line_string(context, line, line_width);
}

void WavetableView::onDisplay()
{
	clip();

	const GraphicsContext& context = getGraphicsContext();
	const float position = current_pos();

	draw_well(context, bounds());

	if (noise)
	{
		// no waveform: hatch the view and write the kind of noise in the thin
		// line of the waveforms
		draw_hatch(context, bounds());

		const char* name = noise_type_names[noise_type];
		const float area_top = px(30);
		const float area_height = getHeight() - area_top;
		float font_size = area_height * 0.45f;
		float text_width, text_height;
		get_text_rect(context,
					  name,
					  theme->font.c_str(),
					  font_size,
					  text_width,
					  text_height);
		if (text_width > getWidth() * 0.85f)
		{
			font_size *= getWidth() * 0.85f / text_width;
		}
		theme->accent.setFor(context);
		draw_text(context,
				  name,
				  theme->font.c_str(),
				  font_size,
				  Anchor::CENTER,
				  getWidth() * 0.5f,
				  area_top + area_height * 0.5f,
				  true,
				  line());
	}
	else if (single)
	{
		theme->accent.setFor(context);
		draw_waveform(context,
					  wavetable,
					  position,
					  0,
					  0,
					  getWidth(),
					  getHeight(),
					  stroke());
	}
	else
	{
		size_t w, h;
		wavetable.get_size(w, h);

		Color alpha_bg = theme->accent;
		alpha_bg.alpha = 0.35f;
		alpha_bg.setFor(context, true);
		for (size_t pos = 0; pos < h; pos++)
		{
			float rel_pos = h > 1 ? (float) pos / (h - 1) : 0.0f;
			float x = rel_pos * getWidth() * 0.3;
			float y = (1 - rel_pos) * getHeight() * 0.5;
			draw_waveform(context,
						  wavetable,
						  rel_pos,
						  x,
						  y,
						  getWidth() * 0.7,
						  getHeight() * 0.5,
						  line());
		}

		theme->accent.setFor(context);
		draw_waveform(context,
					  wavetable,
					  position,
					  position * getWidth() * 0.3,
					  (1 - position) * getHeight() * 0.5,
					  getWidth() * 0.7,
					  getHeight() * 0.5,
					  stroke());
	}

	draw_well_frame(context, bounds());
}

bool WavetableView::onMouse(const MouseEvent& event)
{
	if (GridContainer::onMouse(event))
	{
		return true;
	}
	if (contains_clipped(event.pos) && event.button == 1 && event.press)
	{
		single = !single;
		repaint();
		return true;
	}
	return false;
}


} // namespace fmpire
