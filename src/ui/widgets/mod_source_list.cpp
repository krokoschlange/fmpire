#include "mod_source_list.h"

#include "Color.hpp"
#include "draw_operations.h"
#include "fmpire_window.h"

#include <algorithm>
#include <set>

namespace fmpire
{

namespace
{
constexpr size_t grid_columns = 4;
constexpr float tile_margin = 2.0f;
constexpr float macro_tile_height = 52.0f;
constexpr float macro_caption_height = 14.0f;
// a chip as high as any other control, between the margins of its tile
constexpr float midi_tile_height =
	metric::CONTROL_HEIGHT - 2.0f * metric::CONTROL_INSET + 2.0f * tile_margin;

constexpr float toggle_width = 26.0f;
constexpr float toggle_margin = 6.0f;

constexpr size_t macro_grid_rows =
	(FMPIRE_MACRO_COUNT + grid_columns - 1) / grid_columns;

struct FixedSource
{
	SourceType type;
	uint16_t index;
	const char* label;
	const char* tooltip;
};

const FixedSource fixed_sources[] = {
	{        SourceType::VELOCITY,  0,  "VEL",              "Velocity"},
	{             SourceType::KEY,  0,  "KEY",                   "Key"},
	{      SourceType::PITCH_BEND,  0,   "PB",            "Pitch bend"},
	{SourceType::CHANNEL_PRESSURE,  0,   "AT",    "Channel aftertouch"},
	{   SourceType::POLY_PRESSURE,  0,  "PAT", "Polyphonic aftertouch"},
	{         SourceType::MIDI_CC,  1,   "MW",      "Mod wheel (CC 1)"},
	{         SourceType::MIDI_CC,  2,   "BR",         "Breath (CC 2)"},
	{         SourceType::MIDI_CC, 11, "EXPR",    "Expression (CC 11)"},
};

constexpr size_t fixed_source_count =
	sizeof(fixed_sources) / sizeof(fixed_sources[0]);
constexpr size_t midi_grid_rows =
	(fixed_source_count + grid_columns - 1) / grid_columns;

bool is_fixed_cc(const uint16_t controller)
{
	for (const FixedSource& fixed : fixed_sources)
	{
		if (fixed.type == SourceType::MIDI_CC && fixed.index == controller)
		{
			return true;
		}
	}
	return false;
}

} // namespace

ModSourceList::ModSourceList(Widget* parent, StateManager& state_mgr) :
	FMpireWidget(parent),
	state_manager(state_mgr),
	model(state_mgr.get_modulation())
{
	for (size_t macro = 0; macro < FMPIRE_MACRO_COUNT; macro++)
	{
		tiles.push_back({
			{SourceType::MACRO, static_cast<uint16_t>(macro)},
			"M" + std::to_string(macro + 1),
			"Macro " + std::to_string(macro + 1)
        });

		Ref<Knob> knob = new Knob(this);
		knob->set_callback(this);
		knob->set_default_value(0);
		knob->set_value(state_manager.get_macro(macro));
		knob->set_tooltip("Macro " + std::to_string(macro + 1));
		macro_knobs.push_back(knob);
	}

	for (const FixedSource& fixed : fixed_sources)
	{
		tiles.push_back({
			{fixed.type, fixed.index},
			fixed.label,
			fixed.tooltip
        });
	}

	model.add_listener(this);
	state_manager.add_macro_listener(this);
	rebuild_rows();
}

ModSourceList::~ModSourceList() noexcept
{
	state_manager.remove_macro_listener(this);
	model.remove_listener(this);
}

float ModSourceList::get_content_height() const
{
	// rows are rebuilt on every model change, which happens before layout
	return grid_height() + rows.size() * row_height();
}

void ModSourceList::on_modulation_changed()
{
	rebuild_rows();
	repaint();
}

void ModSourceList::on_macro_changed(const size_t index, const float value)
{
	if (index < macro_knobs.size())
	{
		macro_knobs[index]->set_value(value);
	}
}

int ModSourceList::macro_of(Knob* const knob) const
{
	for (size_t macro = 0; macro < macro_knobs.size(); macro++)
	{
		if (static_cast<Knob*>(macro_knobs[macro]) == knob)
		{
			return macro;
		}
	}
	return -1;
}

void ModSourceList::drag_started(Knob* const knob)
{
	const int macro = macro_of(knob);
	if (macro >= 0)
	{
		state_manager.begin_macro_edit(macro);
	}
}

void ModSourceList::drag_ended(Knob* const knob)
{
	const int macro = macro_of(knob);
	if (macro >= 0)
	{
		state_manager.end_macro_edit(macro);
	}
}

void ModSourceList::value_changed(Knob* const knob, const float value)
{
	const int macro = macro_of(knob);
	if (macro >= 0)
	{
		state_manager.set_macro(macro, value);
	}
}

void ModSourceList::rebuild_rows()
{
	rows.clear();

	for (size_t id = 0; id < model.modulator_id_count(); id++)
	{
		if (!model.has_modulator(id))
		{
			continue;
		}

		const bool is_lfo =
			model.get_modulator(id).settings.type == ModulatorType::LFO;
		rows.push_back({
			{SourceType::MODULATOR, static_cast<uint16_t>(id)},
			std::string(is_lfo ? "LFO " : "ENV ") + std::to_string(id + 1)
        });
	}

	// controllers that are routed but don't have a fixed entry
	std::set<uint16_t> extra_controllers;
	for (size_t slot = 0; slot < model.route_slot_count(); slot++)
	{
		const RouteSettings* route = model.get_route(slot);
		if (route && route->source.type == SourceType::MIDI_CC
			&& !is_fixed_cc(route->source.index))
		{
			extra_controllers.insert(route->source.index);
		}
	}
	for (const uint16_t controller : extra_controllers)
	{
		rows.push_back({
			{SourceType::MIDI_CC, controller},
			"CC " + std::to_string(controller)
        });
	}
}

float ModSourceList::tile_width() const
{
	return getWidth() / static_cast<float>(grid_columns);
}

float ModSourceList::grid_height() const
{
	return macro_grid_rows * px(macro_tile_height)
		 + midi_grid_rows * px(midi_tile_height);
}

Rectangle<double> ModSourceList::tile_rect(const size_t tile) const
{
	const float width = tile_width();
	if (tile < FMPIRE_MACRO_COUNT)
	{
		return Rectangle<double>((tile % grid_columns) * width,
								 (tile / grid_columns) * px(macro_tile_height),
								 width,
								 px(macro_tile_height));
	}

	const size_t index = tile - FMPIRE_MACRO_COUNT;
	return Rectangle<double>((index % grid_columns) * width,
							 macro_grid_rows * px(macro_tile_height)
								 + (index / grid_columns)
									   * px(midi_tile_height),
							 width,
							 px(midi_tile_height));
}

Rectangle<double> ModSourceList::tile_toggle_rect(const size_t tile) const
{
	const Rectangle<double> rect = tile_rect(tile);
	const float height =
		tile < FMPIRE_MACRO_COUNT ? px(macro_caption_height) : rect.getHeight();
	return Rectangle<double>(rect.getX() + px(tile_margin),
							 rect.getY() + px(tile_margin),
							 rect.getWidth() - 2 * px(tile_margin),
							 height - px(tile_margin));
}

Rectangle<double> ModSourceList::tile_knob_rect(const size_t tile) const
{
	const Rectangle<double> rect = tile_rect(tile);
	return Rectangle<double>(rect.getX() + px(tile_margin),
							 rect.getY() + px(macro_caption_height),
							 rect.getWidth() - 2 * px(tile_margin),
							 rect.getHeight() - px(macro_caption_height)
								 - px(tile_margin));
}

float ModSourceList::toggle_left() const
{
	return getWidth() - px(toggle_width) - px(toggle_margin);
}

int ModSourceList::tile_at(const Point<double>& pos) const
{
	for (size_t tile = 0; tile < tiles.size(); tile++)
	{
		if (tile_rect(tile).contains(pos))
		{
			return tile;
		}
	}
	return -1;
}

int ModSourceList::row_at(const Point<double>& pos) const
{
	const double y = pos.getY() - grid_height();
	if (y < 0)
	{
		return -1;
	}

	const size_t index = static_cast<size_t>(y / row_height());
	return index < rows.size() ? static_cast<int>(index) : -1;
}

void ModSourceList::layout_knobs()
{
	for (size_t macro = 0; macro < macro_knobs.size(); macro++)
	{
		const Rectangle<double> rect = tile_knob_rect(macro);
		macro_knobs[macro]->setAbsolutePos(
			getAbsoluteX() + static_cast<int>(rect.getX()),
			getAbsoluteY() + static_cast<int>(rect.getY()));
		macro_knobs[macro]->setSize(static_cast<uint>(rect.getWidth()),
									static_cast<uint>(rect.getHeight()));
	}
}

void ModSourceList::onPositionChanged(const PositionChangedEvent& event)
{
	layout_knobs();
}

void ModSourceList::onResize(const ResizeEvent& event)
{
	layout_knobs();
}

void ModSourceList::draw_tile(const GraphicsContext& context,
							  const size_t tile,
							  const SourceId armed)
{
	const bool is_armed =
		armed.type != SourceType::NONE && armed == tiles[tile].source;

	const Rectangle<double> area = tile_rect(tile);
	const float margin = px(tile_margin);
	const Rectangle<float> box(area.getX() + margin,
							   area.getY() + margin,
							   area.getWidth() - 2 * margin,
							   area.getHeight() - 2 * margin);
	const Rectangle<double> caption = tile_toggle_rect(tile);
	const Rectangle<float> toggle(caption.getX(),
								  caption.getY(),
								  caption.getWidth(),
								  caption.getHeight());

	// macros arm through their caption, the knob below is the value; a MIDI
	// source is nothing but its toggle
	const bool has_knob = box.getHeight() > toggle.getHeight() * 1.5f;
	if (has_knob)
	{
		draw_panel(context, box);
	}
	if (is_armed || !has_knob)
	{
		fill_box(context,
				 has_knob ? toggle : box,
				 is_armed ? theme->modulation : theme->raised,
				 control_radius());
	}
	draw_label(context,
			   tiles[tile].label,
			   font_role::SMALL,
			   toggle,
			   is_armed ? theme->background : theme->text);
}

void ModSourceList::draw_row(const GraphicsContext& context,
							 const size_t index,
							 const size_t selected,
							 const SourceId armed)
{
	const Row& row = rows[index];
	const float width = getWidth();
	const float top = grid_height() + index * row_height();
	const bool is_modulator = row.source.type == SourceType::MODULATOR;
	const bool is_selected = is_modulator && row.source.index == selected;
	const bool is_armed = armed.type != SourceType::NONE && armed == row.source;

	Corner corners =
		index == 0 ? Corner::TOP
				   : (index == rows.size() - 1 ? Corner::BOTTOM : Corner::NONE);
	if (rows.size() == 1)
	{
		corners = Corner::ALL;
	}

	const Rectangle<float> box(0, top, width, row_height());
	fill_box(context,
			 box,
			 is_selected ? theme->accent_dim : theme->well,
			 control_radius(),
			 corners);
	draw_well_frame(context, box, corners);

	if (is_modulator)
	{
		const float thumbnail_left = width * 0.4f;
		const float thumbnail_width =
			std::max(toggle_left() - px(8), thumbnail_left + px(2))
			- thumbnail_left;
		const Curve& curve = model.get_modulator(row.source.index).curve;
		const size_t sample_count =
			std::max<size_t>((size_t) thumbnail_width, 2);
		std::vector<Point<float>> points(sample_count);
		for (size_t i = 0; i < sample_count; i++)
		{
			const float pos = (float) i / (sample_count - 1);
			points[i].setX(thumbnail_left + pos * thumbnail_width);
			points[i].setY(top
						   + row_height() * (0.85f - 0.7f * curve.sample(pos)));
		}
		(is_selected ? theme->text : theme->accent).setFor(context);
		draw_line_string(context, points, line());
	}

	draw_label(context,
			   row.label,
			   font_role::SMALL,
			   Rectangle<float>(px(metric::PADDING),
								top,
								toggle_left() - px(metric::PADDING),
								row_height()),
			   theme->text,
			   Anchor::LEFT_CENTER);

	// program toggle
	const Rectangle<float> toggle(
		toggle_left(),
		top
			+ (row_height()
			   - px(metric::CONTROL_HEIGHT - 2.0f * metric::CONTROL_INSET))
				  * 0.5f,
		px(toggle_width),
		px(metric::CONTROL_HEIGHT - 2.0f * metric::CONTROL_INSET));
	fill_box(context,
			 toggle,
			 is_armed ? theme->modulation : theme->raised,
			 control_radius());
	draw_label(context,
			   "M",
			   font_role::SMALL,
			   toggle,
			   is_armed ? theme->background : theme->text);
}

void ModSourceList::onDisplay()
{
	clip();

	const GraphicsContext& context = getGraphicsContext();
	const size_t selected = model.get_selected_modulator();
	const SourceId armed = model.get_armed_source();

	for (size_t tile = 0; tile < tiles.size(); tile++)
	{
		draw_tile(context, tile, armed);
	}

	for (size_t index = 0; index < rows.size(); index++)
	{
		draw_row(context, index, selected, armed);
	}
}

bool ModSourceList::onMouse(const MouseEvent& event)
{
	// the macro knobs
	const bool is_handled = FMpireWidget::onMouse(event);

	if (is_handled || !event.press || event.button != 1
		|| !contains_clipped(event.pos))
	{
		return is_handled;
	}

	const int tile = tile_at(event.pos);
	if (tile >= 0)
	{
		if (tile_toggle_rect(tile).contains(event.pos))
		{
			model.set_armed_source(tiles[tile].source);
		}
		return true;
	}

	const int index = row_at(event.pos);
	if (index < 0)
	{
		return false;
	}

	const Row& row = rows[index];
	if (event.pos.getX() >= toggle_left())
	{
		model.set_armed_source(row.source);
	}
	else if (row.source.type == SourceType::MODULATOR)
	{
		model.select_modulator(row.source.index);
	}
	return true;
}

bool ModSourceList::onMotion(const MotionEvent& event)
{
	if (FMpireWidget::onMotion(event))
	{
		return true;
	}

	if (contains_clipped(event.pos))
	{
		const int tile = tile_at(event.pos);
		if (tile >= 0 && tile_toggle_rect(tile).contains(event.pos))
		{
			show_tooltip(tiles[tile].tooltip,
						 event.absolutePos.getX(),
						 event.absolutePos.getY());
		}
	}
	return false;
}

} // namespace fmpire
