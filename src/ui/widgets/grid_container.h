#ifndef FMPIRE_GRID_CONTAINER_H_INCLUDED
#define FMPIRE_GRID_CONTAINER_H_INCLUDED

#include "fmpire_widget.h"

#include <vector>

namespace fmpire
{

class GridContainer : public FMpireWidget
{
public:
	explicit GridContainer(Widget* parent);
	virtual ~GridContainer();

	// Rows and columns are either weighted (they share the space left by the
	// fixed ones in proportion to their weights) or fixed (a size in design
	// pixels, including the paddings). Paddings are design pixels as well:
	// they are multiplied by the window's UI scale, so they stay the same on
	// all sides when the window is resized to another aspect ratio.
	void add_row(float weight, float pad_front, float pad_back);
	void add_column(float weight, float pad_front, float pad_back);
	void add_fixed_row(float size, float pad_front, float pad_back);
	void add_fixed_column(float size, float pad_front, float pad_back);

	void remove_row(uint row);
	void remove_column(uint column);

	void configure_row(uint row, float weight, float pad_front, float pad_back);
	void configure_column(uint column,
						  float weight,
						  float pad_front,
						  float pad_back);

	void put(SubWidget* widget,
			 uint row,
			 uint column,
			 uint row_span = 1,
			 uint column_span = 1);

protected:
	void onDisplay() override;
	void onPositionChanged(const PositionChangedEvent& event) override;
	void onResize(const ResizeEvent& event) override;

private:
	struct GridChild
	{
		uint row;
		uint column;
		uint row_span;
		uint column_span;
		SubWidget* widget;
	};

	struct GridRow
	{
		// weighted: the share of the space left by the fixed tracks; fixed: the
		// size in design pixels
		float weight;
		bool fixed;
		float pad_front;
		float pad_back;
	};

	std::vector<GridRow> rows;
	std::vector<GridRow> columns;
	std::vector<GridChild> grid;

	GridChild* get_child_data(SubWidget* widget);
	void remove_invalid_children();

	// The borders between the tracks (and the outer ones) in pixels.
	std::vector<int> distribute_space(const std::vector<GridRow>& items,
									  int space) const;
};


} // namespace fmpire

#endif // FMPIRE_GRID_CONTAINER_H_INCLUDED
