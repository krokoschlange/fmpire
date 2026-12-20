#ifndef LABEL_H_INCLUDED
#define LABEL_H_INCLUDED

#include "fmpire_widget.h"

namespace fmpire
{

class Label : public FMpireWidget
{
public:
	Label(Widget* parent);
	virtual ~Label() noexcept;

	void set_text(std::string txt);
	// One of the font_role:: constants; defaults to font_role::TITLE.
	void set_font_role(const float role_size);
	// a caption in front of a control, instead of a title
	void set_caption(bool is_caption);

protected:
	void onDisplay() override;

private:
	std::string text;
	bool caption = false;
	float font_role_size = font_role::TITLE;
};

} // namespace fmpire

#endif // LABEL_H_INCLUDED
