#include "fx_response_view.h"

#include "Color.hpp"
#include "draw_operations.h"
#include "fmpire_window.h"
#include "fx_response.h"
#include "state_manager.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace fmpire
{

namespace
{
// The UI doesn't know the sample rate of the DSP; the response only differs
// from the real one close to the Nyquist frequency.
constexpr double display_sample_rate = 48000.0;

constexpr float min_frequency = 20.0f;
constexpr float max_frequency = 20000.0f;

// design sizes in pixels at UI scale 1
constexpr float padding = 6.0f;
constexpr float handle_radius = 9.0f;
constexpr float active_handle_radius = 11.0f;
// how close the mouse has to be to a handle to grab it
constexpr float hit_radius = 14.0f;

// the mouse wheel: one step multiplies the width of a band by this, or moves
// the resonance of the filter by this much
constexpr float width_wheel_factor = 1.12f;
constexpr float resonance_wheel_step = 0.03f;
// dragging the resonance of a band pass or notch filter (which has no peak to
// follow) over the whole height of the curve changes it by this much
constexpr float relative_resonance_range = 0.8f;

struct DbRange
{
	float min;
	float max;
	float step;
};

DbRange db_range(const FxType type)
{
	return type == FxType::FILTER ? DbRange{-48.0f, 24.0f, 12.0f}
								  : DbRange{-24.0f, 24.0f, 12.0f};
}

double response(const FxType type, const float* values, const double freq)
{
	return type == FxType::FILTER
			 ? filter_response(values, freq, display_sample_rate)
			 : eq_response(values, freq, display_sample_rate);
}

std::string format_frequency(const float frequency)
{
	char text[32];
	if (frequency >= 1000.0f)
	{
		std::snprintf(text, sizeof(text), "%.2f kHz", frequency / 1000.0f);
	}
	else
	{
		std::snprintf(text, sizeof(text), "%.0f Hz", frequency);
	}
	return text;
}

std::string format_gain(const float db)
{
	char text[32];
	std::snprintf(text, sizeof(text), "%+.1f dB", db);
	return text;
}
} // namespace

float FxResponseView::Plot::x_of(const float frequency) const
{
	return left
		 + std::log(std::clamp(frequency, min_frequency, max_frequency)
					/ min_frequency)
			   / std::log(max_frequency / min_frequency) * (right - left);
}

float FxResponseView::Plot::y_of(const float db) const
{
	return top
		 + (db_max - std::clamp(db, db_min, db_max)) / (db_max - db_min)
			   * (bottom - top);
}

float FxResponseView::Plot::frequency_at(const float x) const
{
	const float position = std::clamp((x - left) / (right - left), 0.0f, 1.0f);
	return min_frequency * std::pow(max_frequency / min_frequency, position);
}

float FxResponseView::Plot::db_at(const float y) const
{
	const float position = std::clamp((y - top) / (bottom - top), 0.0f, 1.0f);
	return db_max - position * (db_max - db_min);
}

FxResponseView::FxResponseView(Widget* parent, StateManager& state_mgr) :
	FMpireWidget(parent),
	model(state_mgr.get_fx()),
	modulation(state_mgr.get_modulation()),
	slot_id(0),
	bound(false),
	hovered(-1),
	dragging(-1),
	grab_x(0.0f),
	grab_y(0.0f),
	last_mouse_y(0.0f)
{
	model.add_listener(this);
	modulation.add_listener(this);
}

FxResponseView::~FxResponseView() noexcept
{
	model.remove_listener(this);
	modulation.remove_listener(this);
}

bool FxResponseView::supports(const FxType type)
{
	return type == FxType::FILTER || type == FxType::EQ;
}

void FxResponseView::bind(const size_t id)
{
	slot_id = id;
	bound = true;
	hovered = -1;
	dragging = -1;
	repaint();
}

void FxResponseView::on_fx_changed()
{
	// a slot with another effect has other handles
	hovered = -1;
	dragging = -1;
	repaint();
}

void FxResponseView::on_fx_param_changed(const size_t id)
{
	if (id == slot_id)
	{
		repaint();
	}
}

void FxResponseView::on_modulation_changed()
{
	repaint();
}

void FxResponseView::on_route_meter_changed(const size_t slot)
{
	// a meter that moves is reported for every block, so only the curve of the
	// slot it belongs to has to follow
	const RouteSettings* route = modulation.get_route(slot);
	if (route && is_fx_target(route->target)
		&& fx_object_slot(route->target_object) == slot_id)
	{
		repaint();
	}
}

FxResponseView::Plot FxResponseView::plot() const
{
	const DbRange range = db_range(model.get_slot(slot_id).type);
	const float scale = window->get_ui_scale();
	return Plot{padding * scale,
				getWidth() - padding * scale,
				padding * scale,
				getHeight() - padding * scale,
				range.min,
				range.max,
				range.step};
}

std::vector<FxResponseView::Handle> FxResponseView::handles(
	const Plot& plot) const
{
	std::vector<Handle> result;
	if (!bound || !model.has_slot(slot_id) || plot.right <= plot.left
		|| plot.bottom <= plot.top)
	{
		return result;
	}

	const FxSlotSettings& settings = model.get_slot(slot_id);
	const std::array<float, FMPIRE_FX_MAX_PARAMS>& values = settings.values;

	if (settings.type == FxType::EQ)
	{
		struct Band
		{
			size_t frequency;
			size_t gain;
			int width;
			const char* label;
			const char* name;
		};

		const Band bands[] = {
			{ EQ_LOW_FREQ,  EQ_LOW_GAIN,        -1, "L",  "Low shelf"},
			{EQ_MID1_FREQ, EQ_MID1_GAIN, EQ_MID1_Q, "1",      "Mid 1"},
			{EQ_MID2_FREQ, EQ_MID2_GAIN, EQ_MID2_Q, "2",      "Mid 2"},
			{EQ_HIGH_FREQ, EQ_HIGH_GAIN,        -1, "H", "High shelf"},
		};
		for (const Band& band : bands)
		{
			result.push_back({band.frequency,
							  band.gain,
							  band.width,
							  false,
							  band.label,
							  band.name,
							  plot.x_of(values[band.frequency]),
							  plot.y_of(values[band.gain])});
		}
	}
	else if (settings.type == FxType::FILTER)
	{
		// on the curve at the cutoff, where a low or high pass has its peak
		const float cutoff = values[FILTER_CUTOFF];
		const double gain =
			filter_response(values.data(), cutoff, display_sample_rate);
		result.push_back({FILTER_CUTOFF,
						  FILTER_RESONANCE,
						  -1,
						  true,
						  "",
						  "Cutoff",
						  plot.x_of(cutoff),
						  plot.y_of(static_cast<float>(
							  20.0 * std::log10(std::max(gain, 1e-6))))});
	}
	return result;
}

int FxResponseView::handle_at(const double x, const double y) const
{
	if (!bound || !model.has_slot(slot_id)
		|| !supports(model.get_slot(slot_id).type))
	{
		return -1;
	}

	const std::vector<Handle> list = handles(plot());
	const double radius = hit_radius * window->get_ui_scale();
	int nearest = -1;
	double nearest_distance = radius;
	for (size_t index = 0; index < list.size(); index++)
	{
		const double distance =
			std::hypot(list[index].x - x, list[index].y - y);
		if (distance <= nearest_distance)
		{
			nearest = static_cast<int>(index);
			nearest_distance = distance;
		}
	}
	return nearest;
}

std::string FxResponseView::describe(const Handle& handle) const
{
	const FxSlotSettings& settings = model.get_slot(slot_id);
	char text[96];
	if (handle.is_resonance)
	{
		std::snprintf(
			text,
			sizeof(text),
			"%s %s, resonance %.2f",
			handle.name,
			format_frequency(settings.values[handle.frequency_param]).c_str(),
			settings.values[handle.gain_param]);
	}
	else
	{
		std::string width;
		if (handle.width_param >= 0)
		{
			char q[24];
			std::snprintf(q,
						  sizeof(q),
						  ", Q %.2f",
						  settings.values[handle.width_param]);
			width = q;
		}
		std::snprintf(
			text,
			sizeof(text),
			"%s %s, %s%s",
			handle.name,
			format_frequency(settings.values[handle.frequency_param]).c_str(),
			format_gain(settings.values[handle.gain_param]).c_str(),
			width.c_str());
	}
	return text;
}

void FxResponseView::drag_to(const double x, const double y)
{
	if (!bound || !model.has_slot(slot_id))
	{
		return;
	}

	const Plot area = plot();
	const std::vector<Handle> list = handles(area);
	if (dragging < 0 || static_cast<size_t>(dragging) >= list.size())
	{
		return;
	}
	const Handle& handle = list[dragging];

	const FxSlotSettings& settings = model.get_slot(slot_id);
	const FxTypeInfo& info = fx_type_info(settings.type);
	const FxParamInfo& frequency_info = info.params[handle.frequency_param];
	const FxParamInfo& gain_info = info.params[handle.gain_param];

	const float target_x = static_cast<float>(x) + grab_x;
	const float target_y = static_cast<float>(y) + grab_y;

	model.set_param(slot_id,
					handle.frequency_param,
					std::clamp(area.frequency_at(target_x),
							   frequency_info.min,
							   frequency_info.max));

	if (!handle.is_resonance)
	{
		model.set_param(
			slot_id,
			handle.gain_param,
			std::clamp(area.db_at(target_y), gain_info.min, gain_info.max));
	}
	else
	{
		const int mode = static_cast<int>(settings.values[FILTER_MODE]);
		float resonance = settings.values[FILTER_RESONANCE];
		if (mode == FILTER_LOW_PASS || mode == FILTER_HIGH_PASS)
		{
			// the handle is on the peak at the cutoff, whose height is the Q of
			// the stage (the 24 dB filter has two stages with a smaller Q each,
			// see filter_stage_q), so follow the mouse exactly
			const float gain = std::pow(10.0f, area.db_at(target_y) / 20.0f);
			const bool steep = settings.values[FILTER_SLOPE] >= 0.5f;
			const float q = steep ? gain / 0.7071f : gain;
			resonance = std::log(std::max(q, 0.5f) / 0.5f) / std::log(40.0f);
		}
		else
		{
			// no peak to follow: the curve moves with the mouse
			resonance -= (static_cast<float>(y) - last_mouse_y)
					   / (area.bottom - area.top) * relative_resonance_range;
		}
		last_mouse_y = static_cast<float>(y);

		model.set_param(slot_id,
						handle.gain_param,
						std::clamp(resonance, gain_info.min, gain_info.max));
	}

	update_tooltip(describe(handles(plot())[dragging]));
}

bool FxResponseView::onMouse(const MouseEvent& event)
{
	if (event.button == 1 && event.press && contains_clipped(event.pos))
	{
		const int handle = handle_at(event.pos.getX(), event.pos.getY());
		if (handle >= 0)
		{
			const std::vector<Handle> list = handles(plot());
			dragging = handle;
			hovered = handle;
			grab_x = list[handle].x - static_cast<float>(event.pos.getX());
			grab_y = list[handle].y - static_cast<float>(event.pos.getY());
			last_mouse_y = static_cast<float>(event.pos.getY());

			show_tooltip(describe(list[handle]),
						 event.absolutePos.getX(),
						 event.absolutePos.getY(),
						 true);
			repaint();
			return true;
		}
	}
	else if (event.button == 1 && !event.press && dragging >= 0)
	{
		dragging = -1;
		unpin_tooltip();
		repaint();
		return true;
	}
	return FMpireWidget::onMouse(event);
}

bool FxResponseView::onMotion(const MotionEvent& event)
{
	if (dragging >= 0)
	{
		drag_to(event.pos.getX(), event.pos.getY());
		return true;
	}

	const int handle = contains_clipped(event.pos)
						 ? handle_at(event.pos.getX(), event.pos.getY())
						 : -1;
	if (handle != hovered)
	{
		hovered = handle;
		repaint();
	}
	return FMpireWidget::onMotion(event);
}

bool FxResponseView::onScroll(const ScrollEvent& event)
{
	if (!contains_clipped(event.pos) || dragging >= 0)
	{
		return FMpireWidget::onScroll(event);
	}

	const int handle = handle_at(event.pos.getX(), event.pos.getY());
	if (handle < 0)
	{
		return FMpireWidget::onScroll(event);
	}

	const Handle target = handles(plot())[handle];
	const FxSlotSettings& settings = model.get_slot(slot_id);
	const FxTypeInfo& info = fx_type_info(settings.type);
	const double steps = event.delta.getY();

	if (target.is_resonance)
	{
		const FxParamInfo& param = info.params[target.gain_param];
		model.set_param(
			slot_id,
			target.gain_param,
			std::clamp(settings.values[target.gain_param]
						   + static_cast<float>(steps) * resonance_wheel_step,
					   param.min,
					   param.max));
	}
	else if (target.width_param >= 0)
	{
		const FxParamInfo& param = info.params[target.width_param];
		model.set_param(slot_id,
						target.width_param,
						std::clamp(settings.values[target.width_param]
									   * static_cast<float>(
										   std::pow(width_wheel_factor, steps)),
								   param.min,
								   param.max));
	}
	else
	{
		return FMpireWidget::onScroll(event);
	}

	repaint();
	return true;
}

void FxResponseView::onDisplay()
{
	clip();

	const GraphicsContext& context = getGraphicsContext();

	clip_rounded_box(context,
					 0,
					 0,
					 getWidth(),
					 getHeight(),
					 theme->corner_radius,
					 0);

	if (!bound || !model.has_slot(slot_id)
		|| !supports(model.get_slot(slot_id).type))
	{
		return;
	}

	const FxSlotSettings& settings = model.get_slot(slot_id);
	const Plot area = plot();
	const float scale = window->get_ui_scale();
	if (area.right <= area.left || area.bottom <= area.top)
	{
		return;
	}

	// grid: octave-ish frequency lines and a line every few dB
	theme->background.setFor(context);
	for (const float frequency :
		 {50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f})
	{
		const float x = area.x_of(frequency);
		Line<float>(x, area.top, x, area.bottom)
			.draw(context, theme->line_very_thin);
	}
	for (float db = area.db_min; db <= area.db_max; db += area.db_step)
	{
		const float y = area.y_of(db);
		if (std::fabs(db) < 0.01f)
		{
			theme->foreground.setFor(context);
		}
		else
		{
			theme->background.setFor(context);
		}
		Line<float>(area.left, y, area.right, y)
			.draw(context, theme->line_very_thin);
	}

	Color(255, 255, 255).setFor(context);
	const float caption_size = scaled_font_size(font_role::CAPTION, scale);
	for (const float frequency : {100.0f, 1000.0f, 10000.0f})
	{
		const std::string text =
			frequency >= 1000.0f
				? std::to_string(static_cast<int>(frequency / 1000)) + "k"
				: std::to_string(static_cast<int>(frequency));
		draw_text_clipped(context,
						  text.c_str(),
						  theme->font.c_str(),
						  caption_size,
						  Anchor::BOTTOM_LEFT,
						  area.x_of(frequency) + 2.0f * scale,
						  area.bottom - 1.0f * scale,
						  0,
						  0,
						  getWidth(),
						  getHeight());
	}

	const FxTypeInfo& info = fx_type_info(settings.type);

	// the parameters with what the modulation currently adds to them
	std::array<float, FMPIRE_FX_MAX_PARAMS> modulated = settings.values;
	bool is_modulated = false;
	for (size_t index = 0; index < info.param_count; index++)
	{
		const FxParamInfo& param = info.params[index];
		if (!param.modulatable)
		{
			continue;
		}

		const float offset =
			modulation.get_target_meter(TargetType::FX_PARAM,
										fx_target_object(slot_id, index));
		if (std::fabs(offset) > 0.001f)
		{
			modulated[index] = fx_param_from_norm(
				param,
				fx_param_to_norm(param, settings.values[index]) + offset);
			is_modulated = true;
		}
	}

	const size_t point_count =
		std::max<size_t>(static_cast<size_t>(area.right - area.left) / 2, 2);
	const auto draw_curve = [&](const float* values)
	{
		std::vector<Point<float>> line(point_count);
		for (size_t index = 0; index < point_count; index++)
		{
			const float position =
				static_cast<float>(index) / static_cast<float>(point_count - 1);
			const double frequency =
				min_frequency
				* std::pow(max_frequency / min_frequency, position);
			const double gain =
				std::max(response(settings.type, values, frequency), 1e-6);
			line[index] = Point<float>(
				area.left + position * (area.right - area.left),
				area.y_of(static_cast<float>(20.0 * std::log10(gain))));
		}
		draw_line_string(context, line, theme->line_thin);
	};

	// a bypassed effect is drawn dimmed
	(settings.enabled ? theme->highlight : theme->foreground).setFor(context);
	draw_curve(settings.values.data());

	if (is_modulated)
	{
		theme->secondary.setFor(context);
		draw_curve(modulated.data());
	}

	// the handles go on top of the curves
	const std::vector<Handle> list = handles(area);
	for (size_t index = 0; index < list.size(); index++)
	{
		const Handle& handle = list[index];
		const bool active = static_cast<int>(index) == hovered
						 || static_cast<int>(index) == dragging;
		const float radius =
			(active ? active_handle_radius : handle_radius) * scale;

		// a disc with an outline (a rounded box that is as round as it gets)
		(active ? Color(255, 255, 255) : theme->highlight).setFor(context);
		fill_rounded_box(context,
						 handle.x - radius,
						 handle.y - radius,
						 2.0f * radius,
						 2.0f * radius,
						 radius,
						 0);
		(active ? theme->highlight : Color(255, 255, 255)).setFor(context);
		draw_rounded_box(context,
						 handle.x - radius,
						 handle.y - radius,
						 2.0f * radius,
						 2.0f * radius,
						 radius,
						 theme->line_very_thin * 1.5f);

		(active ? Color(0, 0, 0) : Color(255, 255, 255)).setFor(context);
		draw_text_clipped(context,
						  handle.label,
						  theme->font.c_str(),
						  caption_size,
						  Anchor::CENTER,
						  handle.x,
						  handle.y,
						  0,
						  0,
						  getWidth(),
						  getHeight());
	}

	theme->foreground.setFor(context);
	draw_rounded_box(context,
					 0,
					 0,
					 getWidth(),
					 getHeight(),
					 theme->corner_radius,
					 theme->line_very_thin);
}

} // namespace fmpire
