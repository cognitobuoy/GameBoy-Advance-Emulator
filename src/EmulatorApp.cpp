#include "EmulatorApp.hpp"

#include "BuildInfo.hpp"
#include "Logger.hpp"
#include "pages/LibraryPage.hpp"
#include "pages/SettingsPage.hpp"

#include <algorithm>
#include <string>
#include <utility>

namespace gba {
namespace {
constexpr int initialWidth = 960;
constexpr int initialHeight = 700;
} // namespace

EmulatorApp::EmulatorApp(AppConfig config, std::string configPath, Localization localization,
                         std::string badgePath, std::string localeDirectory)
    : window_(initialWidth, initialHeight, localization.Text("window.title")), renderer_(),
      config_(std::move(config)), ui_(renderer_, config_.uiTheme),
      localization_(std::move(localization)), configPath_(std::move(configPath)),
      localeDirectory_(std::move(localeDirectory)), badge_(renderer_.LoadImage(badgePath)) {
  window_.SetKeyCallback([this](KeyCode key, KeyAction action) { OnKey(key, action); });
  window_.SetScrollCallback([this](double yOffset) { OnScroll(yOffset); });
}

void EmulatorApp::OnScroll(double yOffset) {
  if (page_ == Page::Library)
    libraryScrollOffset_ =
        std::max(0.0F, libraryScrollOffset_ - static_cast<float>(yOffset) * 48.0F);
}

void EmulatorApp::OnKey(KeyCode key, KeyAction action) {
  if (action != KeyAction::Press && action != KeyAction::Repeat)
    return;
  if (key == KeyCode::Escape && page_ == Page::Settings) {
    page_ = Page::Library;
    return;
  }
  if (key == KeyCode::S || key == KeyCode::F1) {
    page_ = page_ == Page::Library ? Page::Settings : Page::Library;
    return;
  }
  if (page_ == Page::Settings)
    return;
  if (key == KeyCode::Down || key == KeyCode::Right) {
    selected_ = (selected_ + 1) % static_cast<int>(games_.size());
    libraryScrollOffset_ =
        std::max(libraryScrollOffset_, static_cast<float>(selected_ / libraryColumns_) * 200.0F);
  } else if (key == KeyCode::Up || key == KeyCode::Left) {
    selected_ = (selected_ + static_cast<int>(games_.size()) - 1) % static_cast<int>(games_.size());
    libraryScrollOffset_ =
        std::min(libraryScrollOffset_, static_cast<float>(selected_ / libraryColumns_) * 200.0F);
  } else if (key == KeyCode::Enter) {
    launchRequested_ = true;
  } else if (key == KeyCode::Escape) {
    window_.Close();
  }
}

void EmulatorApp::Run() {
  while (!window_.ShouldClose()) {
    DrawFrame();
    window_.PollEvents();
  }
}

void EmulatorApp::DrawFrame() {
  int width = 0, height = 0;
  window_.FramebufferSize(width, height);
  double mouseX = 0.0, mouseY = 0.0;
  const bool cursorAvailable = window_.CursorPosition(mouseX, mouseY);
  int logicalWidth = 0, logicalHeight = 0;
  window_.WindowSize(logicalWidth, logicalHeight);
  if (logicalWidth > 0 && logicalHeight > 0) {
    mouseX *= static_cast<double>(width) / static_cast<double>(logicalWidth);
    mouseY *= static_cast<double>(height) / static_cast<double>(logicalHeight);
  }

  renderer_.BeginFrame(width, height, config_.uiTheme.canvas);
  ui_.BeginFrame(static_cast<float>(mouseX), static_cast<float>(mouseY),
                 cursorAvailable && window_.LeftMousePressed(), static_cast<float>(width),
                 static_cast<float>(height));
  const float viewportScale = std::clamp(std::min(static_cast<float>(width) / initialWidth,
                                                  static_cast<float>(height) / initialHeight),
                                         0.65F, 1.35F);
  const float scale = viewportScale * config_.uiTheme.componentScale;
  auto theme = config_.uiTheme;
  theme.componentScale = scale;
  theme.componentSpacing *= viewportScale;
  theme.componentPadding *= viewportScale;
  theme.margin *= viewportScale;
  theme.radius *= viewportScale;
  theme.borderWidth *= viewportScale;
  theme.buttonHeight *= viewportScale;
  ui_.SetTheme(theme);
  ui_.BeginRoot(FlexDirection::Column, theme.componentPadding, theme.componentSpacing, theme.panel,
                theme.margin, theme.radius);

  PageAction action = PageAction::None;
  if (page_ == Page::Settings) {
    const auto oldLanguage = localization_.Language();
    action =
        pages::DrawSettingsPage(ui_, localization_, config_, configPath_, localeDirectory_,
                                applicationVersion, scale, themeDropdownOpen_, localeDropdownOpen_);
    if (oldLanguage != localization_.Language())
      window_.SetTitle(localization_.Text("window.title"));
  } else {
    libraryColumns_ = width < 680 ? 1 : (width < 1040 ? 2 : 3);
    action = pages::DrawLibraryPage(ui_, localization_, theme, static_cast<float>(width),
                                    static_cast<float>(height), scale, badge_, games_, selected_,
                                    launchRequested_, libraryScrollOffset_, applicationVersion);
  }
  if (action == PageAction::Settings)
    page_ = Page::Settings;
  else if (action == PageAction::Library)
    page_ = Page::Library;
  ui_.EndContainer();
  renderer_.EndFrame();
  window_.SwapBuffers();
}
} // namespace gba
