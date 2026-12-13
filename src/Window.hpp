#pragma once

#include <functional>
#include <memory>
#include <string_view>

namespace gba {
enum class KeyCode { Escape, S, F1, Down, Right, Up, Left, Enter, Other };
enum class KeyAction { Press, Repeat, Release };

class Window {
public:
  using KeyCallback = std::function<void(KeyCode, KeyAction)>;
  using ScrollCallback = std::function<void(double)>;

  Window(int width, int height, std::string_view title);
  ~Window();
  Window(const Window&) = delete;
  Window& operator=(const Window&) = delete;

  void SetKeyCallback(KeyCallback callback);
  void SetScrollCallback(ScrollCallback callback);
  void SetTitle(std::string_view title);
  bool ShouldClose() const;
  bool LeftMousePressed() const;
  void Close();
  void PollEvents();
  void SwapBuffers() const;
  void WindowSize(int& width, int& height) const;
  void FramebufferSize(int& width, int& height) const;
  bool CursorPosition(double& x, double& y);

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
} // namespace gba
