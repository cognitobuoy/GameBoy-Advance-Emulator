#include "Components/TonalButton.hpp"

#include "UI/UI.hpp"

namespace gba::components {
bool TonalButton(UI& ui, std::string_view label, float height, const UITheme& theme,
                 bool selected) {
  return ui.FlexButton(label, 0.0F, height, 0.0F, selected ? theme.cardSelected : theme.card,
                       selected ? theme.borderSelected : theme.text);
}
} // namespace gba::components
