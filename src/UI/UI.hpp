#pragma once

#include "Renderer2D.hpp"

#include <string_view>
#include <vector>

namespace gba {
enum class FlexDirection { Row, Column };
enum class UIColorTheme { Material, CatppuccinMocha, Matrix };

struct Insets {
  float top{0.0F};
  float right{0.0F};
  float bottom{0.0F};
  float left{0.0F};
};

struct UITheme {
  UIColorTheme colorTheme{UIColorTheme::Material};
  Color canvas{250.0F / 255.0F, 250.0F / 255.0F, 250.0F / 255.0F, 1.0F};
  Color panel{1.0F, 1.0F, 1.0F, 1.0F};
  Color card{1.0F, 1.0F, 1.0F, 1.0F};
  Color cardSelected{227.0F / 255.0F, 242.0F / 255.0F, 253.0F / 255.0F, 1.0F};
  Color border{189.0F / 255.0F, 189.0F / 255.0F, 189.0F / 255.0F, 1.0F};
  Color borderSelected{25.0F / 255.0F, 118.0F / 255.0F, 210.0F / 255.0F, 1.0F};
  Color text{33.0F / 255.0F, 33.0F / 255.0F, 33.0F / 255.0F, 1.0F};
  Color mutedText{117.0F / 255.0F, 117.0F / 255.0F, 117.0F / 255.0F, 1.0F};
  Color accent{25.0F / 255.0F, 118.0F / 255.0F, 210.0F / 255.0F, 1.0F};
  Color accentText{1.0F, 1.0F, 1.0F, 1.0F};
  float componentScale{1.0F};
  float componentSpacing{16.0F};
  float componentPadding{20.0F};
  float margin{24.0F};
  float radius{16.0F};
  float borderWidth{1.0F};
  float buttonHeight{40.0F};
  float buttonRadius{20.0F};
  float textScale{1.0F};
  float hoverBrightness{0.05F};
};

inline constexpr UITheme defaultUITheme{};

class UI {
public:
  explicit UI(Renderer2D& renderer, UITheme theme = defaultUITheme)
      : renderer_(renderer), theme_(theme) {}
  const UITheme& Theme() const {
    return theme_;
  }
  void SetTheme(UITheme theme) {
    theme_ = theme;
  }
  void BeginFrame(float mouseX, float mouseY, bool mousePressed, float viewportWidth = 0.0F,
                  float viewportHeight = 0.0F);
  void BeginRoot(FlexDirection direction, float padding, float gap, Color background,
                 float margin = 0.0F, float radius = 0.0F);
  void BeginContainer(float x, float y, float width, float height, FlexDirection direction,
                      float gap, float padding, Color background, float radius = 8.0F,
                      Insets margin = {}, Color borderColor = {0, 0, 0, 0},
                      float borderWidth = 0.0F);
  // Places a child at the current flex cursor. A zero cross-axis size stretches
  // to the parent; a zero main-axis size consumes the remaining parent space.
  void BeginFlexContainer(FlexDirection direction, float width, float height, float gap,
                          float padding, Color background, float radius = 8.0F,
                          float flexGrow = 0.0F, Insets margin = {},
                          Color borderColor = {0, 0, 0, 0}, float borderWidth = 0.0F);
  float BeginScrollArea(float height, float contentHeight, float& scrollOffset);
  void EndContainer();
  void Text(std::string_view value, float height, float scale, Color color, Insets margin = {});
  bool Button(std::string_view value, float width, float height, Color color,
              Color textColor = {0.94F, 0.97F, 1.0F, 1.0F}, Insets margin = {});
  bool FlexButton(std::string_view value, float basis, float height, float flexGrow, Color color,
                  Color textColor = {0.94F, 0.97F, 1.0F, 1.0F}, Insets margin = {});
  bool FlexButtonWithChevron(std::string_view value, float basis, float height, float flexGrow,
                             Color color, Color textColor, bool chevronUp, Insets margin = {});
  void Image(GLuint texture, float width, float height, Insets margin = {});

private:
  struct Container {
    float x, y, width, height, cursorX, cursorY, gap, padding;
    FlexDirection direction;
    bool scrollArea{false};
    float scrollViewportY{0.0F};
    float scrollViewportHeight{0.0F};
    float contentHeight{0.0F};
    float scrollOffset{0.0F};
    float scrollViewportWidth{0.0F};
  };
  struct ScrollBarGeometry {
    float trackX{0.0F};
    float trackY{0.0F};
    float trackWidth{0.0F};
    float trackHeight{0.0F};
    float contentGutter{0.0F};
    float thumbY{0.0F};
    float thumbHeight{0.0F};
    float thumbTravel{0.0F};
    float maxOffset{0.0F};
    bool visible{false};
  };
  ScrollBarGeometry CalculateScrollBar(float x, float y, float width, float viewportHeight,
                                       float contentHeight, float scrollOffset) const;
  bool NextRect(float width, float height, Insets margin, float& x, float& y);
  bool NextFlexRect(float width, float height, float grow, Insets margin, float& x, float& y,
                    float& resolvedWidth, float& resolvedHeight);
  bool FlexButtonImpl(std::string_view value, float basis, float height, float flexGrow,
                      Color color, Color textColor, Insets margin, bool showChevron,
                      bool chevronUp);
  Renderer2D& renderer_;
  UITheme theme_;
  std::vector<Container> stack_;
  float mouseX_{0.0F};
  float mouseY_{0.0F};
  bool mousePressed_{false};
  bool mouseClicked_{false};
  bool previousMousePressed_{false};
  bool scrollBarDragging_{false};
  float scrollBarDragOffset_{0.0F};
  float viewportWidth_{0.0F};
  float viewportHeight_{0.0F};
};
} // namespace gba
