#include "Components/PrimaryButton.hpp"

#include "UI/UI.hpp"

namespace gba::components {
bool PrimaryButton(UI& ui, std::string_view label, float height, const UITheme& theme) {
  return ui.FlexButton(label, 0.0F, height, 0.0F, theme.accent, theme.accentText);
}
} // namespace gba::components
