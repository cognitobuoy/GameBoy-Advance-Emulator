#include "Window.hpp"

#include "Logger.hpp"

#include <glad/gl.h>

#include <array>
#include <stdexcept>
#include <string>
#include <utility>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <dwmapi.h>

#if defined(GBA_APPLICATION_ICON_AVAILABLE)
#include "ApplicationResource.h"
#endif

#include <cstdint>
#else
#include <GLFW/glfw3.h>

#if defined(__linux__)
#define GLFW_EXPOSE_NATIVE_X11
#include <GLFW/glfw3native.h>

#include <X11/Xlib.h>
#endif

#if defined(GBA_APPLICATION_ICON_PATH)
#include <fstream>
#include <optional>
#include <vector>
#endif
#endif

namespace gba
{
#if !defined(_WIN32) && defined(GBA_APPLICATION_ICON_PATH)
namespace
{
struct ApplicationIcon
{
    int width;
    int height;
    memory::Vector<unsigned char> pixels;
};

std::optional<ApplicationIcon> LoadApplicationIcon()
{
    std::ifstream file(GBA_APPLICATION_ICON_PATH, std::ios::binary);
    if (!file)
    {
        GBA_LOG_WARNING("Could not open optional application icon: %s", GBA_APPLICATION_ICON_PATH);
        return std::nullopt;
    }

    memory::String magic;
    int width = 0, height = 0, maxValue = 0;
    file >> magic >> width >> height >> maxValue;
    if (!file || magic != "P6" || width <= 0 || height <= 0 || width > 1024 || height > 1024 ||
        maxValue != 255)
    {
        GBA_LOG_WARNING("Optional application icon is not a valid 8-bit P6 PPM: %s",
                        GBA_APPLICATION_ICON_PATH);
        return std::nullopt;
    }
    file.get();

    const auto pixelCount = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    const auto rgbByteCount = pixelCount * 3U;
    memory::Vector<unsigned char> rgb(rgbByteCount);
    file.read(reinterpret_cast<char*>(rgb.data()), static_cast<std::streamsize>(rgbByteCount));
    if (file.gcount() != static_cast<std::streamsize>(rgbByteCount))
    {
        GBA_LOG_WARNING("Optional application icon has incomplete pixel data: %s",
                        GBA_APPLICATION_ICON_PATH);
        return std::nullopt;
    }

    ApplicationIcon icon{width, height, memory::Vector<unsigned char>(pixelCount * 4U)};
    for (std::size_t index = 0; index < pixelCount; ++index)
    {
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

struct Window::Impl
{
    KeyCallback keyCallback;
    TextCallback textCallback;
    ScrollCallback scrollCallback;
    bool shouldClose{false};
    bool leftMousePressed{false};
    bool themedTitleBar{false};

#if defined(_WIN32)
    HWND handle{nullptr};
    HDC deviceContext{nullptr};
    HGLRC glContext{nullptr};
    PROC swapIntervalProcedure{nullptr};
    wchar_t pendingHighSurrogate{L'\0'};
    // Icons set by SetIcon; the window keeps using them until they are replaced.
    HICON largeIcon{nullptr};
    HICON smallIcon{nullptr};

    [[nodiscard]] static LRESULT CALLBACK WindowProcedure(HWND handle, UINT message, WPARAM wParam,
                                                          LPARAM lParam);

    void Destroy()
    {
        if (glContext != nullptr)
        {
            if (wglGetCurrentContext() == glContext)
            {
                wglMakeCurrent(nullptr, nullptr);
            }
            wglDeleteContext(glContext);
            glContext = nullptr;
        }
        if (deviceContext != nullptr && handle != nullptr)
        {
            ReleaseDC(handle, deviceContext);
            deviceContext = nullptr;
        }
        if (handle != nullptr)
        {
            DestroyWindow(handle);
            handle = nullptr;
        }
        for (HICON* icon : {&largeIcon, &smallIcon})
        {
            if (*icon != nullptr)
            {
                DestroyIcon(*icon);
                *icon = nullptr;
            }
        }
    }
#else
    GLFWwindow* handle{nullptr};
#if defined(__linux__)
    std::array<GLFWcursor*, 4> resizeCursors{};
#endif

    [[nodiscard]] static KeyCode TranslateKey(int key)
    {
        if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z)
        {
            return KeyOffset(KeyCode::A, key - GLFW_KEY_A);
        }
        if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9)
        {
            return KeyOffset(KeyCode::Num0, key - GLFW_KEY_0);
        }
        if (key >= GLFW_KEY_F1 && key <= GLFW_KEY_F12)
        {
            return KeyOffset(KeyCode::F1, key - GLFW_KEY_F1);
        }
        if (key >= GLFW_KEY_KP_0 && key <= GLFW_KEY_KP_9)
        {
            return KeyOffset(KeyCode::Numpad0, key - GLFW_KEY_KP_0);
        }
        switch (key)
        {
        case GLFW_KEY_ESCAPE:
            return KeyCode::Escape;
        case GLFW_KEY_ENTER:
        case GLFW_KEY_KP_ENTER:
            return KeyCode::Enter;
        case GLFW_KEY_TAB:
            return KeyCode::Tab;
        case GLFW_KEY_BACKSPACE:
            return KeyCode::Backspace;
        case GLFW_KEY_SPACE:
            return KeyCode::Space;
        case GLFW_KEY_INSERT:
            return KeyCode::Insert;
        case GLFW_KEY_DELETE:
            return KeyCode::Delete;
        case GLFW_KEY_HOME:
            return KeyCode::Home;
        case GLFW_KEY_END:
            return KeyCode::End;
        case GLFW_KEY_PAGE_UP:
            return KeyCode::PageUp;
        case GLFW_KEY_PAGE_DOWN:
            return KeyCode::PageDown;
        case GLFW_KEY_UP:
            return KeyCode::Up;
        case GLFW_KEY_DOWN:
            return KeyCode::Down;
        case GLFW_KEY_LEFT:
            return KeyCode::Left;
        case GLFW_KEY_RIGHT:
            return KeyCode::Right;
        case GLFW_KEY_LEFT_SHIFT:
        case GLFW_KEY_RIGHT_SHIFT:
            return KeyCode::Shift;
        case GLFW_KEY_LEFT_CONTROL:
        case GLFW_KEY_RIGHT_CONTROL:
            return KeyCode::Control;
        case GLFW_KEY_LEFT_ALT:
        case GLFW_KEY_RIGHT_ALT:
            return KeyCode::Alt;
        case GLFW_KEY_MINUS:
            return KeyCode::Minus;
        case GLFW_KEY_EQUAL:
            return KeyCode::Equals;
        case GLFW_KEY_LEFT_BRACKET:
            return KeyCode::LeftBracket;
        case GLFW_KEY_RIGHT_BRACKET:
            return KeyCode::RightBracket;
        case GLFW_KEY_BACKSLASH:
            return KeyCode::Backslash;
        case GLFW_KEY_SEMICOLON:
            return KeyCode::Semicolon;
        case GLFW_KEY_APOSTROPHE:
            return KeyCode::Apostrophe;
        case GLFW_KEY_COMMA:
            return KeyCode::Comma;
        case GLFW_KEY_PERIOD:
            return KeyCode::Period;
        case GLFW_KEY_SLASH:
            return KeyCode::Slash;
        case GLFW_KEY_GRAVE_ACCENT:
            return KeyCode::Grave;
        default:
            return KeyCode::Other;
        }
    }

    static void KeyEvent(GLFWwindow* window, int key, int, int action, int)
    {
        auto* self = static_cast<Impl*>(glfwGetWindowUserPointer(window));
        if (self != nullptr && self->keyCallback)
        {
            const auto translatedAction = action == GLFW_PRESS    ? KeyAction::Press
                                          : action == GLFW_REPEAT ? KeyAction::Repeat
                                                                  : KeyAction::Release;
            self->keyCallback(TranslateKey(key), translatedAction);
        }
    }

    static void CharacterEvent(GLFWwindow* window, unsigned int codepoint)
    {
        auto* self = static_cast<Impl*>(glfwGetWindowUserPointer(window));
        if (self != nullptr && self->textCallback)
        {
            self->textCallback(static_cast<char32_t>(codepoint));
        }
    }

    static void ScrollEvent(GLFWwindow* window, double, double yOffset)
    {
        auto* self = static_cast<Impl*>(glfwGetWindowUserPointer(window));
        if (self != nullptr && self->scrollCallback)
        {
            self->scrollCallback(yOffset);
        }
    }
#endif
};

#if defined(__linux__)
namespace
{
void SendX11MoveResize(GLFWwindow* handle, long direction)
{
    Display* display = glfwGetX11Display();
    if (display == nullptr)
    {
        GBA_LOG_WARNING("Could not request an X11 window move or resize without an active display");
        return;
    }

    int windowX = 0;
    int windowY = 0;
    double cursorX = 0.0;
    double cursorY = 0.0;
    glfwGetWindowPos(handle, &windowX, &windowY);
    glfwGetCursorPos(handle, &cursorX, &cursorY);

    XEvent event{};
    event.xclient.type = ClientMessage;
    event.xclient.window = glfwGetX11Window(handle);
    event.xclient.message_type = XInternAtom(display, "_NET_WM_MOVERESIZE", False);
    event.xclient.format = 32;
    event.xclient.data.l[0] = windowX + static_cast<long>(cursorX);
    event.xclient.data.l[1] = windowY + static_cast<long>(cursorY);
    event.xclient.data.l[2] = direction;
    event.xclient.data.l[3] = Button1;
    event.xclient.data.l[4] = 1;
    if (XSendEvent(display, DefaultRootWindow(display), False,
                   SubstructureNotifyMask | SubstructureRedirectMask, &event) == 0)
    {
        GBA_LOG_WARNING("The X11 window manager rejected a move or resize request");
    }
    XFlush(display);
}
} // namespace
#endif

#if defined(_WIN32)
namespace
{
constexpr wchar_t windowClassName[] = L"GameBoyAdvanceEmulatorWindow";
constexpr int wglContextMajorVersion = 0x2091;
constexpr int wglContextMinorVersion = 0x2092;
constexpr int wglContextProfileMask = 0x9126;
constexpr int wglContextCoreProfile = 0x00000001;
using CreateContextAttributes = HGLRC(WINAPI*)(HDC, HGLRC, const int*);
using SwapInterval = BOOL(WINAPI*)(int);

[[nodiscard]] KeyCode TranslateVirtualKey(WPARAM virtualKey)
{
    if (virtualKey >= 'A' && virtualKey <= 'Z')
    {
        return KeyOffset(KeyCode::A, static_cast<int>(virtualKey - 'A'));
    }
    if (virtualKey >= '0' && virtualKey <= '9')
    {
        return KeyOffset(KeyCode::Num0, static_cast<int>(virtualKey - '0'));
    }
    if (virtualKey >= VK_F1 && virtualKey <= VK_F12)
    {
        return KeyOffset(KeyCode::F1, static_cast<int>(virtualKey - VK_F1));
    }
    if (virtualKey >= VK_NUMPAD0 && virtualKey <= VK_NUMPAD9)
    {
        return KeyOffset(KeyCode::Numpad0, static_cast<int>(virtualKey - VK_NUMPAD0));
    }
    switch (virtualKey)
    {
    case VK_ESCAPE:
        return KeyCode::Escape;
    case VK_RETURN:
        return KeyCode::Enter;
    case VK_TAB:
        return KeyCode::Tab;
    case VK_BACK:
        return KeyCode::Backspace;
    case VK_SPACE:
        return KeyCode::Space;
    case VK_INSERT:
        return KeyCode::Insert;
    case VK_DELETE:
        return KeyCode::Delete;
    case VK_HOME:
        return KeyCode::Home;
    case VK_END:
        return KeyCode::End;
    case VK_PRIOR:
        return KeyCode::PageUp;
    case VK_NEXT:
        return KeyCode::PageDown;
    case VK_UP:
        return KeyCode::Up;
    case VK_DOWN:
        return KeyCode::Down;
    case VK_LEFT:
        return KeyCode::Left;
    case VK_RIGHT:
        return KeyCode::Right;
    case VK_SHIFT:
        return KeyCode::Shift;
    case VK_CONTROL:
        return KeyCode::Control;
    case VK_MENU:
        return KeyCode::Alt;
    case VK_OEM_MINUS:
        return KeyCode::Minus;
    case VK_OEM_PLUS:
        return KeyCode::Equals;
    case VK_OEM_4:
        return KeyCode::LeftBracket;
    case VK_OEM_6:
        return KeyCode::RightBracket;
    case VK_OEM_5:
        return KeyCode::Backslash;
    case VK_OEM_1:
        return KeyCode::Semicolon;
    case VK_OEM_7:
        return KeyCode::Apostrophe;
    case VK_OEM_COMMA:
        return KeyCode::Comma;
    case VK_OEM_PERIOD:
        return KeyCode::Period;
    case VK_OEM_2:
        return KeyCode::Slash;
    case VK_OEM_3:
        return KeyCode::Grave;
    default:
        return KeyCode::Other;
    }
}

[[nodiscard]] bool IsValidWglProcedure(PROC procedure)
{
    const auto address = reinterpret_cast<std::uintptr_t>(procedure);
    return procedure != nullptr && address > 3U && address != static_cast<std::uintptr_t>(-1);
}

[[nodiscard]] memory::WString ToWideString(std::string_view text)
{
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                                           static_cast<int>(text.size()), nullptr, 0);
    if (length == 0 && !text.empty())
    {
        throw std::runtime_error("Could not convert a window string to UTF-16");
    }
    memory::WString result(static_cast<std::size_t>(length), L'\0');
    if (length > 0 &&
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                            static_cast<int>(text.size()), result.data(), length) == 0)
    {
        throw std::runtime_error("Could not convert a window string to UTF-16");
    }
    return result;
}

[[nodiscard]] GLADapiproc LoadOpenGLFunction(const char* name)
{
    const PROC address = wglGetProcAddress(name);
    if (IsValidWglProcedure(address))
    {
        return reinterpret_cast<GLADapiproc>(address);
    }
    static HMODULE openGlModule = GetModuleHandleW(L"opengl32.dll");
    return openGlModule == nullptr
               ? nullptr
               : reinterpret_cast<GLADapiproc>(GetProcAddress(openGlModule, name));
}
} // namespace

LRESULT CALLBACK Window::Impl::WindowProcedure(HWND handle, UINT message, WPARAM wParam,
                                               LPARAM lParam)
{
    auto* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(handle, GWLP_USERDATA));
    if (message == WM_NCCREATE)
    {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        self = static_cast<Impl*>(create->lpCreateParams);
        SetWindowLongPtrW(handle, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (self == nullptr)
    {
        return DefWindowProcW(handle, message, wParam, lParam);
    }

    switch (message)
    {
    case WM_CHAR:
        if (self->textCallback)
        {
            const auto character = static_cast<wchar_t>(wParam);
            if (character >= 0xD800 && character <= 0xDBFF)
            {
                self->pendingHighSurrogate = character;
                return 0;
            }
            if (character >= 0xDC00 && character <= 0xDFFF)
            {
                if (self->pendingHighSurrogate != L'\0')
                {
                    const auto codepoint =
                        0x10000U +
                        ((static_cast<char32_t>(self->pendingHighSurrogate) - 0xD800U) << 10U) +
                        (static_cast<char32_t>(character) - 0xDC00U);
                    self->pendingHighSurrogate = L'\0';
                    self->textCallback(codepoint);
                }
                return 0;
            }
            self->pendingHighSurrogate = L'\0';
            self->textCallback(static_cast<char32_t>(character));
        }
        return 0;
    case WM_NCCALCSIZE:
        if (self->themedTitleBar && wParam != FALSE)
        {
            // Let the custom title bar fill the entire window, including the
            // thin non-client strip Windows otherwise leaves above the client area.
            return 0;
        }
        return DefWindowProcW(handle, message, wParam, lParam);
    case WM_NCHITTEST:
    {
        if (!self->themedTitleBar)
        {
            return DefWindowProcW(handle, message, wParam, lParam);
        }
        const int screenX = static_cast<short>(LOWORD(lParam));
        const int screenY = static_cast<short>(HIWORD(lParam));
        RECT bounds{};
        if (GetWindowRect(handle, &bounds) != 0 && IsZoomed(handle) == 0)
        {
            const int borderX =
                GetSystemMetrics(SM_CXSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
            const int borderY =
                GetSystemMetrics(SM_CYSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
            const bool left = screenX < bounds.left + borderX;
            const bool right = screenX >= bounds.right - borderX;
            const bool top = screenY < bounds.top + borderY;
            const bool bottom = screenY >= bounds.bottom - borderY;
            if (top && left)
            {
                return HTTOPLEFT;
            }
            if (top && right)
            {
                return HTTOPRIGHT;
            }
            if (bottom && left)
            {
                return HTBOTTOMLEFT;
            }
            if (bottom && right)
            {
                return HTBOTTOMRIGHT;
            }
            if (left)
            {
                return HTLEFT;
            }
            if (right)
            {
                return HTRIGHT;
            }
            if (top)
            {
                return HTTOP;
            }
            if (bottom)
            {
                return HTBOTTOM;
            }
        }

        POINT position{screenX, screenY};
        if (ScreenToClient(handle, &position) != 0 && position.y >= 0 &&
            position.y < Window::titleBarHeight)
        {
            RECT client{};
            if (GetClientRect(handle, &client) != 0 &&
                position.x <
                    client.right - Window::titleBarButtonCount * Window::titleBarButtonWidth)
            {
                return HTCAPTION;
            }
        }
        return HTCLIENT;
    }
    case WM_CLOSE:
        self->shouldClose = true;
        return 0;
    case WM_GETMINMAXINFO:
    {
        if (!self->themedTitleBar)
        {
            return DefWindowProcW(handle, message, wParam, lParam);
        }
        auto* limits = reinterpret_cast<MINMAXINFO*>(lParam);
        const int borderX = GetSystemMetrics(SM_CXSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
        const int borderY = GetSystemMetrics(SM_CYSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
        limits->ptMinTrackSize.x = Window::minimumWidth + 2 * borderX;
        limits->ptMinTrackSize.y = Window::minimumHeight + 2 * borderY;
        return 0;
    }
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
        {
            self->scrollCallback(static_cast<double>(GET_WHEEL_DELTA_WPARAM(wParam)) /
                                 static_cast<double>(WHEEL_DELTA));
        }
        return 0;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
    case WM_KEYUP:
    case WM_SYSKEYUP:
    {
        const KeyCode key = TranslateVirtualKey(wParam);
        if (self->keyCallback)
        {
            const bool keyUp = message == WM_KEYUP || message == WM_SYSKEYUP;
            const bool repeat = !keyUp && (static_cast<std::uintptr_t>(lParam) & (1U << 30U)) != 0U;
            self->keyCallback(key, keyUp    ? KeyAction::Release
                                   : repeat ? KeyAction::Repeat
                                            : KeyAction::Press);
        }
        if (wParam == VK_MENU || wParam == VK_F10)
        {
            // Alone, these keys open the window menu and swallow the next key presses, which
            // would break them as game controls.
            return 0;
        }
        return DefWindowProcW(handle, message, wParam, lParam);
    }
    default:
        return DefWindowProcW(handle, message, wParam, lParam);
    }
}

Window::Window(int width, int height, std::string_view title, WindowDecoration decoration)
    : impl_(memory::MakeUnique<Impl>())
{
    impl_->themedTitleBar = decoration == WindowDecoration::Themed;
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
    windowClass.hIconSm = static_cast<HICON>(LoadImageW(
        windowClass.hInstance, MAKEINTRESOURCEW(GBA_APPLICATION_ICON_RESOURCE_ID), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
#endif
    windowClass.lpszClassName = windowClassName;
    if (RegisterClassExW(&windowClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    {
        throw std::runtime_error("Could not register the Win32 window class");
    }

    const auto wideTitle = ToWideString(title);
    const DWORD style = impl_->themedTitleBar ? WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX |
                                                    WS_MAXIMIZEBOX | WS_SYSMENU
                                              : WS_OVERLAPPEDWINDOW;
    RECT bounds{0, 0, width, height};
    if (AdjustWindowRect(&bounds, style, FALSE) == 0)
    {
        throw std::runtime_error("Could not calculate the Win32 window size");
    }

    try
    {
        const DWORD extendedStyle = impl_->themedTitleBar ? WS_EX_APPWINDOW : 0;
        impl_->handle =
            CreateWindowExW(extendedStyle, windowClassName, wideTitle.c_str(), style, CW_USEDEFAULT,
                            CW_USEDEFAULT, bounds.right - bounds.left, bounds.bottom - bounds.top,
                            nullptr, nullptr, windowClass.hInstance, impl_.get());
        if (impl_->handle == nullptr)
        {
            throw std::runtime_error("Could not create the Win32 window");
        }
        impl_->deviceContext = GetDC(impl_->handle);
        if (impl_->deviceContext == nullptr)
        {
            throw std::runtime_error("Could not acquire the Win32 device context");
        }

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
        {
            throw std::runtime_error("Could not configure the Win32 OpenGL pixel format");
        }

        HGLRC legacyContext = wglCreateContext(impl_->deviceContext);
        if (legacyContext == nullptr)
        {
            throw std::runtime_error("Could not create a temporary WGL context");
        }
        if (wglMakeCurrent(impl_->deviceContext, legacyContext) == 0)
        {
            wglDeleteContext(legacyContext);
            throw std::runtime_error("Could not activate a temporary WGL context");
        }
        const PROC createContextProcedure = wglGetProcAddress("wglCreateContextAttribsARB");
        if (!IsValidWglProcedure(createContextProcedure))
        {
            wglMakeCurrent(nullptr, nullptr);
            wglDeleteContext(legacyContext);
            throw std::runtime_error("The graphics driver does not support modern WGL contexts");
        }
        const auto createContext =
            reinterpret_cast<CreateContextAttributes>(createContextProcedure);
        constexpr int contextAttributes[]{
            wglContextMajorVersion, 4, wglContextMinorVersion, 6, wglContextProfileMask,
            wglContextCoreProfile,  0};
        impl_->glContext = createContext(impl_->deviceContext, nullptr, contextAttributes);
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(legacyContext);
        if (impl_->glContext == nullptr ||
            wglMakeCurrent(impl_->deviceContext, impl_->glContext) == 0)
        {
            throw std::runtime_error("Could not create an OpenGL 4.6 core context");
        }
        impl_->swapIntervalProcedure = wglGetProcAddress("wglSwapIntervalEXT");
        if (IsValidWglProcedure(impl_->swapIntervalProcedure))
        {
            const auto swapInterval = reinterpret_cast<SwapInterval>(impl_->swapIntervalProcedure);
            swapInterval(1);
        }
        if (gladLoadGL(LoadOpenGLFunction) == 0)
        {
            throw std::runtime_error("Could not load OpenGL functions");
        }
    }
    catch (...)
    {
        impl_->Destroy();
        throw;
    }

    // Windows 11 rounds the corners of the window; earlier versions ignore the request. The
    // values are DWMWA_WINDOW_CORNER_PREFERENCE and DWMWCP_ROUND, spelled out for older SDKs.
    constexpr DWORD windowCornerPreference = 33;
    constexpr DWORD roundCorners = 2;
    [[maybe_unused]] const HRESULT cornerResult = DwmSetWindowAttribute(
        impl_->handle, windowCornerPreference, &roundCorners, sizeof(roundCorners));

    ShowWindow(impl_->handle, SW_SHOW);
    UpdateWindow(impl_->handle);
    GBA_LOG_DEBUG("Created native Win32 OpenGL 4.6 window: %s", memory::String(title).c_str());
}
#else
Window::Window(int width, int height, std::string_view title, WindowDecoration decoration)
    : impl_(memory::MakeUnique<Impl>())
{
#if defined(__linux__)
    impl_->themedTitleBar = decoration == WindowDecoration::Themed;
#else
    static_cast<void>(decoration);
#endif
#if defined(__linux__)
    glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
#endif
    if (glfwInit() != GLFW_TRUE)
    {
        throw std::runtime_error("Failed to initialize GLFW");
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#if defined(__linux__)
    glfwWindowHint(GLFW_CONTEXT_CREATION_API, GLFW_NATIVE_CONTEXT_API);
    glfwWindowHint(GLFW_DECORATED, impl_->themedTitleBar ? GLFW_FALSE : GLFW_TRUE);
#endif
    const memory::String windowTitle(title);
    impl_->handle = glfwCreateWindow(width, height, windowTitle.c_str(), nullptr, nullptr);
    if (impl_->handle == nullptr)
    {
        glfwTerminate();
        throw std::runtime_error("Failed to create OpenGL 4.6 window");
    }
#if defined(__linux__)
    if (impl_->themedTitleBar)
    {
        glfwSetWindowSizeLimits(impl_->handle, Window::minimumWidth, Window::minimumHeight,
                                GLFW_DONT_CARE, GLFW_DONT_CARE);
    }
#endif
#if defined(GBA_APPLICATION_ICON_PATH)
    auto iconData = LoadApplicationIcon();
    if (iconData.has_value())
    {
        GLFWimage iconImage{iconData->width, iconData->height, iconData->pixels.data()};
        glfwSetWindowIcon(impl_->handle, 1, &iconImage);
    }
#endif
    glfwSetWindowUserPointer(impl_->handle, impl_.get());
    glfwSetKeyCallback(impl_->handle, Impl::KeyEvent);
    glfwSetCharCallback(impl_->handle, Impl::CharacterEvent);
    glfwSetScrollCallback(impl_->handle, Impl::ScrollEvent);
    glfwMakeContextCurrent(impl_->handle);
    glfwSwapInterval(1);
    GBA_LOG_DEBUG("Created GLFW OpenGL %d.%d window: %s", 4, 6, windowTitle.c_str());
    if (gladLoadGL(reinterpret_cast<GLADloadfunc>(glfwGetProcAddress)) == 0)
    {
        glfwDestroyWindow(impl_->handle);
        impl_->handle = nullptr;
        glfwTerminate();
        throw std::runtime_error("Failed to load OpenGL functions");
    }
#if defined(__linux__)
    if (impl_->themedTitleBar)
    {
        impl_->resizeCursors = {
            glfwCreateStandardCursor(GLFW_RESIZE_NWSE_CURSOR),
            glfwCreateStandardCursor(GLFW_RESIZE_NESW_CURSOR),
            glfwCreateStandardCursor(GLFW_VRESIZE_CURSOR),
            glfwCreateStandardCursor(GLFW_HRESIZE_CURSOR),
        };
    }
#endif
}
#endif

Window::~Window()
{
#if defined(_WIN32)
    if (impl_ != nullptr)
    {
        impl_->Destroy();
    }
#else
    if (impl_ != nullptr && impl_->handle != nullptr)
    {
#if defined(__linux__)
        for (auto* cursor : impl_->resizeCursors)
        {
            if (cursor != nullptr)
            {
                glfwDestroyCursor(cursor);
            }
        }
#endif
        glfwDestroyWindow(impl_->handle);
    }
    glfwTerminate();
#endif
}

void Window::SetKeyCallback(KeyCallback callback)
{
    impl_->keyCallback = std::move(callback);
}

void Window::SetTextCallback(TextCallback callback)
{
    impl_->textCallback = std::move(callback);
}

void Window::SetScrollCallback(ScrollCallback callback)
{
    impl_->scrollCallback = std::move(callback);
}

void Window::SetTitle(std::string_view title)
{
#if defined(_WIN32)
    const auto wideTitle = ToWideString(title);
    if (SetWindowTextW(impl_->handle, wideTitle.c_str()) == 0)
    {
        throw std::runtime_error("Could not update the Win32 window title");
    }
#else
    const memory::String windowTitle(title);
    glfwSetWindowTitle(impl_->handle, windowTitle.c_str());
#endif
}

#if defined(_WIN32)
namespace
{
// The smallest image at least size pixels wide, or the largest image when none is.
[[nodiscard]] const WindowIconImage* ClosestIcon(std::span<const WindowIconImage> images, int size)
{
    const WindowIconImage* best = nullptr;
    for (const auto& image : images)
    {
        const bool bigEnough = image.width >= size;
        const bool bestBigEnough = best != nullptr && best->width >= size;
        if (best == nullptr || (bigEnough && (!bestBigEnough || image.width < best->width)) ||
            (!bigEnough && !bestBigEnough && image.width > best->width))
        {
            best = &image;
        }
    }
    return best;
}

// A Win32 icon with per-pixel alpha made from an RGBA image, or nullptr on failure.
[[nodiscard]] HICON CreateIconFromImage(const WindowIconImage& image)
{
    BITMAPV5HEADER header{};
    header.bV5Size = sizeof(header);
    header.bV5Width = image.width;
    // A negative height stores the top row first, as the image does.
    header.bV5Height = -image.height;
    header.bV5Planes = 1;
    header.bV5BitCount = 32;
    header.bV5Compression = BI_BITFIELDS;
    header.bV5RedMask = 0x00FF0000U;
    header.bV5GreenMask = 0x0000FF00U;
    header.bV5BlueMask = 0x000000FFU;
    header.bV5AlphaMask = 0xFF000000U;
    void* bits = nullptr;
    HDC screen = GetDC(nullptr);
    HBITMAP color = CreateDIBSection(screen, reinterpret_cast<const BITMAPINFO*>(&header),
                                     DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (color == nullptr || bits == nullptr)
    {
        return nullptr;
    }
    const auto pixelCount =
        static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height);
    auto* destination = static_cast<std::uint8_t*>(bits);
    for (std::size_t index = 0; index < pixelCount * 4U; index += 4U)
    {
        destination[index] = image.rgba[index + 2U];
        destination[index + 1U] = image.rgba[index + 1U];
        destination[index + 2U] = image.rgba[index];
        destination[index + 3U] = image.rgba[index + 3U];
    }
    // The alpha channel decides transparency; the mask only has to exist.
    const memory::Vector<std::uint8_t> maskBits(
        static_cast<std::size_t>((image.width + 15) / 16 * 2) *
            static_cast<std::size_t>(image.height),
        0U);
    HBITMAP mask = CreateBitmap(image.width, image.height, 1, 1, maskBits.data());
    ICONINFO info{TRUE, 0, 0, mask, color};
    HICON icon = mask != nullptr ? CreateIconIndirect(&info) : nullptr;
    DeleteObject(color);
    if (mask != nullptr)
    {
        DeleteObject(mask);
    }
    return icon;
}
} // namespace
#endif

void Window::SetIcon(std::span<const WindowIconImage> images)
{
    if (images.empty())
    {
        return;
    }
#if defined(_WIN32)
    const auto replace =
        [this](HICON& current, int size, WPARAM kind, std::span<const WindowIconImage> choices)
    {
        const WindowIconImage* image = ClosestIcon(choices, size);
        HICON icon = image != nullptr ? CreateIconFromImage(*image) : nullptr;
        if (icon == nullptr)
        {
            GBA_LOG_WARNING("Could not create a %d pixel window icon", size);
            return;
        }
        SendMessageW(impl_->handle, WM_SETICON, kind, reinterpret_cast<LPARAM>(icon));
        if (current != nullptr)
        {
            DestroyIcon(current);
        }
        current = icon;
    };
    replace(impl_->largeIcon, GetSystemMetrics(SM_CXICON), ICON_BIG, images);
    replace(impl_->smallIcon, GetSystemMetrics(SM_CXSMICON), ICON_SMALL, images);
#else
    memory::Vector<GLFWimage> glfwImages;
    glfwImages.reserve(images.size());
    for (const auto& image : images)
    {
        // GLFW copies the pixels and does not write to them.
        glfwImages.push_back({image.width, image.height, const_cast<unsigned char*>(image.rgba)});
    }
    glfwSetWindowIcon(impl_->handle, static_cast<int>(glfwImages.size()), glfwImages.data());
#endif
}

void Window::SetVerticalSync(bool enabled)
{
#if defined(_WIN32)
    if (!IsValidWglProcedure(impl_->swapIntervalProcedure))
    {
        GBA_LOG_WARNING("The graphics driver does not support changing vertical sync");
        return;
    }
    const auto swapInterval = reinterpret_cast<SwapInterval>(impl_->swapIntervalProcedure);
    if (swapInterval(enabled ? 1 : 0) == 0)
    {
        GBA_LOG_WARNING("Could not change vertical sync to %s", enabled ? "on" : "off");
    }
#else
    glfwSwapInterval(enabled ? 1 : 0);
#endif
}

bool Window::ShouldClose() const
{
#if defined(_WIN32)
    return impl_->shouldClose;
#else
    return glfwWindowShouldClose(impl_->handle) == GLFW_TRUE;
#endif
}

bool Window::LeftMousePressed() const
{
#if defined(_WIN32)
    return impl_->leftMousePressed;
#else
    return glfwGetMouseButton(impl_->handle, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
#endif
}

void Window::Close()
{
#if defined(_WIN32)
    impl_->shouldClose = true;
#else
    glfwSetWindowShouldClose(impl_->handle, GLFW_TRUE);
#endif
}

void Window::Minimize()
{
#if defined(_WIN32)
    ShowWindow(impl_->handle, SW_MINIMIZE);
#else
    glfwIconifyWindow(impl_->handle);
#endif
}

void Window::ToggleMaximize()
{
    if (IsMaximized())
    {
#if defined(_WIN32)
        ShowWindow(impl_->handle, SW_RESTORE);
#else
        glfwRestoreWindow(impl_->handle);
#endif
    }
    else
    {
#if defined(_WIN32)
        ShowWindow(impl_->handle, SW_MAXIMIZE);
#else
        glfwMaximizeWindow(impl_->handle);
#endif
    }
}

bool Window::IsMaximized() const
{
#if defined(_WIN32)
    return IsZoomed(impl_->handle) != 0;
#else
    return glfwGetWindowAttrib(impl_->handle, GLFW_MAXIMIZED) == GLFW_TRUE;
#endif
}

bool Window::IsFocused() const
{
#if defined(_WIN32)
    return GetForegroundWindow() == impl_->handle;
#else
    return glfwGetWindowAttrib(impl_->handle, GLFW_FOCUSED) == GLFW_TRUE;
#endif
}

bool Window::IsWindows() const
{
#if defined(_WIN32)
    return true;
#else
    return false;
#endif
}

bool Window::HasThemedTitleBar() const
{
    return impl_->themedTitleBar;
}

void Window::BeginMove()
{
#if defined(__linux__)
    if (impl_->themedTitleBar)
    {
        SendX11MoveResize(impl_->handle, 8);
    }
#endif
}

void Window::BeginResize(ResizeEdge edge)
{
#if defined(__linux__)
    if (!impl_->themedTitleBar)
    {
        return;
    }
    long direction = -1;
    switch (edge)
    {
    case ResizeEdge::TopLeft:
        direction = 0;
        break;
    case ResizeEdge::Top:
        direction = 1;
        break;
    case ResizeEdge::TopRight:
        direction = 2;
        break;
    case ResizeEdge::Right:
        direction = 3;
        break;
    case ResizeEdge::BottomRight:
        direction = 4;
        break;
    case ResizeEdge::Bottom:
        direction = 5;
        break;
    case ResizeEdge::BottomLeft:
        direction = 6;
        break;
    case ResizeEdge::Left:
        direction = 7;
        break;
    case ResizeEdge::NoEdge:
        break;
    }
    if (direction >= 0)
    {
        SendX11MoveResize(impl_->handle, direction);
    }
#else
    static_cast<void>(edge);
#endif
}

void Window::SetResizeCursor(ResizeEdge edge)
{
#if defined(__linux__)
    if (!impl_->themedTitleBar)
    {
        glfwSetCursor(impl_->handle, nullptr);
        return;
    }
    GLFWcursor* cursor = nullptr;
    switch (edge)
    {
    case ResizeEdge::TopLeft:
    case ResizeEdge::BottomRight:
        cursor = impl_->resizeCursors[0];
        break;
    case ResizeEdge::TopRight:
    case ResizeEdge::BottomLeft:
        cursor = impl_->resizeCursors[1];
        break;
    case ResizeEdge::Top:
    case ResizeEdge::Bottom:
        cursor = impl_->resizeCursors[2];
        break;
    case ResizeEdge::Left:
    case ResizeEdge::Right:
        cursor = impl_->resizeCursors[3];
        break;
    case ResizeEdge::NoEdge:
        break;
    }
    glfwSetCursor(impl_->handle, cursor);
#else
    static_cast<void>(edge);
#endif
}

void Window::PollEvents()
{
#if defined(_WIN32)
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
    {
        if (message.message == WM_QUIT)
        {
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

void Window::SwapBuffers() const
{
#if defined(_WIN32)
    if (::SwapBuffers(impl_->deviceContext) == 0)
    {
        throw std::runtime_error("Could not present the Win32 OpenGL frame");
    }
#else
    glfwSwapBuffers(impl_->handle);
#endif
}

void Window::WindowSize(int& width, int& height) const
{
#if defined(_WIN32)
    RECT client{};
    if (GetClientRect(impl_->handle, &client) == 0)
    {
        throw std::runtime_error("Could not query the Win32 window size");
    }
    width = client.right - client.left;
    height = client.bottom - client.top;
#else
    glfwGetWindowSize(impl_->handle, &width, &height);
#endif
}

void Window::FramebufferSize(int& width, int& height) const
{
#if defined(_WIN32)
    WindowSize(width, height);
#else
    glfwGetFramebufferSize(impl_->handle, &width, &height);
#endif
}

bool Window::CursorPosition(double& x, double& y)
{
#if defined(_WIN32)
    POINT position{};
    if (GetCursorPos(&position) == 0 || ScreenToClient(impl_->handle, &position) == 0)
    {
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
