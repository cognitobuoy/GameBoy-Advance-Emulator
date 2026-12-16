#include "GamepadInput.hpp"

#include "Logger.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <hidsdi.h>
#include <xinput.h>

#include <chrono>
#else
#include <GLFW/glfw3.h>
#endif

namespace gba
{
namespace
{
// Keeps only printable ASCII, which the app's font can draw.
[[nodiscard]] memory::String PrintableName(std::string_view name, std::string_view fallback)
{
    memory::String result;
    for (const char character : name)
    {
        if (character >= ' ' && character <= '~')
        {
            result += character;
        }
    }
    while (!result.empty() && result.back() == ' ')
    {
        result.pop_back();
    }
    return result.empty() ? memory::String(fallback) : result;
}
} // namespace

#if defined(_WIN32)
namespace
{
constexpr wchar_t messageWindowClassName[] = L"GameBoyAdvanceEmulatorGamepads";
constexpr USHORT genericDesktopPage = 0x01U;
constexpr USHORT joystickUsage = 0x04U;
constexpr USHORT gamepadUsage = 0x05U;
constexpr USAGE buttonPage = 0x09U;
// Generic desktop axis usages.
constexpr USAGE usageX = 0x30U;
constexpr USAGE usageY = 0x31U;
constexpr USAGE usageZ = 0x32U;
constexpr USAGE usageRx = 0x33U;
constexpr USAGE usageRy = 0x34U;
constexpr USAGE usageRz = 0x35U;
constexpr USAGE usageHat = 0x39U;
// Probing an empty XInput slot is slow, so empty slots are checked only this often.
constexpr std::chrono::seconds emptySlotProbeInterval{2};

[[nodiscard]] memory::String NarrowName(std::wstring_view name)
{
    memory::String result;
    for (const wchar_t character : name)
    {
        result += character >= L' ' && character <= L'~' ? static_cast<char>(character) : ' ';
    }
    return result;
}

[[nodiscard]] bool ContainsXInputMarker(std::wstring_view name)
{
    // XInput controllers also appear as HID devices with "IG_" in their path; XInput reads
    // them, so Raw Input skips them.
    for (std::size_t index = 0; index + 3U <= name.size(); ++index)
    {
        const wchar_t first = name[index];
        const wchar_t second = name[index + 1U];
        if ((first == L'I' || first == L'i') && (second == L'G' || second == L'g') &&
            name[index + 2U] == L'_')
        {
            return true;
        }
    }
    return false;
}

// One axis or hat of a generic HID gamepad and the range its reports use.
struct HidValue
{
    bool present{false};
    LONG minimum{0};
    LONG maximum{0};
    USHORT bitSize{0};
};

[[nodiscard]] std::optional<LONG> ReadHidValue(const HidValue& value, USAGE usage,
                                               PHIDP_PREPARSED_DATA preparsed,
                                               std::span<std::uint8_t> report)
{
    if (!value.present)
    {
        return std::nullopt;
    }
    ULONG raw = 0U;
    if (HidP_GetUsageValue(HidP_Input, genericDesktopPage, 0, usage, &raw, preparsed,
                           reinterpret_cast<PCHAR>(report.data()),
                           static_cast<ULONG>(report.size())) != HIDP_STATUS_SUCCESS)
    {
        return std::nullopt;
    }
    // Ranges with a negative minimum report two's-complement values of bitSize bits.
    if (value.minimum < 0 && value.bitSize > 0U && value.bitSize < 32U &&
        (raw & (1UL << (value.bitSize - 1U))) != 0U)
    {
        raw |= ~((1UL << value.bitSize) - 1U);
    }
    return static_cast<LONG>(raw);
}

[[nodiscard]] float NormalizedAxis(const HidValue& value, LONG raw)
{
    const double span = static_cast<double>(value.maximum) - static_cast<double>(value.minimum);
    if (span <= 0.0)
    {
        return 0.0F;
    }
    const double position = (static_cast<double>(raw) - static_cast<double>(value.minimum)) / span;
    return std::clamp(static_cast<float>(position * 2.0 - 1.0), -1.0F, 1.0F);
}
} // namespace

struct GamepadInput::Impl
{
    using GetStateFunction = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);

    struct XInputSlot
    {
        bool connected{false};
        GamepadReading reading;
        std::uint64_t lastActive{0};
        std::chrono::steady_clock::time_point nextProbe{};
    };

    enum class DeviceKind
    {
        Ignored,
        Sony,
        Generic
    };

    struct HidDevice
    {
        HANDLE handle{nullptr};
        DeviceKind kind{DeviceKind::Ignored};
        SonyController sony{SonyController::DualShock4};
        GamepadFamily family{GamepadFamily::Generic};
        memory::String name;
        memory::Vector<std::uint8_t> preparsed;
        memory::Vector<USAGE> usages;
        HidValue x;
        HidValue y;
        HidValue rightX;
        HidValue rightY;
        USAGE rightXUsage{usageZ};
        USAGE rightYUsage{usageRz};
        HidValue hat;
        GamepadReading reading;
        std::uint64_t lastActive{0};
    };

    HMODULE xinputModule{nullptr};
    GetStateFunction getState{nullptr};
    std::array<XInputSlot, XUSER_MAX_COUNT> slots{};
    HWND messageWindow{nullptr};
    memory::Vector<HidDevice> devices;
    // Raw Input packets, kept between messages; RAWINPUT needs pointer alignment.
    memory::Vector<std::uint64_t> inputBuffer;
    std::uint64_t activity{0};
    GamepadState state;

    Impl()
    {
        LoadXInput();
        CreateMessageWindow();
    }
    ~Impl()
    {
        if (messageWindow != nullptr)
        {
            DestroyWindow(messageWindow);
        }
        if (xinputModule != nullptr)
        {
            FreeLibrary(xinputModule);
        }
    }
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;

    void LoadXInput()
    {
        for (const wchar_t* library : {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"})
        {
            xinputModule = LoadLibraryW(library);
            if (xinputModule != nullptr)
            {
                break;
            }
        }
        if (xinputModule == nullptr)
        {
            GBA_LOG_WARNING("XInput is not available; Xbox controllers will not work");
            return;
        }
        // Ordinal 100 is XInputGetStateEx, which also reports the Guide button.
        FARPROC procedure = GetProcAddress(xinputModule, MAKEINTRESOURCEA(100));
        if (procedure == nullptr)
        {
            procedure = GetProcAddress(xinputModule, "XInputGetState");
        }
        getState = reinterpret_cast<GetStateFunction>(procedure);
    }

    void CreateMessageWindow()
    {
        WNDCLASSEXW windowClass{};
        windowClass.cbSize = static_cast<UINT>(sizeof(windowClass));
        windowClass.lpfnWndProc = MessageProcedure;
        windowClass.hInstance = GetModuleHandleW(nullptr);
        windowClass.lpszClassName = messageWindowClassName;
        if (RegisterClassExW(&windowClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        {
            GBA_LOG_WARNING("Could not register the controller window; only XInput will work");
            return;
        }
        // A message-only window receives Raw Input from the app's message loop.
        messageWindow = CreateWindowExW(0, messageWindowClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE,
                                        nullptr, windowClass.hInstance, this);
        if (messageWindow == nullptr)
        {
            GBA_LOG_WARNING("Could not create the controller window; only XInput will work");
            return;
        }
        const std::array<RAWINPUTDEVICE, 2> requests{
            {{genericDesktopPage, gamepadUsage, RIDEV_INPUTSINK | RIDEV_DEVNOTIFY, messageWindow},
             {genericDesktopPage, joystickUsage, RIDEV_INPUTSINK | RIDEV_DEVNOTIFY,
              messageWindow}}};
        if (RegisterRawInputDevices(requests.data(), static_cast<UINT>(requests.size()),
                                    static_cast<UINT>(sizeof(RAWINPUTDEVICE))) == FALSE)
        {
            GBA_LOG_WARNING("Could not listen for HID controllers; only XInput will work");
        }
    }

    [[nodiscard]] static LRESULT CALLBACK MessageProcedure(HWND handle, UINT message, WPARAM wParam,
                                                           LPARAM lParam)
    {
        auto* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(handle, GWLP_USERDATA));
        if (message == WM_NCCREATE)
        {
            const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
            self = static_cast<Impl*>(create->lpCreateParams);
            SetWindowLongPtrW(handle, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        if (self != nullptr)
        {
            if (message == WM_INPUT)
            {
                self->OnRawInput(reinterpret_cast<HRAWINPUT>(lParam));
            }
            else if (message == WM_INPUT_DEVICE_CHANGE)
            {
                const auto device = reinterpret_cast<HANDLE>(lParam);
                if (wParam == GIDC_ARRIVAL)
                {
                    [[maybe_unused]] const HidDevice* added = FindOrAddDevice(*self, device);
                }
                else if (wParam == GIDC_REMOVAL)
                {
                    self->RemoveDevice(device);
                }
                return 0;
            }
        }
        // WM_INPUT must reach DefWindowProc so Windows frees the input.
        return DefWindowProcW(handle, message, wParam, lParam);
    }

    void RemoveDevice(HANDLE handle)
    {
        for (auto device = devices.begin(); device != devices.end(); ++device)
        {
            if (device->handle == handle)
            {
                if (device->kind != DeviceKind::Ignored)
                {
                    GBA_LOG_INFO("Controller disconnected: %s", device->name.c_str());
                }
                devices.erase(device);
                return;
            }
        }
    }

    [[nodiscard]] static HidDevice* FindOrAddDevice(Impl& self, HANDLE handle)
    {
        for (auto& device : self.devices)
        {
            if (device.handle == handle)
            {
                return &device;
            }
        }
        self.devices.push_back(DescribeDevice(handle));
        HidDevice& added = self.devices.back();
        if (added.kind != DeviceKind::Ignored)
        {
            added.lastActive = ++self.activity;
            GBA_LOG_INFO("Controller connected: %s", added.name.c_str());
        }
        return &added;
    }

    [[nodiscard]] static HidDevice DescribeDevice(HANDLE handle)
    {
        HidDevice device;
        device.handle = handle;
        RID_DEVICE_INFO info{};
        info.cbSize = static_cast<DWORD>(sizeof(info));
        UINT size = static_cast<UINT>(sizeof(info));
        if (GetRawInputDeviceInfoW(handle, RIDI_DEVICEINFO, &info, &size) ==
                static_cast<UINT>(-1) ||
            info.dwType != RIM_TYPEHID || info.hid.usUsagePage != genericDesktopPage ||
            (info.hid.usUsage != gamepadUsage && info.hid.usUsage != joystickUsage))
        {
            return device;
        }
        UINT nameLength = 0U;
        [[maybe_unused]] const UINT nameQuery =
            GetRawInputDeviceInfoW(handle, RIDI_DEVICENAME, nullptr, &nameLength);
        memory::WString path(nameLength, L'\0');
        if (nameLength == 0U || GetRawInputDeviceInfoW(handle, RIDI_DEVICENAME, path.data(),
                                                       &nameLength) == static_cast<UINT>(-1))
        {
            return device;
        }
        if (ContainsXInputMarker(path))
        {
            return device;
        }

        const auto vendor = static_cast<std::uint16_t>(info.hid.dwVendorId);
        const auto product = static_cast<std::uint16_t>(info.hid.dwProductId);
        if (const auto sony = SonyControllerFor(vendor, product); sony.has_value())
        {
            device.kind = DeviceKind::Sony;
            device.sony = *sony;
            device.family = GamepadFamily::PlayStation;
            device.name = *sony == SonyController::DualSense ? "DualSense" : "DualShock 4";
            return device;
        }

        UINT preparsedSize = 0U;
        [[maybe_unused]] const UINT preparsedQuery =
            GetRawInputDeviceInfoW(handle, RIDI_PREPARSEDDATA, nullptr, &preparsedSize);
        device.preparsed.resize(preparsedSize);
        if (preparsedSize == 0U ||
            GetRawInputDeviceInfoW(handle, RIDI_PREPARSEDDATA, device.preparsed.data(),
                                   &preparsedSize) == static_cast<UINT>(-1))
        {
            return device;
        }
        const auto preparsed = reinterpret_cast<PHIDP_PREPARSED_DATA>(device.preparsed.data());
        HIDP_CAPS caps{};
        if (HidP_GetCaps(preparsed, &caps) != HIDP_STATUS_SUCCESS)
        {
            return device;
        }
        device.usages.resize(HidP_MaxUsageListLength(HidP_Input, buttonPage, preparsed));
        USHORT valueCount = caps.NumberInputValueCaps;
        memory::Vector<HIDP_VALUE_CAPS> values(valueCount);
        if (valueCount > 0U && HidP_GetValueCaps(HidP_Input, values.data(), &valueCount,
                                                 preparsed) == HIDP_STATUS_SUCCESS)
        {
            bool hasRx = false;
            bool hasRy = false;
            HidValue z;
            HidValue rz;
            HidValue rx;
            HidValue ry;
            for (USHORT index = 0U; index < valueCount; ++index)
            {
                const HIDP_VALUE_CAPS& value = values[index];
                if (value.UsagePage != genericDesktopPage)
                {
                    continue;
                }
                const USAGE first = value.IsRange ? value.Range.UsageMin : value.NotRange.Usage;
                const USAGE last = value.IsRange ? value.Range.UsageMax : value.NotRange.Usage;
                const HidValue range{true, value.LogicalMin, value.LogicalMax, value.BitSize};
                for (USAGE usage = first; usage <= last && usage != 0U; ++usage)
                {
                    switch (usage)
                    {
                    case usageX:
                        device.x = range;
                        break;
                    case usageY:
                        device.y = range;
                        break;
                    case usageZ:
                        z = range;
                        break;
                    case usageRx:
                        rx = range;
                        hasRx = true;
                        break;
                    case usageRy:
                        ry = range;
                        hasRy = true;
                        break;
                    case usageRz:
                        rz = range;
                        break;
                    case usageHat:
                        device.hat = range;
                        break;
                    default:
                        break;
                    }
                    if (usage == last)
                    {
                        break;
                    }
                }
            }
            // The right stick is Rx/Ry on some pads and Z/Rz on most others.
            if (hasRx && hasRy)
            {
                device.rightX = rx;
                device.rightY = ry;
                device.rightXUsage = usageRx;
                device.rightYUsage = usageRy;
            }
            else
            {
                device.rightX = z;
                device.rightY = rz;
            }
        }

        std::array<wchar_t, 128> productName{};
        const HANDLE file = CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                        nullptr, OPEN_EXISTING, 0, nullptr);
        if (file != INVALID_HANDLE_VALUE)
        {
            if (HidD_GetProductString(file, productName.data(),
                                      static_cast<ULONG>(productName.size() * sizeof(wchar_t))) ==
                FALSE)
            {
                productName[0] = L'\0';
            }
            CloseHandle(file);
        }
        productName.back() = L'\0';
        device.name = PrintableName(NarrowName(productName.data()), "USB Gamepad");
        device.family = GamepadFamilyForVendor(vendor);
        if (device.family == GamepadFamily::Generic)
        {
            device.family = GamepadFamilyForName(device.name);
        }
        device.kind = DeviceKind::Generic;
        return device;
    }

    void OnRawInput(HRAWINPUT input)
    {
        UINT size = 0U;
        if (GetRawInputData(input, RID_INPUT, nullptr, &size,
                            static_cast<UINT>(sizeof(RAWINPUTHEADER))) != 0U ||
            size == 0U)
        {
            return;
        }
        inputBuffer.resize((size + sizeof(std::uint64_t) - 1U) / sizeof(std::uint64_t));
        if (GetRawInputData(input, RID_INPUT, inputBuffer.data(), &size,
                            static_cast<UINT>(sizeof(RAWINPUTHEADER))) == static_cast<UINT>(-1))
        {
            return;
        }
        auto* raw = reinterpret_cast<RAWINPUT*>(inputBuffer.data());
        if (raw->header.dwType != RIM_TYPEHID)
        {
            return;
        }
        HidDevice* device = FindOrAddDevice(*this, raw->header.hDevice);
        if (device == nullptr || device->kind == DeviceKind::Ignored)
        {
            return;
        }
        const DWORD reportSize = raw->data.hid.dwSizeHid;
        for (DWORD index = 0U; index < raw->data.hid.dwCount; ++index)
        {
            const std::span<std::uint8_t> report(raw->data.hid.bRawData + index * reportSize,
                                                 reportSize);
            std::optional<GamepadReading> reading = device->kind == DeviceKind::Sony
                                                        ? ReadSonyReport(device->sony, report)
                                                        : ReadGenericReport(*device, report);
            if (!reading.has_value())
            {
                continue;
            }
            if (reading->buttons != device->reading.buttons)
            {
                device->lastActive = ++activity;
            }
            device->reading = *reading;
        }
    }

    [[nodiscard]] static std::optional<GamepadReading>
    ReadGenericReport(HidDevice& device, std::span<std::uint8_t> report)
    {
        const auto preparsed = reinterpret_cast<PHIDP_PREPARSED_DATA>(device.preparsed.data());
        GamepadReading reading;
        ULONG usageCount = static_cast<ULONG>(device.usages.size());
        if (usageCount > 0U &&
            HidP_GetUsages(HidP_Input, buttonPage, 0, device.usages.data(), &usageCount, preparsed,
                           reinterpret_cast<PCHAR>(report.data()),
                           static_cast<ULONG>(report.size())) == HIDP_STATUS_SUCCESS)
        {
            for (ULONG index = 0U; index < usageCount; ++index)
            {
                reading.buttons |= GenericGamepadButton(device.usages[index]);
            }
        }
        if (const auto x = ReadHidValue(device.x, usageX, preparsed, report); x.has_value())
        {
            reading.leftX = NormalizedAxis(device.x, *x);
        }
        if (const auto y = ReadHidValue(device.y, usageY, preparsed, report); y.has_value())
        {
            reading.leftY = NormalizedAxis(device.y, *y);
        }
        if (const auto x = ReadHidValue(device.rightX, device.rightXUsage, preparsed, report);
            x.has_value())
        {
            reading.rightX = NormalizedAxis(device.rightX, *x);
        }
        if (const auto y = ReadHidValue(device.rightY, device.rightYUsage, preparsed, report);
            y.has_value())
        {
            reading.rightY = NormalizedAxis(device.rightY, *y);
        }
        if (const auto hat = ReadHidValue(device.hat, usageHat, preparsed, report); hat.has_value())
        {
            const LONG steps = device.hat.maximum - device.hat.minimum + 1;
            const LONG direction = *hat - device.hat.minimum;
            // Eight-way hats count in eighths; four-way hats in quarters.
            if (steps == 8)
            {
                reading.buttons |= HatButtons(static_cast<int>(direction));
            }
            else if (steps == 4)
            {
                reading.buttons |= HatButtons(static_cast<int>(direction) * 2);
            }
        }
        AddAnalogButtons(reading);
        return reading;
    }

    void PollXInput()
    {
        if (getState == nullptr)
        {
            return;
        }
        const auto now = std::chrono::steady_clock::now();
        for (DWORD index = 0U; index < slots.size(); ++index)
        {
            XInputSlot& slot = slots[index];
            if (!slot.connected && now < slot.nextProbe)
            {
                continue;
            }
            // XInputGetStateEx writes a little past XINPUT_STATE; leave it room.
            struct
            {
                XINPUT_STATE state;
                std::array<DWORD, 4> reserved;
            } sample{};
            if (getState(index, &sample.state) != ERROR_SUCCESS)
            {
                if (slot.connected)
                {
                    GBA_LOG_INFO("Controller disconnected: Xbox controller %lu",
                                 static_cast<unsigned long>(index + 1U));
                }
                slot = {};
                slot.nextProbe = now + emptySlotProbeInterval;
                continue;
            }
            if (!slot.connected)
            {
                slot.connected = true;
                slot.lastActive = ++activity;
                GBA_LOG_INFO("Controller connected: Xbox controller %lu",
                             static_cast<unsigned long>(index + 1U));
            }
            const XINPUT_GAMEPAD& pad = sample.state.Gamepad;
            const GamepadReading reading =
                ReadXInputGamepad({pad.wButtons, pad.bLeftTrigger, pad.bRightTrigger, pad.sThumbLX,
                                   pad.sThumbLY, pad.sThumbRX, pad.sThumbRY});
            if (reading.buttons != slot.reading.buttons)
            {
                slot.lastActive = ++activity;
            }
            slot.reading = reading;
        }
    }

    void Poll(bool focused)
    {
        PollXInput();
        GamepadState next;
        std::uint64_t newest = 0U;
        for (std::size_t index = 0; index < slots.size(); ++index)
        {
            const XInputSlot& slot = slots[index];
            if (slot.connected && slot.lastActive >= newest)
            {
                newest = slot.lastActive;
                next.connected = true;
                next.family = GamepadFamily::Xbox;
                next.name = "Xbox Controller";
                next.reading = slot.reading;
            }
        }
        for (const HidDevice& device : devices)
        {
            if (device.kind != DeviceKind::Ignored && device.lastActive >= newest)
            {
                newest = device.lastActive;
                next.connected = true;
                next.family = device.family;
                next.name = device.name;
                next.reading = device.reading;
            }
        }
        if (!focused)
        {
            next.reading = {};
        }
        state = std::move(next);
    }
};
#else
struct GamepadInput::Impl
{
    struct Joystick
    {
        bool connected{false};
        GamepadFamily family{GamepadFamily::Generic};
        memory::String name;
        GamepadReading reading;
        std::uint64_t lastActive{0};
    };

    std::array<Joystick, GLFW_JOYSTICK_LAST + 1> joysticks{};
    std::uint64_t activity{0};
    GamepadState state;

    [[nodiscard]] static GamepadReading ReadMappedGamepad(const GLFWgamepadstate& pad)
    {
        constexpr std::array<std::pair<int, GamepadButton>, 15> buttons{
            {{GLFW_GAMEPAD_BUTTON_A, GamepadButton::South},
             {GLFW_GAMEPAD_BUTTON_B, GamepadButton::East},
             {GLFW_GAMEPAD_BUTTON_X, GamepadButton::West},
             {GLFW_GAMEPAD_BUTTON_Y, GamepadButton::North},
             {GLFW_GAMEPAD_BUTTON_LEFT_BUMPER, GamepadButton::LeftShoulder},
             {GLFW_GAMEPAD_BUTTON_RIGHT_BUMPER, GamepadButton::RightShoulder},
             {GLFW_GAMEPAD_BUTTON_BACK, GamepadButton::Back},
             {GLFW_GAMEPAD_BUTTON_START, GamepadButton::Start},
             {GLFW_GAMEPAD_BUTTON_GUIDE, GamepadButton::Guide},
             {GLFW_GAMEPAD_BUTTON_LEFT_THUMB, GamepadButton::LeftStick},
             {GLFW_GAMEPAD_BUTTON_RIGHT_THUMB, GamepadButton::RightStick},
             {GLFW_GAMEPAD_BUTTON_DPAD_UP, GamepadButton::DPadUp},
             {GLFW_GAMEPAD_BUTTON_DPAD_RIGHT, GamepadButton::DPadRight},
             {GLFW_GAMEPAD_BUTTON_DPAD_DOWN, GamepadButton::DPadDown},
             {GLFW_GAMEPAD_BUTTON_DPAD_LEFT, GamepadButton::DPadLeft}}};
        GamepadReading reading;
        for (const auto& [index, button] : buttons)
        {
            if (pad.buttons[index] == GLFW_PRESS)
            {
                reading.buttons |= GamepadMask(button);
            }
        }
        reading.leftX = pad.axes[GLFW_GAMEPAD_AXIS_LEFT_X];
        reading.leftY = pad.axes[GLFW_GAMEPAD_AXIS_LEFT_Y];
        reading.rightX = pad.axes[GLFW_GAMEPAD_AXIS_RIGHT_X];
        reading.rightY = pad.axes[GLFW_GAMEPAD_AXIS_RIGHT_Y];
        // GLFW reports triggers from -1 (released) to 1.
        reading.leftTrigger = (pad.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER] + 1.0F) * 0.5F;
        reading.rightTrigger = (pad.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER] + 1.0F) * 0.5F;
        return reading;
    }

    [[nodiscard]] static GamepadReading ReadUnmappedJoystick(int id)
    {
        GamepadReading reading;
        int buttonCount = 0;
        const unsigned char* buttons = glfwGetJoystickButtons(id, &buttonCount);
        for (int index = 0; buttons != nullptr && index < buttonCount; ++index)
        {
            if (buttons[index] == GLFW_PRESS)
            {
                reading.buttons |= GenericGamepadButton(static_cast<unsigned>(index) + 1U);
            }
        }
        int hatCount = 0;
        const unsigned char* hats = glfwGetJoystickHats(id, &hatCount);
        if (hats != nullptr && hatCount > 0)
        {
            const unsigned hat = hats[0];
            const auto add = [&reading, hat](unsigned bit, GamepadButton button)
            {
                if ((hat & bit) != 0U)
                {
                    reading.buttons |= GamepadMask(button);
                }
            };
            add(GLFW_HAT_UP, GamepadButton::DPadUp);
            add(GLFW_HAT_RIGHT, GamepadButton::DPadRight);
            add(GLFW_HAT_DOWN, GamepadButton::DPadDown);
            add(GLFW_HAT_LEFT, GamepadButton::DPadLeft);
        }
        int axisCount = 0;
        const float* axes = glfwGetJoystickAxes(id, &axisCount);
        if (axes != nullptr)
        {
            reading.leftX = axisCount > 0 ? axes[0] : 0.0F;
            reading.leftY = axisCount > 1 ? axes[1] : 0.0F;
            reading.rightX = axisCount > 2 ? axes[2] : 0.0F;
            reading.rightY = axisCount > 3 ? axes[3] : 0.0F;
        }
        return reading;
    }

    void Poll(bool focused)
    {
        GamepadState next;
        std::uint64_t newest = 0U;
        for (int id = 0; id <= GLFW_JOYSTICK_LAST; ++id)
        {
            Joystick& joystick = joysticks[static_cast<std::size_t>(id)];
            if (glfwJoystickPresent(id) != GLFW_TRUE)
            {
                if (joystick.connected)
                {
                    GBA_LOG_INFO("Controller disconnected: %s", joystick.name.c_str());
                }
                joystick = {};
                continue;
            }
            if (!joystick.connected)
            {
                joystick.connected = true;
                const bool mapped = glfwJoystickIsGamepad(id) == GLFW_TRUE;
                const char* name = mapped ? glfwGetGamepadName(id) : glfwGetJoystickName(id);
                joystick.name = PrintableName(name != nullptr ? name : "", "Controller");
                const char* guid = glfwGetJoystickGUID(id);
                joystick.family =
                    GamepadFamilyForVendor(VendorFromControllerGuid(guid != nullptr ? guid : ""));
                if (joystick.family == GamepadFamily::Generic)
                {
                    joystick.family = GamepadFamilyForName(joystick.name);
                }
                joystick.lastActive = ++activity;
                GBA_LOG_INFO("Controller connected: %s", joystick.name.c_str());
            }
            GamepadReading reading;
            GLFWgamepadstate pad{};
            if (glfwJoystickIsGamepad(id) == GLFW_TRUE &&
                glfwGetGamepadState(id, &pad) == GLFW_TRUE)
            {
                reading = ReadMappedGamepad(pad);
            }
            else
            {
                reading = ReadUnmappedJoystick(id);
            }
            AddAnalogButtons(reading);
            if (reading.buttons != joystick.reading.buttons)
            {
                joystick.lastActive = ++activity;
            }
            joystick.reading = reading;
            if (joystick.lastActive >= newest)
            {
                newest = joystick.lastActive;
                next.connected = true;
                next.family = joystick.family;
                next.name = joystick.name;
                next.reading = joystick.reading;
            }
        }
        if (!focused)
        {
            next.reading = {};
        }
        state = std::move(next);
    }
};
#endif

GamepadInput::GamepadInput() : impl_(memory::MakeUnique<Impl>()) {}

GamepadInput::~GamepadInput() = default;

void GamepadInput::Poll(bool focused)
{
    impl_->Poll(focused);
}

const GamepadState& GamepadInput::State() const
{
    return impl_->state;
}
} // namespace gba
