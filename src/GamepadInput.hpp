#pragma once

#include "Gamepad.hpp"
#include "MemoryArena.hpp"

namespace gba
{
// Reads game controllers. On Windows, Xbox and other XInput controllers come through XInput,
// and PlayStation (DualShock 4 and DualSense) and other HID gamepads through Raw Input; their
// messages arrive while the app pumps its window messages. Elsewhere GLFW reads them, so a
// Window must exist first. The app listens to the controller used most recently.
class GamepadInput
{
  public:
    GamepadInput();
    ~GamepadInput();
    GamepadInput(const GamepadInput&) = delete;
    GamepadInput& operator=(const GamepadInput&) = delete;

    // Samples every controller. While focused is false (another app is in front) the
    // controller reports no buttons held, so games do not react to input meant for others.
    void Poll(bool focused);
    [[nodiscard]] const GamepadState& State() const;

  private:
    struct Impl;
    memory::UniquePtr<Impl> impl_;
};
} // namespace gba
