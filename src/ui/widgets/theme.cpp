#include "theme.h"

namespace fmpire
{

namespace
{
// the themes only differ in their accent, everything else is shared
Theme make_theme(const Color accent, const Color accent_dim)
{
	return Theme{
		.background = Color(14, 16, 20),
		.surface = Color(25, 28, 34),
		.well = Color(10, 11, 14),
		.raised = Color(38, 43, 52),
		.hover = Color(52, 59, 72),
		.border = Color(44, 49, 59),
		.border_strong = Color(74, 82, 97),
		.text = Color(232, 234, 238),
		.text_dim = Color(141, 149, 163),
		.accent = accent,
		.accent_dim = accent_dim,
		.modulation = Color(255, 150, 40),
		.key_white = Color(214, 218, 226),
		.key_black = Color(30, 33, 41),
		.font = "Noto Sans Black",
	};
}
} // namespace

Theme ThemeCollection::themes[5] = {
	make_theme(Color(0, 128, 255), Color(35, 87, 136)),
	make_theme(Color(255, 93, 8), Color(133, 68, 34)),
	make_theme(Color(2, 255, 65), Color(35, 135, 60)),
	make_theme(Color(255, 0, 83), Color(134, 35, 67)),
	make_theme(Color(229, 229, 229), Color(109, 109, 109)),
};

} // namespace fmpire
