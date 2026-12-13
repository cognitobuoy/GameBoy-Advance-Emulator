#include "Components/SectionLabel.hpp"

#include "UI/UI.hpp"

namespace gba::components
{
void SectionLabel(UI& ui, std::string_view label, float scale, const UITheme& theme)
{
    ui.Text(label, theme.sectionLabelWidth * scale,
            theme.sectionLabelTextScale * scale * theme.textScale, theme.mutedText);
}
} // namespace gba::components
