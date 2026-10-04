#include "grid_container.h"

#include <algorithm>
#include <cmath>

namespace fmpire
{

GridContainer::GridContainer(Widget* parent) :
	FMpireWidget(parent)
{
}

GridContainer::~GridContainer()
{
}

void GridContainer::add_row(const float weight,
							const float pad_front,
							const float pad_back)
{
	rows.push_back({weight, false, pad_front, pad_back});
}

void GridContainer::add_column(const float weight,
							   const float pad_front,
							   const float pad_back)
{
	columns.push_back({weight, false, pad_front, pad_back});
}

void GridContainer::add_fixed_row(const float size,
								  const float pad_front,
								  const float pad_back)
{
	rows.push_back({size, true, pad_front, pad_back});
}

void GridContainer::add_fixed_column(const float size,
									 const float pad_front,
									 const float pad_back)
{
	columns.push_back({size, true, pad_front, pad_back});
}

void GridContainer::remove_row(const uint row)
{
	if (row >= rows.size())
	{
		return;
	}

	rows.erase(rows.begin() + row);
}

void GridContainer::remove_column(const uint column)
{
	if (column >= columns.size())
	{
		return;
	}

	columns.erase(columns.begin() + column);
}

void GridContainer::configure_row(const uint row,
								  const float weight,
								  const float pad_front,
								  const float pad_back)
{
	if (row >= rows.size())
	{
		return;
	}

	rows[row] = {weight, false, pad_front, pad_back};
}

void GridContainer::configure_column(const uint column,
									 const float weight,
									 const float pad_front,
									 const float pad_back)
{
	if (column >= columns.size())
	{
		return;
	}

	columns[column] = {weight, false, pad_front, pad_back};
}

void GridContainer::put(SubWidget* widget,
						uint row,
						uint column,
						uint row_span,
						uint column_span)
{
	for (size_t grid_item = 0; grid_item < grid.size(); grid_item++)
	{
		GridChild& grid_child = grid[grid_item];
		if (grid_child.widget == widget)
		{
			grid.erase(grid.begin() + grid_item);
			grid_item--;
		}
	}
	grid.push_back({row, column, row_span, column_span, widget});
}

void GridContainer::onDisplay()
{
}

void GridContainer::onPositionChanged(const PositionChangedEvent& event)
{
	int delta_x = event.pos.getX() - event.oldPos.getX();
	int delta_y = event.pos.getY() - event.oldPos.getY();

	for (GridChild& grid_child : grid)
	{
		grid_child.widget->setAbsoluteX(grid_child.widget->getAbsoluteX()
										+ delta_x);
		grid_child.widget->setAbsoluteY(grid_child.widget->getAbsoluteY()
										+ delta_y);
	}
}

void GridContainer::onResize(const ResizeEvent& event)
{
	remove_invalid_children();
	const std::vector<int> row_borders =
		distribute_space(rows, event.size.getHeight());
	const std::vector<int> column_borders =
		distribute_space(columns, event.size.getWidth());

	const Point<int> pos = getAbsolutePos();

	for (GridChild& grid_child : grid)
	{
		const size_t last_column =
			grid_child.column + grid_child.column_span;
		const size_t last_row = grid_child.row + grid_child.row_span;

		const int min_x = column_borders[grid_child.column]
						+ ipx(columns[grid_child.column].pad_front);
		const int max_x = std::max(min_x,
								   column_borders[last_column]
									   - ipx(columns[last_column - 1].pad_back));

		const int min_y =
			row_borders[grid_child.row] + ipx(rows[grid_child.row].pad_front);
		const int max_y = std::max(min_y,
								   row_borders[last_row]
									   - ipx(rows[last_row - 1].pad_back));

		grid_child.widget->setAbsolutePos(min_x + pos.getX(),
										  min_y + pos.getY());
		grid_child.widget->setSize(max_x - min_x, max_y - min_y);
	}
}

GridContainer::GridChild* GridContainer::get_child_data(SubWidget* widget)
{
	for (GridChild& grid_child : grid)
	{
		if (grid_child.widget == widget)
		{
			return &grid_child;
		}
	}

	return nullptr;
}

void GridContainer::remove_invalid_children()
{
	std::list<SubWidget*> children = getChildren();

	for (size_t grid_item = 0; grid_item < grid.size(); grid_item++)
	{
		GridChild& grid_child = grid[grid_item];
		bool is_child = false;

		for (SubWidget* child : children)
		{
			if (child == grid_child.widget)
			{
				is_child = true;
				break;
			}
		}

		if (!is_child)
		{
			grid.erase(grid.begin() + grid_item);
			grid_item--;
		}
	}
}

std::vector<int> GridContainer::distribute_space(
	const std::vector<GridRow>& items,
	const int space) const
{
	// the fixed tracks first (as much as there is room for), the weighted ones
	// share what is left, with the rounding spread over the borders so that
	// the sizes add up to exactly the space
	std::vector<int> sizes(items.size(), 0);
	int remaining = space;
	float total_weight = 0;

	for (size_t item_idx = 0; item_idx < items.size(); item_idx++)
	{
		if (items[item_idx].fixed)
		{
			sizes[item_idx] = std::min(ipx(items[item_idx].weight), remaining);
			remaining -= sizes[item_idx];
		}
		else
		{
			total_weight += items[item_idx].weight;
		}
	}

	std::vector<int> borders(items.size() + 1, 0);
	float weight_so_far = 0;
	int weighted_allocated = 0;

	for (size_t item_idx = 0; item_idx < items.size(); item_idx++)
	{
		if (!items[item_idx].fixed && total_weight > 0)
		{
			weight_so_far += items[item_idx].weight;
			const int allocated_until = static_cast<int>(
				std::lround(remaining * weight_so_far / total_weight));
			sizes[item_idx] = allocated_until - weighted_allocated;
			weighted_allocated = allocated_until;
		}

		borders[item_idx + 1] = borders[item_idx] + sizes[item_idx];
	}

	return borders;
}

} // namespace fmpire


