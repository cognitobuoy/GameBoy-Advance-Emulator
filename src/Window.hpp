#pragma once

#include "KeyCode.hpp"
#include "MemoryArena.hpp"

#include <cstdint>
#include <functional>
#include <span>
#include <string_view>

namespace gba
{
enum class KeyAction
{
    Press,
    Repeat,
    Release
};
enum class ResizeEdge
{
    NoEdge,
    Top,
    TopRight,
    Right,
    BottomRight,
    Bottom,
    BottomLeft,
    Left,
    TopLeft
};
// One size of a window icon: width x height pixels of red, green, blue, and alpha bytes, with
// straight alpha and the top row first.
struct WindowIconImage
{
    int width;
    int height;
    const std::uint8_t* rgba;
};

enum class WindowDecoration
{
    Native,
    Themed
};

class Window
{
  public:
    static constexpr int titleBarHeight = 40;
    static constexpr int titleBarButtonWidth = 46;
    static constexpr int titleBarButtonCount = 3;
    static constexpr int resizeBorderWidth = 6;
    static constexpr int minimumWidth = 480;
    static constexpr int minimumHeight = 320;

    using KeyCallback = std::function<void(KeyCode, KeyAction)>;
    using TextCallback = std::function<void(char32_t)>;
    using ScrollCallback = std::function<void(double)>;

    Window() = delete;
    Window(int width, int height, std::string_view title,
           WindowDecoration decoration = WindowDecoration::Native);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    void SetKeyCallback(KeyCallback callback);
    void SetTextCallback(TextCallback callback);
    void SetScrollCallback(ScrollCallback callback);
    void SetTitle(std::string_view title);
    // Replaces the icon shown in the title bar, taskbar, and window switcher. Pass several sizes;
    // each platform uses the ones closest to the sizes it displays.
    void SetIcon(std::span<const WindowIconImage> images);
    void SetVerticalSync(bool enabled);
    [[nodiscard]] bool ShouldClose() const;
    [[nodiscard]] bool LeftMousePressed() const;
    void Close();
    void Minimize();
    void ToggleMaximize();
    [[nodiscard]] bool IsMaximized() const;
    // True while this window is the one receiving keyboard input.
    [[nodiscard]] bool IsFocused() const;
    [[nodiscard]] bool IsWindows() const;
    [[nodiscard]] bool HasThemedTitleBar() const;
    void BeginMove();
    void BeginResize(ResizeEdge edge);
    void SetResizeCursor(ResizeEdge edge);
    void PollEvents();
    void SwapBuffers() const;
    void WindowSize(int& width, int& height) const;
    void FramebufferSize(int& width, int& height) const;
    [[nodiscard]] bool CursorPosition(double& x, double& y);

  private:
    struct Impl;
    memory::UniquePtr<Impl> impl_;
};
} // namespace gba
