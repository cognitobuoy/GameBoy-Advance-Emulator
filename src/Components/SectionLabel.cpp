#include "Components/SectionLabel.hpp"

#include "UI/UI.hpp"

namespace gba::components {
void SectionLabel(UI& ui, std::string_view label, float scale, const UITheme& theme) {
  ui.Text(label, 28.0F * scale, 1.25F * scale * theme.textScale, theme.mutedText);
}
} // namespace gba::components
