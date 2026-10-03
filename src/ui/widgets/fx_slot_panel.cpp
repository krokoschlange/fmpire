#include "fx_slot_panel.h"

#include "Color.hpp"
#include "draw_operations.h"
#include "fmpire_window.h"
#include "state_manager.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace fmpire
{

namespace
{
// design sizes in pixels at UI scale 1
constexpr size_t knob_columns = 8;
constexpr float header_height = 30.0f;
constexpr float knob_size = 72.0f;
constexpr float margin = 4.0f;
constexpr float button_width = 44.0f;
// the frequency response of a filter or equalizer
constexpr float response_height = 110.0f;
// the grip and the number in front of the type selector, and one option of the
// selector
constexpr float grip_width = 18.0f;
constexpr float number_width = 44.0f;
constexpr float type_option_width = 66.0f;
// a row that only has selectors: the caption, then the selector
constexpr float selector_row_height = 56.0f;
constexpr float selector_caption_y = 17.0f;
constexpr float selector_top = 27.0f;
constexpr float selector_height = 22.0f;
// width of one option of a selector
constexpr float option_width = 52.0f;

// Only for knobs, the choices of a stepped parameter are shown by a selector.
std::string format_value(const FxParamInfo& param, const float value)
{
	char text[48];
	const std::string unit = param.unit ? param.unit : "";
	if (unit == "Hz" && std::fabs(value) >= 1000.0f)
	{
		std::snprintf(text, sizeof(text), "%.2f kHz", value / 1000.0f);
	}
	else if (unit == "Hz")
	{
		std::snprintf(text, sizeof(text), "%.0f Hz", value);
	}
	else
	{
		std::snprintf(text,
					  sizeof(text),
					  "%.2f%s%s",
					  value,
					  unit.empty() ? "" : " ",
					  unit.c_str());
	}
	return text;
}
} // namespace

FxSlotPanel::FxSlotPanel(Widget* parent, StateManager& state_mgr) :
	FMpireWidget(parent),
	model(state_mgr.get_fx()),
	modulation(state_mgr.get_modulation()),
	slot_id(0),
	info(nullptr),
	has_response(false),
	param_count(0),
	row_count(0),
	rows_height(0.0f),
	refreshing(false),
	drag_listener(nullptr),
	dragging(false),
	ghost(false),
	blank(false),
	chain_position(0),
	chain_count(0)
{
	model.add_listener(this);

	for (size_t index = 0; index < static_cast<size_t>(FxType::COUNT); index++)
	{
		if (fx_type_available(static_cast<FxType>(index)))
		{
			type_choices.push_back(static_cast<FxType>(index));
		}
	}
	type_selector = new Selector(this);
	type_selector->set_font_role(font_role::LABEL);
	for (const FxType type : type_choices)
	{
		type_selector->add_option(fx_type_info(type).short_name);
	}
	type_selector->set_callback(this);

	response_view = new FxResponseView(this, state_mgr);
	response_view->hide();

	enable_button = new Button(this);
	enable_button->set_toggle(true);
	enable_button->set_text("ON");
	enable_button->set_callback(this);

	remove_button = new Button(this);
	remove_button->set_text("DEL");
	remove_button->set_callback(this);

	for (Ref<Knob>& knob : knobs)
	{
		knob = new Knob(this);
		knob->set_callback(this);
		knob->hide();
	}

	for (Ref<Selector>& selector : selectors)
	{
		selector = new Selector(this);
		selector->set_font_role(font_role::LABEL);
		selector->set_callback(this);
		selector->hide();
	}
}

FxSlotPanel::~FxSlotPanel() noexcept
{
	model.remove_listener(this);
}

void FxSlotPanel::on_fx_param_changed(const size_t id)
{
	if (id != slot_id || refreshing || blank || !info
		|| !model.has_slot(slot_id))
	{
		return;
	}

	const FxSlotSettings& settings = model.get_slot(slot_id);
	for (size_t index = 0; index < param_count; index++)
	{
		const FxParamInfo& param = info->params[index];
		if (param.scale == FxScale::STEPPED)
		{
			continue;
		}

		// a knob that is being dragged already has this value
		const float norm = fx_param_to_norm(param, settings.values[index]);
		if (std::fabs(knobs[index]->get_value() - norm) > 1e-4f)
		{
			knobs[index]->set_value(norm);
		}
	}
}

void FxSlotPanel::bind(const size_t id,
					   const size_t position,
					   const size_t count)
{
	if (!model.has_slot(id))
	{
		return;
	}

	slot_id = id;
	dragging = false;
	blank = false;
	chain_position = position;
	chain_count = count;
	const FxSlotSettings& settings = model.get_slot(id);
	info = &fx_type_info(settings.type);

	title = std::to_string(position + 1);
	param_count = info->param_count;
	has_response = FxResponseView::supports(settings.type);

	// stepped parameters get a selector, which is wider than a knob; the
	// rows only depend on the effect, not on the size of the panel
	size_t row = 0;
	size_t column = 0;
	for (size_t index = 0; index < param_count; index++)
	{
		const FxParamInfo& param = info->params[index];
		const size_t width =
			param.scale == FxScale::STEPPED
				? std::clamp<size_t>(
					  std::ceil(param.choice_count * option_width / knob_size),
					  1,
					  knob_columns)
				: 1;
		if (column + width > knob_columns)
		{
			row++;
			column = 0;
		}
		cells[index] = {row, column, width};
		column += width;
	}
	row_count = param_count > 0 ? row + 1 : 0;

	// a row with only selectors is lower than one with knobs
	rows_height = 0.0f;
	for (size_t r = 0; r < row_count; r++)
	{
		bool only_selectors = true;
		for (size_t index = 0; index < param_count; index++)
		{
			if (cells[index].row == r
				&& info->params[index].scale != FxScale::STEPPED)
			{
				only_selectors = false;
			}
		}
		row_selector_only[r] = only_selectors;
		row_tops[r] = rows_height;
		rows_height += only_selectors ? selector_row_height : knob_size;
	}

	refreshing = true;

	for (size_t choice = 0; choice < type_choices.size(); choice++)
	{
		if (type_choices[choice] == settings.type)
		{
			type_selector->select(static_cast<int>(choice));
		}
	}
	if (has_response)
	{
		response_view->bind(id);
		response_view->show();
	}
	else
	{
		response_view->hide();
	}

	// (a blank panel has all of these hidden)
	type_selector->show();
	enable_button->show();
	remove_button->show();

	// a button that triggered a change of the chain may not have seen its
	// release (it was hidden or now shows another slot), so reset them
	enable_button->set_pressed(settings.enabled);
	remove_button->set_pressed(false);

	for (size_t index = 0; index < knobs.size(); index++)
	{
		Knob* const knob = knobs[index];
		Selector* const selector = selectors[index];
		if (index >= param_count)
		{
			knob->hide();
			selector->hide();
			continue;
		}

		const FxParamInfo* const param = &info->params[index];
		if (param->scale == FxScale::STEPPED)
		{
			knob->hide();

			selector->clear_options();
			for (size_t choice = 0; choice < param->choice_count; choice++)
			{
				selector->add_option(param->choices[choice]);
			}
			selector->select(static_cast<int>(
				std::lround(settings.values[index] - param->min)));
			selector->show();
			continue;
		}

		selector->hide();
		knob->set_label(param->label);
		knob->set_tooltip(param->name);
		if (param->modulatable)
		{
			// the object is the slot's id, so the routes stay with the effect
			// when the chain is reordered
			knob->set_mod_target(modulation,
								 TargetType::FX_PARAM,
								 fx_target_object(id, index));
		}
		knob->set_value_formatter(
			[param](const float norm)
			{ return format_value(*param, fx_param_from_norm(*param, norm)); });
		knob->set_default_value(fx_param_to_norm(*param, param->def));
		knob->set_value(fx_param_to_norm(*param, settings.values[index]));
		knob->show();
	}

	refreshing = false;

	layout_children();
	repaint();
}

void FxSlotPanel::set_drag_listener(DragListener* const listener)
{
	drag_listener = listener;
}

bool FxSlotPanel::onMouse(const MouseEvent& event)
{
	if (ghost)
	{
		return false;
	}
	if (event.button == 1 && event.press && drag_listener
		&& contains_clipped(event.pos)
		&& event.pos.getX() < number_width * window->get_ui_scale()
		&& event.pos.getY() < header_height * window->get_ui_scale())
	{
		dragging = true;
		drag_listener->on_panel_drag_moved(this, event.absolutePos);
		repaint();
		return true;
	}
	if (dragging && event.button == 1 && !event.press)
	{
		// the list moves the effect, which rebinds the panels
		dragging = false;
		repaint();
		drag_listener->on_panel_drag_ended(this, event.absolutePos);
		return true;
	}
	return FMpireWidget::onMouse(event);
}

bool FxSlotPanel::onMotion(const MotionEvent& event)
{
	if (ghost)
	{
		return false;
	}
	if (dragging)
	{
		drag_listener->on_panel_drag_moved(this, event.absolutePos);
		return true;
	}
	return FMpireWidget::onMotion(event);
}

void FxSlotPanel::set_ghost(const bool is_ghost)
{
	ghost = is_ghost;
	repaint();
}

void FxSlotPanel::set_blank(const bool is_blank)
{
	if (is_blank)
	{
		blank = true;
		type_selector->hide();
		response_view->hide();
		enable_button->hide();
		remove_button->hide();
		for (size_t index = 0; index < knobs.size(); index++)
		{
			knobs[index]->hide();
			selectors[index]->hide();
		}
		repaint();
	}
	else if (blank)
	{
		blank = false;
		if (model.has_slot(slot_id))
		{
			// shows what the slot needs again
			bind(slot_id, chain_position, chain_count);
		}
		repaint();
	}
}

float FxSlotPanel::get_content_height() const
{
	return (header_height + (has_response ? response_height : 0.0f)
			+ rows_height + margin)
		 * window->get_ui_scale();
}

void FxSlotPanel::value_changed(Knob* const knob, const float value)
{
	if (refreshing || !model.has_slot(slot_id))
	{
		return;
	}

	for (size_t index = 0; index < param_count && index < knobs.size(); index++)
	{
		if (static_cast<Knob*>(knobs[index]) == knob)
		{
			model.set_param(slot_id,
							index,
							fx_param_from_norm(info->params[index], value));
			return;
		}
	}
}

void FxSlotPanel::on_selected(Selector* const selector,
							  const int index,
							  const std::string& option)
{
	if (refreshing || !model.has_slot(slot_id))
	{
		return;
	}

	if (selector == type_selector)
	{
		// this rebinds the panel to the slot with its new effect
		if (index >= 0 && static_cast<size_t>(index) < type_choices.size())
		{
			model.set_type(slot_id, type_choices[index]);
		}
		return;
	}

	for (size_t param = 0; param < param_count && param < selectors.size();
		 param++)
	{
		if (static_cast<Selector*>(selectors[param]) == selector)
		{
			// the value of a stepped parameter is the index of the choice,
			// counted from its minimum
			model.set_param(slot_id, param, info->params[param].min + index);
			return;
		}
	}
}

void FxSlotPanel::on_press(Button* const button)
{
	if (refreshing || !model.has_slot(slot_id))
	{
		return;
	}

	// these change the chain, which rebinds this panel
	if (button == enable_button)
	{
		model.set_enabled(slot_id, true);
	}
	else if (button == remove_button)
	{
		model.remove_slot(slot_id);
	}
}

void FxSlotPanel::on_release(Button* const button)
{
	if (refreshing || !model.has_slot(slot_id))
	{
		return;
	}

	if (button == enable_button)
	{
		model.set_enabled(slot_id, false);
	}
}

void FxSlotPanel::onDisplay()
{
	clip();

	const GraphicsContext& context = getGraphicsContext();
	const float scale = window->get_ui_scale();

	if (blank)
	{
		// painted over, as the window isn't cleared between frames; what is
		// left is an empty frame, where the panel was
		Color(0, 0, 0).setFor(context);
		fill_rounded_box(context,
						 0,
						 0,
						 getWidth(),
						 getHeight(),
						 theme->corner_radius);
		theme->background.setFor(context);
		draw_rounded_box(context,
						 0,
						 0,
						 getWidth(),
						 getHeight(),
						 theme->corner_radius,
						 theme->line_very_thin);
		return;
	}

	if (ghost)
	{
		// the window isn't painted over between frames, so what is behind the
		// ghost would show through the parts of the panel that are empty
		Color(0, 0, 0).setFor(context);
		fill_rounded_box(context,
						 0,
						 0,
						 getWidth(),
						 getHeight(),
						 theme->corner_radius);
	}

	theme->background.setFor(context);
	draw_rounded_box(context,
					 0,
					 0,
					 getWidth(),
					 getHeight(),
					 theme->corner_radius,
					 theme->line_very_thin);

	// the grip: three bars
	(dragging ? theme->highlight : theme->foreground).setFor(context);
	for (const float offset : {-4.0f, 0.0f, 4.0f})
	{
		const float y = (header_height * 0.5f + offset) * scale;
		Line<float>(margin * 2 * scale, y, (grip_width - margin) * scale, y)
			.draw(context, theme->line_thin);
	}
	if (dragging)
	{
		draw_rounded_box(context,
						 0,
						 0,
						 getWidth(),
						 getHeight(),
						 theme->corner_radius,
						 theme->line_thin);
	}

	Color(255, 255, 255).setFor(context);
	const float text_size = scaled_font_size(font_role::HEADING, scale);
	draw_text_clipped(context,
					  title.c_str(),
					  theme->font.c_str(),
					  text_size,
					  Anchor::LEFT_CENTER,
					  (grip_width + 2.0f) * scale,
					  header_height * 0.5f * scale,
					  0,
					  0,
					  number_width * scale,
					  header_height * scale);

	// a selector has no label of its own
	if (!info)
	{
		return;
	}
	const float caption_size = scaled_font_size(font_role::CAPTION, scale);
	const float cell_w =
		(getWidth() - 2.0f * margin * scale) / static_cast<float>(knob_columns);
	for (size_t index = 0; index < param_count; index++)
	{
		const FxParamInfo& param = info->params[index];
		if (param.scale != FxScale::STEPPED)
		{
			continue;
		}

		const float width = cells[index].width * cell_w;
		draw_text_clipped(
			context,
			param.label,
			theme->font.c_str(),
			caption_size,
			Anchor::CENTER,
			margin * scale + cells[index].column * cell_w + width * 0.5f,
			body_top()
				+ (row_tops[cells[index].row]
				   + (row_selector_only[cells[index].row] ? selector_caption_y
														  : 0.28f * knob_size))
					  * scale,
			0,
			0,
			getWidth(),
			getHeight());
	}
}

void FxSlotPanel::onPositionChanged(const PositionChangedEvent& event)
{
	layout_children();
}

void FxSlotPanel::onResize(const ResizeEvent& event)
{
	layout_children();
}

float FxSlotPanel::body_top() const
{
	return (header_height + (has_response ? response_height : 0.0f))
		 * window->get_ui_scale();
}

void FxSlotPanel::layout_children()
{
	const float scale = window->get_ui_scale();
	const int pad = static_cast<int>(margin * scale);
	const int button_w = static_cast<int>(button_width * scale);
	const int header_h = static_cast<int>(header_height * scale);
	const int cell = static_cast<int>(knob_size * scale);
	// the columns share the width of the panel, the rows have a fixed height
	const int cell_w = std::max(1,
								(static_cast<int>(getWidth()) - 2 * pad)
									/ static_cast<int>(knob_columns));
	const int top = static_cast<int>(body_top());

	// the type selector after the number
	type_selector->setAbsolutePos(getAbsoluteX() + pad
									  + static_cast<int>(number_width * scale),
								  getAbsoluteY() + pad);
	type_selector->setSize(
		static_cast<int>(type_choices.size() * type_option_width * scale),
		std::max(1, header_h - 2 * pad));

	response_view->setAbsolutePos(getAbsoluteX() + pad,
								  getAbsoluteY() + header_h);
	response_view->setSize(
		std::max(1, static_cast<int>(getWidth()) - 2 * pad),
		std::max(1, static_cast<int>(response_height * scale) - pad));

	// the header buttons from the right
	int x = getAbsoluteX() + static_cast<int>(getWidth()) - pad;
	for (Button* const button : {static_cast<Button*>(remove_button),
								 static_cast<Button*>(enable_button)})
	{
		x -= button_w;
		button->setAbsolutePos(x, getAbsoluteY() + pad);
		button->setSize(button_w, std::max(1, header_h - 2 * pad));
		x -= pad;
	}

	for (size_t index = 0; index < knobs.size(); index++)
	{
		const int cell_x = getAbsoluteX() + pad
						 + static_cast<int>(cells[index].column) * cell_w;
		const bool selector_row = row_selector_only[cells[index].row];
		const int cell_y = getAbsoluteY() + top
						 + static_cast<int>(row_tops[cells[index].row] * scale);

		knobs[index]->setAbsolutePos(cell_x, cell_y);
		knobs[index]->setSize(cell_w, cell);

		// below the caption: at the same height as the knobs' circles in a row
		// with knobs, at the bottom of a row of its own
		const int selector_y =
			selector_row ? cell_y + static_cast<int>(selector_top * scale)
						 : cell_y + cell * 4 / 10;
		const int selector_h = selector_row
								 ? static_cast<int>(selector_height * scale)
								 : cell * 3 / 10;
		selectors[index]->setAbsolutePos(cell_x + pad, selector_y);
		selectors[index]->setSize(
			std::max(1,
					 static_cast<int>(cells[index].width) * cell_w - 2 * pad),
			std::max(1, selector_h));
	}
}

} // namespace fmpire
