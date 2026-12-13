#include "Window.hpp"

#include "Logger.hpp"

#include <glad/gl.h>

#include <stdexcept>
#include <string>
#include <utility>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#if defined(GBA_APPLICATION_ICON_AVAILABLE)
#include "ApplicationResource.h"
#endif

#include <cstdint>
#else
#include <GLFW/glfw3.h>

#if defined(GBA_APPLICATION_ICON_PATH)
#include <fstream>
#include <optional>
#include <vector>
#endif
#endif

namespace gba {
#if !defined(_WIN32) && defined(GBA_APPLICATION_ICON_PATH)
namespace {
struct ApplicationIcon {
  int width;
  int height;
  std::vector<unsigned char> pixels;
};

std::optional<ApplicationIcon> LoadApplicationIcon() {
  std::ifstream file(GBA_APPLICATION_ICON_PATH, std::ios::binary);
  if (!file) {
    GBA_LOG_WARNING("Could not open optional application icon: %s", GBA_APPLICATION_ICON_PATH);
    return std::nullopt;
  }

  std::string magic;
  int width = 0, height = 0, maxValue = 0;
  file >> magic >> width >> height >> maxValue;
  if (!file || magic != "P6" || width <= 0 || height <= 0 || width > 1024 || height > 1024 ||
      maxValue != 255) {
    GBA_LOG_WARNING("Optional application icon is not a valid 8-bit P6 PPM: %s",
                    GBA_APPLICATION_ICON_PATH);
    return std::nullopt;
  }
  file.get();

  const auto pixelCount = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
  const auto rgbByteCount = pixelCount * 3U;
  std::vector<unsigned char> rgb(rgbByteCount);
  file.read(reinterpret_cast<char*>(rgb.data()), static_cast<std::streamsize>(rgbByteCount));
  if (file.gcount() != static_cast<std::streamsize>(rgbByteCount)) {
    GBA_LOG_WARNING("Optional application icon has incomplete pixel data: %s",
                    GBA_APPLICATION_ICON_PATH);
    return std::nullopt;
  }

  ApplicationIcon icon{width, height, std::vector<unsigned char>(pixelCount * 4U)};
  for (std::size_t index = 0; index < pixelCount; ++index) {
    const auto rgbIndex = index * 3U;
    const auto rgbaIndex = index * 4U;
    icon.pixels[rgbaIndex] = rgb[rgbIndex];
    icon.pixels[rgbaIndex + 1U] = rgb[rgbIndex + 1U];
    icon.pixels[rgbaIndex + 2U] = rgb[rgbIndex + 2U];
    icon.pixels[rgbaIndex + 3U] = 255U;
  }
  return icon;
}
} // namespace
#endif

struct Window::Impl {
  KeyCallback keyCallback;
  ScrollCallback scrollCallback;
  bool shouldClose{false};
  bool leftMousePressed{false};

#if defined(_WIN32)
  HWND handle{nullptr};
  HDC deviceContext{nullptr};
  HGLRC glContext{nullptr};

  static LRESULT CALLBACK WindowProcedure(HWND handle, UINT message, WPARAM wParam, LPARAM lParam);

  void Destroy() {
    if (glContext != nullptr) {
      if (wglGetCurrentContext() == glContext)
        wglMakeCurrent(nullptr, nullptr);
      wglDeleteContext(glContext);
      glContext = nullptr;
    }
    if (deviceContext != nullptr && handle != nullptr) {
      ReleaseDC(handle, deviceContext);
      deviceContext = nullptr;
    }
    if (handle != nullptr) {
      DestroyWindow(handle);
      handle = nullptr;
    }
  }
#else
  GLFWwindow* handle{nullptr};

  static KeyCode TranslateKey(int key) {
    switch (key) {
    case GLFW_KEY_ESCAPE:
      return KeyCode::Escape;
    case GLFW_KEY_S:
      return KeyCode::S;
    case GLFW_KEY_F1:
      return KeyCode::F1;
    case GLFW_KEY_DOWN:
      return KeyCode::Down;
    case GLFW_KEY_RIGHT:
      return KeyCode::Right;
    case GLFW_KEY_UP:
      return KeyCode::Up;
    case GLFW_KEY_LEFT:
      return KeyCode::Left;
    case GLFW_KEY_ENTER:
      return KeyCode::Enter;
    default:
      return KeyCode::Other;
    }
  }

  static void KeyEvent(GLFWwindow* window, int key, int, int action, int) {
    auto* self = static_cast<Impl*>(glfwGetWindowUserPointer(window));
    if (self != nullptr && self->keyCallback) {
      const auto translatedAction = action == GLFW_PRESS    ? KeyAction::Press
                                    : action == GLFW_REPEAT ? KeyAction::Repeat
                                                            : KeyAction::Release;
      self->keyCallback(TranslateKey(key), translatedAction);
    }
  }

  static void ScrollEvent(GLFWwindow* window, double, double yOffset) {
    auto* self = static_cast<Impl*>(glfwGetWindowUserPointer(window));
    if (self != nullptr && self->scrollCallback)
      self->scrollCallback(yOffset);
  }
#endif
};

#if defined(_WIN32)
namespace {
constexpr wchar_t windowClassName[] = L"GameBoyAdvanceEmulatorWindow";
constexpr int wglContextMajorVersion = 0x2091;
constexpr int wglContextMinorVersion = 0x2092;
constexpr int wglContextProfileMask = 0x9126;
constexpr int wglContextCoreProfile = 0x00000001;
using CreateContextAttributes = HGLRC(WINAPI*)(HDC, HGLRC, const int*);
using SwapInterval = BOOL(WINAPI*)(int);

bool IsValidWglProcedure(PROC procedure) {
  const auto address = reinterpret_cast<std::uintptr_t>(procedure);
  return procedure != nullptr && address > 3U && address != static_cast<std::uintptr_t>(-1);
}

std::wstring ToWideString(std::string_view text) {
  const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                                         static_cast<int>(text.size()), nullptr, 0);
  if (length == 0 && !text.empty())
    throw std::runtime_error("Could not convert a window string to UTF-16");
  std::wstring result(static_cast<std::size_t>(length), L'\0');
  if (length > 0 && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                                        static_cast<int>(text.size()), result.data(), length) == 0)
    throw std::runtime_error("Could not convert a window string to UTF-16");
  return result;
}

GLADapiproc LoadOpenGLFunction(const char* name) {
  const PROC address = wglGetProcAddress(name);
  if (IsValidWglProcedure(address))
    return reinterpret_cast<GLADapiproc>(address);
  static HMODULE openGlModule = GetModuleHandleW(L"opengl32.dll");
  return openGlModule == nullptr
             ? nullptr
             : reinterpret_cast<GLADapiproc>(GetProcAddress(openGlModule, name));
}
} // namespace

LRESULT CALLBACK Window::Impl::WindowProcedure(HWND handle, UINT message, WPARAM wParam,
                                               LPARAM lParam) {
  auto* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(handle, GWLP_USERDATA));
  if (message == WM_NCCREATE) {
    const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
    self = static_cast<Impl*>(create->lpCreateParams);
    SetWindowLongPtrW(handle, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  }
  if (self == nullptr)
    return DefWindowProcW(handle, message, wParam, lParam);

  switch (message) {
  case WM_CLOSE:
    self->shouldClose = true;
    return 0;
  case WM_SIZE:
    return 0;
  case WM_LBUTTONDOWN:
    self->leftMousePressed = true;
    SetCapture(handle);
    return 0;
  case WM_LBUTTONUP:
    self->leftMousePressed = false;
    ReleaseCapture();
    return 0;
  case WM_CAPTURECHANGED:
    self->leftMousePressed = false;
    return 0;
  case WM_MOUSEWHEEL:
    if (self->scrollCallback)
      self->scrollCallback(static_cast<double>(GET_WHEEL_DELTA_WPARAM(wParam)) /
                           static_cast<double>(WHEEL_DELTA));
    return 0;
  case WM_KEYDOWN:
  case WM_SYSKEYDOWN:
  case WM_KEYUP:
  case WM_SYSKEYUP: {
    KeyCode key = KeyCode::Other;
    switch (wParam) {
    case VK_ESCAPE:
      key = KeyCode::Escape;
      break;
    case 'S':
      key = KeyCode::S;
      break;
    case VK_F1:
      key = KeyCode::F1;
      break;
    case VK_DOWN:
      key = KeyCode::Down;
      break;
    case VK_RIGHT:
      key = KeyCode::Right;
      break;
    case VK_UP:
      key = KeyCode::Up;
      break;
    case VK_LEFT:
      key = KeyCode::Left;
      break;
    case VK_RETURN:
      key = KeyCode::Enter;
      break;
    default:
      break;
    }
    if (self->keyCallback) {
      const bool keyUp = message == WM_KEYUP || message == WM_SYSKEYUP;
      const bool repeat = !keyUp && (static_cast<std::uintptr_t>(lParam) & (1U << 30U)) != 0U;
      self->keyCallback(key, keyUp    ? KeyAction::Release
                             : repeat ? KeyAction::Repeat
                                      : KeyAction::Press);
    }
    return DefWindowProcW(handle, message, wParam, lParam);
  }
  default:
    return DefWindowProcW(handle, message, wParam, lParam);
  }
}

Window::Window(int width, int height, std::string_view title) : impl_(std::make_unique<Impl>()) {
  WNDCLASSEXW windowClass{};
  windowClass.cbSize = static_cast<UINT>(sizeof(windowClass));
  windowClass.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
  windowClass.lpfnWndProc = Impl::WindowProcedure;
  windowClass.hInstance = GetModuleHandleW(nullptr);
  windowClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
#if defined(GBA_APPLICATION_ICON_AVAILABLE)
  windowClass.hIcon = static_cast<HICON>(
      LoadImageW(windowClass.hInstance, MAKEINTRESOURCEW(GBA_APPLICATION_ICON_RESOURCE_ID),
                 IMAGE_ICON, 0, 0, LR_DEFAULTSIZE | LR_SHARED));
  windowClass.hIconSm = static_cast<HICON>(
      LoadImageW(windowClass.hInstance, MAKEINTRESOURCEW(GBA_APPLICATION_ICON_RESOURCE_ID),
                 IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                 LR_SHARED));
#endif
  windowClass.lpszClassName = windowClassName;
  if (RegisterClassExW(&windowClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    throw std::runtime_error("Could not register the Win32 window class");

  const auto wideTitle = ToWideString(title);
  constexpr DWORD style = WS_OVERLAPPEDWINDOW;
  RECT bounds{0, 0, width, height};
  if (AdjustWindowRect(&bounds, style, FALSE) == 0)
    throw std::runtime_error("Could not calculate the Win32 window size");

  try {
    impl_->handle =
        CreateWindowExW(0, windowClassName, wideTitle.c_str(), style, CW_USEDEFAULT, CW_USEDEFAULT,
                        bounds.right - bounds.left, bounds.bottom - bounds.top, nullptr, nullptr,
                        windowClass.hInstance, impl_.get());
    if (impl_->handle == nullptr)
      throw std::runtime_error("Could not create the Win32 window");
    impl_->deviceContext = GetDC(impl_->handle);
    if (impl_->deviceContext == nullptr)
      throw std::runtime_error("Could not acquire the Win32 device context");

    PIXELFORMATDESCRIPTOR pixelFormatDescriptor{};
    pixelFormatDescriptor.nSize = static_cast<WORD>(sizeof(pixelFormatDescriptor));
    pixelFormatDescriptor.nVersion = 1;
    pixelFormatDescriptor.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pixelFormatDescriptor.iPixelType = PFD_TYPE_RGBA;
    pixelFormatDescriptor.cColorBits = 32;
    pixelFormatDescriptor.cDepthBits = 24;
    pixelFormatDescriptor.cStencilBits = 8;
    pixelFormatDescriptor.iLayerType = PFD_MAIN_PLANE;
    const int pixelFormat = ChoosePixelFormat(impl_->deviceContext, &pixelFormatDescriptor);
    if (pixelFormat == 0 ||
        SetPixelFormat(impl_->deviceContext, pixelFormat, &pixelFormatDescriptor) == 0)
      throw std::runtime_error("Could not configure the Win32 OpenGL pixel format");

    HGLRC legacyContext = wglCreateContext(impl_->deviceContext);
    if (legacyContext == nullptr)
      throw std::runtime_error("Could not create a temporary WGL context");
    if (wglMakeCurrent(impl_->deviceContext, legacyContext) == 0) {
      wglDeleteContext(legacyContext);
      throw std::runtime_error("Could not activate a temporary WGL context");
    }
    const PROC createContextProcedure = wglGetProcAddress("wglCreateContextAttribsARB");
    if (!IsValidWglProcedure(createContextProcedure)) {
      wglMakeCurrent(nullptr, nullptr);
      wglDeleteContext(legacyContext);
      throw std::runtime_error("The graphics driver does not support modern WGL contexts");
    }
    const auto createContext = reinterpret_cast<CreateContextAttributes>(createContextProcedure);
    constexpr int contextAttributes[]{
        wglContextMajorVersion, 4, wglContextMinorVersion, 6, wglContextProfileMask,
        wglContextCoreProfile,  0};
    impl_->glContext = createContext(impl_->deviceContext, nullptr, contextAttributes);
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(legacyContext);
    if (impl_->glContext == nullptr || wglMakeCurrent(impl_->deviceContext, impl_->glContext) == 0)
      throw std::runtime_error("Could not create an OpenGL 4.6 core context");
    const PROC swapIntervalProcedure = wglGetProcAddress("wglSwapIntervalEXT");
    if (IsValidWglProcedure(swapIntervalProcedure)) {
      const auto swapInterval = reinterpret_cast<SwapInterval>(swapIntervalProcedure);
      swapInterval(1);
    }
    if (gladLoadGL(LoadOpenGLFunction) == 0)
      throw std::runtime_error("Could not load OpenGL functions");
  } catch (...) {
    impl_->Destroy();
    throw;
  }

  ShowWindow(impl_->handle, SW_SHOW);
  UpdateWindow(impl_->handle);
  GBA_LOG_DEBUG("Created native Win32 OpenGL 4.6 window: %s", std::string(title).c_str());
}
#else
Window::Window(int width, int height, std::string_view title) : impl_(std::make_unique<Impl>()) {
#if defined(__linux__)
  glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
#endif
  if (glfwInit() != GLFW_TRUE)
    throw std::runtime_error("Failed to initialize GLFW");
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#if defined(__linux__)
  glfwWindowHint(GLFW_CONTEXT_CREATION_API, GLFW_NATIVE_CONTEXT_API);
#endif
  const std::string windowTitle(title);
  impl_->handle = glfwCreateWindow(width, height, windowTitle.c_str(), nullptr, nullptr);
  if (impl_->handle == nullptr) {
    glfwTerminate();
    throw std::runtime_error("Failed to create OpenGL 4.6 window");
  }
#if defined(GBA_APPLICATION_ICON_PATH)
  const auto iconData = LoadApplicationIcon();
  if (iconData.has_value()) {
    GLFWimage iconImage{iconData->width, iconData->height, iconData->pixels.data()};
    glfwSetWindowIcon(impl_->handle, 1, &iconImage);
  }
#endif
  glfwSetWindowUserPointer(impl_->handle, impl_.get());
  glfwSetKeyCallback(impl_->handle, Impl::KeyEvent);
  glfwSetScrollCallback(impl_->handle, Impl::ScrollEvent);
  glfwMakeContextCurrent(impl_->handle);
  glfwSwapInterval(1);
  GBA_LOG_DEBUG("Created GLFW OpenGL %d.%d window: %s", 4, 6, windowTitle.c_str());
  if (gladLoadGL(reinterpret_cast<GLADloadfunc>(glfwGetProcAddress)) == 0) {
    glfwDestroyWindow(impl_->handle);
    impl_->handle = nullptr;
    glfwTerminate();
    throw std::runtime_error("Failed to load OpenGL functions");
  }
}
#endif

Window::~Window() {
#if defined(_WIN32)
  if (impl_ != nullptr)
    impl_->Destroy();
#else
  if (impl_ != nullptr && impl_->handle != nullptr)
    glfwDestroyWindow(impl_->handle);
  glfwTerminate();
#endif
}

void Window::SetKeyCallback(KeyCallback callback) {
  impl_->keyCallback = std::move(callback);
}

void Window::SetScrollCallback(ScrollCallback callback) {
  impl_->scrollCallback = std::move(callback);
}

void Window::SetTitle(std::string_view title) {
#if defined(_WIN32)
  const auto wideTitle = ToWideString(title);
  if (SetWindowTextW(impl_->handle, wideTitle.c_str()) == 0)
    throw std::runtime_error("Could not update the Win32 window title");
#else
  const std::string windowTitle(title);
  glfwSetWindowTitle(impl_->handle, windowTitle.c_str());
#endif
}

bool Window::ShouldClose() const {
#if defined(_WIN32)
  return impl_->shouldClose;
#else
  return glfwWindowShouldClose(impl_->handle) == GLFW_TRUE;
#endif
}

bool Window::LeftMousePressed() const {
#if defined(_WIN32)
  return impl_->leftMousePressed;
#else
  return glfwGetMouseButton(impl_->handle, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
#endif
}

void Window::Close() {
#if defined(_WIN32)
  impl_->shouldClose = true;
#else
  glfwSetWindowShouldClose(impl_->handle, GLFW_TRUE);
#endif
}

void Window::PollEvents() {
#if defined(_WIN32)
  MSG message{};
  while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
    if (message.message == WM_QUIT) {
      impl_->shouldClose = true;
      continue;
    }
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }
#else
  glfwPollEvents();
#endif
}

void Window::SwapBuffers() const {
#if defined(_WIN32)
  if (::SwapBuffers(impl_->deviceContext) == 0)
    throw std::runtime_error("Could not present the Win32 OpenGL frame");
#else
  glfwSwapBuffers(impl_->handle);
#endif
}

void Window::WindowSize(int& width, int& height) const {
#if defined(_WIN32)
  RECT client{};
  if (GetClientRect(impl_->handle, &client) == 0)
    throw std::runtime_error("Could not query the Win32 window size");
  width = client.right - client.left;
  height = client.bottom - client.top;
#else
  glfwGetWindowSize(impl_->handle, &width, &height);
#endif
}

void Window::FramebufferSize(int& width, int& height) const {
#if defined(_WIN32)
  WindowSize(width, height);
#else
  glfwGetFramebufferSize(impl_->handle, &width, &height);
#endif
}

bool Window::CursorPosition(double& x, double& y) {
#if defined(_WIN32)
  POINT position{};
  if (GetCursorPos(&position) == 0 || ScreenToClient(impl_->handle, &position) == 0) {
    x = -1.0;
    y = -1.0;
    impl_->leftMousePressed = false;
    return false;
  }
  x = static_cast<double>(position.x);
  y = static_cast<double>(position.y);
  return true;
#else
  glfwGetCursorPos(impl_->handle, &x, &y);
  return true;
#endif
}
} // namespace gba
