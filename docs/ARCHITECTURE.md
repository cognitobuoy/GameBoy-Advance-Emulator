# Architecture

[Back to README](../README.md) · [Building](BUILDING.md) · [Configuration](CONFIGURATION.md)

## Source layout

| Path | Responsibility |
| --- | --- |
| `src/PlatformEntry.cpp`, `src/Main.cpp` | Platform entry point, startup, and configuration loading. |
| `src/EmulatorApp.*` | Main loop, input routing, page switching, frame pacing, the save-state prompt shown when launching a game, and the playing screen: top bar, controls panel, pause menu, and save-state messages. |
| `src/SingleInstance.*` | The per-user lock that keeps a second copy of the app from running, and brings the running copy's window forward instead. |
| `src/KeyCode.*`, `src/KeyBindings.*` | Platform-neutral key codes with config names, and the mapping from keys to GBA buttons. |
| `src/Gamepad.*` | Platform-neutral controller buttons with config names and Xbox and PlayStation labels, the mapping from controller buttons to GBA buttons, and pure readers for XInput state and DualShock 4, DualSense, and generic HID reports. |
| `src/GamepadInput.*` | Reads controllers: XInput and Raw Input HID on Windows, the GLFW joystick and gamepad API elsewhere. |
| `src/EmulatorCore.*` | ROM loading, CPU, memory map, video, sound, DMA, timers, keypad, cartridge saves, and save states. |
| `src/RomLibrary.*` | ROM scanning, header parsing, display names, search, sorting, and the save and save-state paths for each ROM. |
| `src/RomThumbnails.*` | Headless preview capture, frame scoring, the PPM thumbnail cache, and the background `ThumbnailLoader`. |
| `src/pages/` | Library, Settings, Controller, and Controller test screens, plus `PageWidgets` (section headers, page headers, and saving config changes) shared by the settings screens. Each screen exposes a draw function that returns a `PageAction`. |
| `src/Components/` | Reusable widgets: `Card`, `PrimaryButton`, `TonalButton`, `SectionLabel`, `Dropdown`, `RadioGroup`, `ThemePicker`, `KeyCap`, `ChoiceDialog`, `ControllerDiagram`, `AppIconCache`, and `TitleBar`. |
| `src/UI/` | `Renderer2D`, the immediate-mode `UI` layout API, `Typography`, `AppIcon`, `Animation`, `TextEdit`, `Focus` (keyboard and controller navigation), and `Color`. |
| `src/Window.*` | Win32/WGL on Windows and GLFW/X11 elsewhere, behind one interface. On Windows 11 it asks the compositor (`DwmSetWindowAttribute`) for rounded window corners. |
| `src/AudioOutput.*` | waveOut on Windows, ALSA on Linux when available. |
| `src/AudioRateControl.*` | Dynamic rate control for audio output: the rate rule and a linear-interpolating stereo resampler. |
| `src/Config.*`, `src/Localization.*` | Configuration and translated strings. |
| `src/MemoryArena.*` | The project allocator used by every container and executable. |

## UI toolkit

`Renderer2D` queues indexed quads in batches. It flushes a batch when it reaches the batch or texture limit, when the caller explicitly marks a state boundary, and at frame end.

- **Shapes:** rounded rectangles, outlines, soft shadows, gradients, and lines are drawn as signed-distance fields in the fragment shader.
- **Text:** text comes from a bitmap glyph atlas generated from built-in 5x7 glyphs. It is sampled with nearest-neighbor filtering and drawn at whole-pixel positions so it stays sharp. Bold text draws each glyph a second time, shifted right by about 0.4 of a glyph pixel.
- **Opacity:** a global opacity setting lets pages and menus fade.

`UI` is an immediate-mode flex layout:

- **Layout:** pages open row and column containers, place widgets at the layout cursor, and get back interaction results.
- **Widgets:** buttons, radio buttons, dropdowns, images, text, scroll areas, and single-line text inputs.
- **Text input:** fields are backed by the UTF-8 aware `TextEdit` model. The caller owns focus and routes key and text events to the focused field.
- **Keyboard and controller focus:** `FocusNavigation` (in `UI/Focus.*`) moves a highlight through a page's controls. Input only records requests: a move up or down, an adjustment left or right, or activation. The page calls `BeginFocusFrame`, then `FocusControl` for each control in drawing order with the rect it occupies, and then `EndFocusFrame`. `FocusControl` rings the focused control in the accent and tells it whether it was activated or adjusted this frame. `StepChoice` applies those to a choice group, and `UI::RectSince` gives the rect of a group drawn as several widgets. `RevealFocus` scrolls a scroll area so the focused control stays in view. The first request only shows the highlight, so a press never acts on a control the user cannot see. The app hides the highlight when the pointer moves or clicks, and a page opened with keys or a controller starts with it showing on its first control.
- **Typography:** every piece of text uses one of six roles: `Heading1`, `Heading2`, `Title`, `Body`, `Label`, or `Caption`. Each role sets a size, weight, and opacity. `Typography` turns a role and the current UI scale into a whole-pixel glyph scale and measures, shortens, and draws text. `UI::Text` takes a role and sizes itself to its wrapped lines.
- **Dialogs:** `components::ChoiceDialog` draws a modal card of choices over a dimmed area, used by the pause menu and the save-state prompt. `LayoutChoiceDialog` gives its geometry. To keep the page beneath from reacting while a dialog is open, draw that page between `UI::CapturePointer` and `UI::ReleasePointer`, which hide the pointer from the widgets drawn in between.
- **Animation:** `AnimationStore` smooths per-widget values between frames, keyed by `UI::WidgetId`. Values not requested for a few frames are forgotten. All animation snaps to its target when animations are disabled.

Add new shared visuals as focused component modules so screens share sizing and theme behavior.

Every theme shares one layout, which comes from `defaultUITheme` rather than from the config file. `SetColorTheme` resets spacing, padding, margin, corner radius, outline width, and control height to those defaults and then applies the theme's colors, so switching themes never moves or resizes anything. Only the hover brightness step varies by theme, because dark surfaces need a stronger one to show. Each frame, `ThemeForDisplay` sizes the result for the display: lengths follow the framebuffer's pixel density (1 on Windows, 2 on a HiDPI GLFW display), and text also follows `UITheme::textScale`, the `font_scale` setting. The window's size plays no part, so text and controls keep their pixel size when the window is resized. Each page fills the window below the title bar, with no surrounding gap or card; buttons, fields, and cards use small corner radii (`radius` and `buttonRadius`, 8 at a scale of 1). Pages respond to the space they get instead: the library grid adds or removes columns, flex rows stretch their buttons, and the spotlight and controls panels appear when there is room. Boxes that hold text, such as page headers, game tiles, theme tiles, and the pause menu, size themselves from `Typography` so large text never overflows them, and `ThemeForDisplay` raises `controlHeight` just enough to fit a label.

Scroll areas reserve a gutter on the right: the scroll bar track, its inset from the edge, and `UITheme::scrollBarGap` of space between it and the content. `UI::ScrollBarGutter()` reports that width, for pages such as the library grid that size their content before opening the scroll area.

### App icon

`AppIcon` draws the handheld-console icon into RGBA pixels with 4 x 4 supersampling. `AppIconColorsFor` takes its colors from the theme: the body uses the text color, and the screen, hills, and buttons use the accent colors. Below 28 pixels the fine details (speaker grille, power light, sun, Start and Select) are left out. Because the renderer samples images without smoothing, `components::AppIconCache` makes a texture at each exact size drawn, for the title bar badge and the empty library, and rebuilds them when the theme's colors change. `EmulatorApp` also passes several sizes to `Window::SetIcon` on each theme change; Win32 builds alpha icons for `WM_SETICON`, and GLFW calls `glfwSetWindowIcon`. The `assets/app_icon.*` files hold the same design in fixed colors, for the executable file and the desktop launcher, which cannot change at runtime.

## Single instance

Only one copy of the app runs per user, so two copies never write the same saves, save states, settings, or thumbnail cache. Before loading the config, `RunEmulatorApp` constructs a `SingleInstance`:

- **Windows:** a session-local named mutex marks the running copy, which also records its process ID in a small named shared-memory block. A later copy finds that process's visible top-level window, restores it if minimized, brings it to the front, and exits.
- **Linux and other systems:** the running copy holds an `flock` on a lock file in `$XDG_RUNTIME_DIR` (or `/tmp`, named with the user ID) and writes its process ID there. A later copy exits after logging that the app is already running; it does not raise the existing window.

The system releases the lock when the running copy exits or crashes, so a stale lock never blocks the next start. If the later copy cannot find a window to show, for example while the first copy is still starting, it reports that the app is already running.

## Input and the playing screen

Each window backend turns native key codes into `KeyCode` values. On the playing screen, `Escape` toggles the pause menu, `F5` and `F8` save and load the game's checkpoint unless they are bound to a button, and other keys go through `KeyBindings`, which maps each key to at most one GBA button in KEYINPUT bit order. Settings rebinds a button by waiting for the next key press. If another button already uses that key, the two buttons swap keys. `Escape` cancels a rebind and cannot be bound.

In the library, <kbd>Enter</kbd> or a click on the selected tile launches the game. When it has a save state, the launch prompt opens first: the arrow keys and <kbd>Enter</kbd> choose, <kbd>Esc</kbd> cancels, and the library beneath ignores the pointer and scroll wheel until the prompt closes.

While paused, emulation stops and the frame deadline resets, so the game does not run to catch up when it resumes. The controls panel highlights each key cap while its button is held. The top bar shows the measured emulation rate over each second.

## Controllers

`GamepadInput` samples controllers once per frame, before the page is drawn, and reports the controller used most recently as a `GamepadState`: whether one is connected, its family (Xbox, PlayStation, or generic), its name, and a `GamepadReading` of held buttons, stick positions, and trigger positions. Buttons are named by position (`South` is Xbox A and PlayStation Cross), so one mapping fits every controller. The left stick and the analog triggers also count as digital buttons once pushed past halfway.

- **Windows:** XInput reads Xbox controllers, loaded at run time from `xinput1_4.dll` (or an older version). It calls the unnamed `XInputGetStateEx` export, ordinal 100, so the Xbox button is reported too, and probes empty slots only every two seconds because that query is slow. A message-only window registers for Raw Input from HID gamepads and joysticks, with `RIDEV_INPUTSINK` and `RIDEV_DEVNOTIFY`. It receives `WM_INPUT` reports while the app pumps its window messages. Devices whose path contains `IG_` are XInput controllers and are skipped. Sony's vendor and product IDs pick out the DualShock 4 and DualSense, whose USB and Bluetooth reports are parsed directly. Any other gamepad is read through `HidP_GetUsages` and `HidP_GetUsageValue`, with numbered buttons in a common order, a hat switch, and X/Y (left stick) and Rx/Ry or Z/Rz (right stick) axes.
- **Linux and other systems:** GLFW reads controllers. Controllers in GLFW's built-in SDL mapping database come through `glfwGetGamepadState`; any other joystick uses its raw buttons, first hat, and first four axes. The controller's family comes from the USB vendor ID in its GUID, or from its name.

While the window is not focused, the state reports no buttons held. On the playing screen, `GamepadBindings` turns held controller buttons into KEYINPUT bits, which are combined with the keyboard's. The Guide button, or Back and Start together, toggles the pause menu, and a button still held from choosing a menu item or launching a game is ignored until it is released. Elsewhere, controller presses become the keys with the same meaning: the D-pad or left stick sends the arrow keys (repeating while held), `South` sends Enter, and `East` sends Escape. On the Settings and controller pages, those keys drive the pages' `FocusNavigation`, so every control can be reached. In the library, `East` never sends Escape when there is nothing to cancel, so a controller cannot close the app. There, `North` opens Settings, `West` rescans, and the shoulder buttons step through the sort orders. While a keyboard key is being rebound on the Settings page, `East` or the Guide button cancels. When a controller is connected, the library and Settings footers name its buttons in its own labels. The controller page (`pages::DrawControllerPage`) is navigated like Settings: it shows the connected controller, the button mapping, and controller options, and a single `East` press goes back. Its mapping caps never light for held buttons, since presses there are navigation; only the row being rebound lights. Rebinding a mapping row binds a controller button only once it has been held for a second (`ButtonHold` in `Gamepad.*`, which counts a hold only from a fresh press and acts once per press), so presses made while moving through the page never bind by accident. The row names the held button and a bar along it fills toward binding. Releasing early starts over; a tap of `East`, the Guide button, or Escape cancels, while holding `East` binds it. The controller test page (`pages::DrawControllerTestPage`), opened from the controller page, draws `components::ControllerDiagram`, a vector picture of an Xbox or PlayStation controller in the theme's colors. Held buttons fill with the accent and the sticks lean with their position. Below it, a tile for each GBA button fills while the controller presses it and names the controller button bound to it. Every press on the test page is a button test, so it sends no navigation keys, and `East` leaves only when held for a second, while a card at the bottom of the page fills a bar toward leaving. Escape still leaves at once. The highlight hides only when the pointer moves or clicks inside the focused window, so a mouse moving elsewhere does not interrupt controller navigation.

## Game library

`ScanRomDirectory` reads each ROM's header (title, game code, maker code, revision, and checksum), its size and modification time, and whether a save exists. `MakeDisplayName` builds the name shown in the library: it removes bracketed tags from the file name, turns underscores into spaces, and falls back to the file stem.

`ThumbnailLoader` captures preview images on one to three worker threads, starting with the games currently on screen. For each ROM, a worker:

1. runs it headlessly for 900 frames with `SaveMode::Discard`, so no save file is created;
2. taps Start and A from frame 240 to get past the title screens;
3. scores sampled frames by color variety and contrast, penalizing frames that are mostly one color;
4. writes the best frame to the cache with a write-then-rename, so a cache file is never left half-written.

The app pauses the workers while a game is playing and uploads finished images as textures on the main thread.

## Emulator core

The in-progress native core implements:

- **CPU:** ARM and Thumb instruction subsets, with every ARM7TDMI processor mode and register bank.
- **Memory and input:** the common GBA memory regions and keypad input.
- **Video:** bitmap modes 3–5, mode 0 text backgrounds, mode 1/2 affine backgrounds, and objects.
- **BIOS:** the commonly used BIOS calls, emulated without a BIOS file.
- **DMA:** immediate, HBlank, VBlank, and Direct Sound transfers.
- **Sound and saves:** the sound unit, plus cartridge SRAM, Flash, and EEPROM saves.

### CPU details

The CPU follows ARM7TDMI behavior that games and conformance tests depend on:

- **Program counter reads:** an instruction normally reads PC as its own address + 8 in ARM state; a data-processing instruction that shifts by a register reads it as + 12.
- **Status restores:** `TST`, `TEQ`, `CMP`, and `CMN` with `PC` as the destination copy `SPSR` into `CPSR`, as the BIOS's exception returns expect.
- **Misaligned accesses:** word stores ignore address bits 0 and 1. Misaligned word loads rotate the loaded word, and a misaligned `LDRH` rotates the halfword right by eight bits.
- **Write-back:** a load whose base register is also its destination keeps the loaded value. `STM` with write-back stores the updated base when the base is in the list but not first.
- **Empty register lists:** `LDM` and `STM` with no registers transfer only `PC` and move the base by 0x40.

### Timing and video

- **Cycle costs:** execution is cycle-counted. Each instruction costs its opcode fetch, data accesses, and internal cycles, using the GBA memory wait states (including the cartridge `WAITCNT` setting).
- **DMA:** DMA stalls the CPU.
- **Scanlines:** a frame ends when the display enters VBlank. Each scanline is drawn at its HBlank, so register, palette, and OAM changes made by HBlank interrupts or DMA affect later lines.
- **Layers:** each scanline draws every enabled background into its own line, and the objects into one more, then picks each pixel's two front-most layers. Objects sit in front of backgrounds of the same priority.
- **Windows:** WIN0, WIN1, and the object window (shaped by object-window sprites, which are not drawn) choose which layers each pixel shows and whether color effects apply there, with WINOUT for the rest. WIN0 takes precedence over WIN1, then the object window. A window whose start is past its end wraps around the screen edge.
- **Color effects:** `BLDCNT` alpha blending mixes a first-target layer with a second-target layer beneath it using `BLDALPHA`, and brightness increase and decrease use `BLDY`. Semi-transparent objects blend with any second target, whatever effect is selected. Games use these for lights, shadows, fades, and translucent overlays, which would otherwise draw as solid shapes.
- **Mosaic:** backgrounds and objects with mosaic enabled repeat the top-left pixel of each `MOSAIC` block.
- **Pacing:** the app paces emulated frames against a 59.73 Hz deadline, independent of the display refresh rate.
- **Audio output:** the sound card's clock never matches the frame timer exactly, and frames arrive unevenly, so `AudioOutput` keeps about 70 ms queued with dynamic rate control. Before queuing a frame's samples, it measures the queue (the waveOut play position, or `snd_pcm_delay` on ALSA). `AudioRateFor` turns the shortfall or excess into a playback rate at most 0.5% from normal, too little to hear, and `AudioResampler` resamples the frame to that rate, joining chunks without clicks. When playback starts or resumes after a pause, Windows output first queues the target length of silence. After an underrun it queues only about one frame of silence, because an underrun usually means the emulator is running behind, and a long fill would turn each one into a long gap. A frame is dropped only when the queue is far over its target, for example after a stall.

### Interrupts and BIOS

- **Startup state:** no BIOS file is run, so the core starts the cartridge with the registers the BIOS boot leaves behind: System mode with the BIOS stack pointers, `SOUNDBIAS` at `0x200`, and `RCNT` at `0x8000`. Some games read `RCNT` to tell a normal start from a link-cable start.
- **IRQ handling:** hardware interrupts are taken as real IRQ exceptions. No BIOS file is needed: a small built-in BIOS routine saves registers, calls the game's handler at `0x03007FFC`, and returns with `SUBS PC, LR, #4`.
- **Halt and IntrWait:** both stop the CPU until an interrupt. IntrWait finishes only after the game's handler sets the requested bit in `0x03007FF8`, as on hardware.
- **BIOS calls:** these are emulated in C++ with estimated cycle costs. The supported calls are RegisterRamReset, Halt, IntrWait, VBlankIntrWait, Div, DivArm, Sqrt, CpuSet, CpuFastSet, BgAffineSet, ObjAffineSet, BitUnPack, LZ77UnComp, HuffUnComp, and RLUnComp (each decompressor in its WRAM and VRAM forms where the BIOS has both). BgAffineSet and ObjAffineSet use a 256-step sine table in 1.14 fixed point, as the BIOS does. HuffUnComp accepts 4- and 8-bit data and stops at a bounded input length, so a broken tree cannot hang the emulator. Other calls return without effect; the first one a game makes is logged as a warning and reported in the core's diagnostics.
- **Long BIOS calls:** the real BIOS runs its functions with the caller's IRQ-disable bit, so interrupts still fire during a long copy or decompression. A call whose estimated cost is over 512 cycles does its work at once, then spends its time waiting at the return address in steps that end at each timer, HBlank, or line event. Interrupts are taken during the wait, and the wait resumes when the handler returns. Games such as Medal of Honor copy a whole frame with CpuFastSet. Charging that as one step held VBlank and sound interrupts back for up to a frame, and the sound stuttered.

### Sound

The sound unit follows GBATEK:

- **Channels:** the two square channels (with sweep on channel 1), the banked wave channel, and the noise channel's shift register all run with length counters and envelopes from a 512 Hz frame sequencer.
- **Direct Sound:** each FIFO plays one byte per overflow of its selected timer and requests sound DMA when half empty.
- **Mixing:** the mix uses `SOUNDCNT_L`/`SOUNDCNT_H` volumes and `SOUNDBIAS`, producing 44.1 kHz stereo in step with emulated time.
- **Timing:** timers and sound advance together in pieces of at most 128 cycles, so a long DMA stall or BIOS wait still plays each Direct Sound sample at its own time.

### Saves

- **Detection and loading:** the emulator recognizes ROM save markers for SRAM, 64/128 KiB Flash, and EEPROM. Existing save files load at launch.
- **When saves are written:** changed data is written once the game has stopped changing it for half a second, or after at most five seconds of continuous changes. It is also written when the emulator closes or returns to the library.
- **Safe writes:** each write goes to a temporary file that then replaces the save.
- **Bus details:** SRAM and Flash sit on an 8-bit bus, so 16- and 32-bit reads repeat the addressed byte. Cartridges larger than 16 MiB expose EEPROM only at `0x0DFFFF00` and above.
- **EEPROM requests:** the chip's size (512 bytes or 8 KiB) comes from the length of the game's DMA requests, and requests of other lengths leave it unchanged. The final stop bit's value is ignored, as on hardware: Nintendo's EEPROM library often leaves it set, and rejecting those requests made games fail their write checks and mark save slots as corrupt.

### Save states

- **Contents:** `SaveState` captures everything that changes while a game runs: CPU registers and banks, memory, video, timers, DMA, sound, the current picture, and the cartridge save chip with its command state. The ROM, BIOS, and save path come from `Load` and are left out. `VisitState` lists the fields once, and saving and loading both walk that list, so the two cannot drift apart.
- **Format:** a magic text and format version, the ROM's size and FNV-1a hash, the fields in little-endian order, and a hash of everything before it. Bump the version whenever the field list changes, and add new fields at the end, visited only for the new version, so older checkpoints still load. Version 2 added the long-BIOS-call wait; version 1 states load with no wait pending.
- **Loading:** `LoadState` refuses damaged states and states from another ROM or version. It snapshots the machine first and restores it if the new state does not fit, for example a buffer of the wrong size. Restored save memory is marked dirty, so the `.sav` file follows the checkpoint.
- **Files:** state files are written to a temporary file and swapped in, like cartridge saves. The app keeps one per game, at `RomStatePath()`: a `states` folder inside the save folder, with the ROM's name and a `.state` extension.
- **Launching:** when the chosen game has a state file, the library asks whether to continue from it, start the game from scratch (a normal boot, with the cartridge save), or cancel. Starting from scratch keeps the state file, so <kbd>F8</kbd> can still load it.

### Known gaps

- the cartridge prefetch buffer, which is modeled as one cycle per sequential halfword
- some BIOS calls: SoftReset, Stop, ArcTan and ArcTan2, GetBiosChecksum, the Diff unfilters, MultiBoot, and the BIOS sound driver
- the BIOS's open-bus value after a BIOS call
- affine bitmap modes
- sound edge cases, such as CPU access to the wave channel's sample memory in 64-digit wave mode

Many commercial ROMs will therefore not run correctly. The CPU and graphics work follows the [GBA-only GBATEK reference](https://rust-console.github.io/gbatek-gbaonly/).
