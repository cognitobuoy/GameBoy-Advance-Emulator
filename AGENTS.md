# Repository Guidelines

## Project Structure

This is a desktop OpenGL Game Boy Advance library and early native emulator. It scans the configured ROM directory for `.gba` and `.agb` files, reads internal titles from ROM headers, and executes ROMs with the ARM/Thumb CPU, memory map, keypad input, and initial video support in `src/EmulatorCore.*`. `src/EmulatorApp.*` owns the main loop, input, ROM library, and page routing. `src/Main.cpp` handles app startup and configuration, and `src/PlatformEntry.cpp` provides the platform entry point. `src/pages/` contains the library and settings screens. `src/RomLibrary.*` scans ROMs, parses headers, builds display names, and filters/sorts the library; `src/RomThumbnails.*` captures preview frames by running each ROM headlessly on background workers (with `SaveMode::Discard`) and caches them as PPM files. `src/KeyCode.*` defines platform-neutral keys and their config names, and `src/KeyBindings.*` maps them to GBA buttons. `src/Components/` contains focused reusable widget modules; `src/UI/` contains the layout API (including radio buttons and text inputs), the renderer, `Typography.*` (the Heading1, Heading2, Title, Body, Label, and Caption text roles, each with a size, weight, and opacity), `Animation.*` (easing helpers and the per-widget `AnimationStore`), and `TextEdit.*` (the UTF-8 text-field model). Draw all application text through a `TextRole` (`UI::Text`, `UI::Type()`, or `Typography`) rather than raw glyph scales. `Renderer2D` queues indexed quads and flushes on batch/texture capacity, explicit state boundaries, or frame end; rounded rectangles and lines use fragment-shader signed-distance fields, and text uses a generated bitmap glyph atlas. Flush queued geometry before changing graphics state that affects drawing, such as the scissor test. `src/Window.*` implements Win32/WGL on Windows and GLFW/X11 on Linux; the main app draws themed client-side title bars on those platforms, and Windows 11 rounds the window corners through DWM. Pages fill the window below the title bar with no surrounding gap or card. `src/AudioOutput.*` plays emulator audio (waveOut on Windows, ALSA on Linux when available); the app paces emulated frames against a 59.73 Hz deadline, independent of the display refresh rate, and submits each frame's samples, `src/MemoryArena.*` provides project allocation, `src/Config.*` provides configuration, `src/Localization.*` provides translations, `src/Environment.hpp` provides platform environment access, and `src/Logger.*` provides logging. `src/SingleInstance.*` keeps a second copy of the app from running: `RunEmulatorApp` takes a per-user lock (a named mutex on Windows, `flock` elsewhere) before loading the config, and a later launch brings the running window forward on Windows and exits.

`examples/` contains focused UI, renderer, and emulator tools. The `UIDemo` executable demonstrates every layout, input, and component feature; the `Renderer2DDemo` executable depends only on `Renderer2D` and exercises its drawing API. `EmulatorRomDemo` runs a ROM for a number of frames (or traces to a PC) and writes a PPM, and `EmulatorRomTester` boots every ROM in a folder, presses each button, and writes CSV diagnostics and PPM captures. `assets/` contains the static application icons (`app_icon.ico` embedded in Windows executables, `app_icon.ppm` for GLFW windows before the first frame and for `Renderer2DDemo`, and `app_icon.png` for Linux desktop integration). While the app runs, `src/UI/AppIcon.*` draws the same handheld design in the current theme's colors. `components::AppIconCache` keeps one texture per pixel size for the title bar and empty library, and `Window::SetIcon` replaces the taskbar icon whenever the theme changes. When you change the design, regenerate the static icon files so they match; `config/` contains theme presets, `locales/` contains application and UI-demo catalogs, and `docs/` contains the build, configuration, and architecture guides plus README screenshots (see Documentation below). CMake fetches graphics dependencies only when needed and configures each icon integration only when its matching asset exists. `test/` contains the end-to-end UI component tests (`UIEndToEndTests.cpp`, which need an OpenGL 4.6 window) and Catch2 tests for UI configuration, path resolution, bundled themes, synthetic ARM/Thumb ROM execution, three bundled conformance ROMs (`EmulatorRomIntegrationTests.cpp`, with the ROMs and their MPL 2.0 notice in `test/roms/`), the ROM library and thumbnails (`RomLibraryTests.cpp`), the memory arena (`MemoryArenaTests.cpp`), the single-instance lock (`SingleInstanceTests.cpp`), and animation, text-edit, typography, display-theme sizing, key-binding, and app icon state (`UIStateTests.cpp`). CMake configuration is in `CMakeLists.txt` and `CMakePresets.json`, and `cmake/ProjectOptions.cmake` sets per-compiler warning, hardening, sanitizer, link-time optimization, and linker options (MSVC-style for cl.exe and clang-cl, GNU-style otherwise; see `docs/BUILDING.md`); generated files belong under `build/`. Scroll areas leave `UITheme::scrollBarGap` between their content and the scroll bar; pages that size content before opening a scroll area should use `UI::ScrollBarGutter()`. `.vscode/settings.json` selects the VS Code CMake preset and compile database and `.clangd` configures clangd.

## Memory Management

`src/MemoryArena.cpp` reserves a 1 GiB virtual address range and commits pages as allocations reach them (`VirtualAlloc` on Windows; `mmap`/`mprotect` on Linux). Its free list is kept in address order, so each allocation takes the lowest free block that fits; this keeps live blocks packed toward the start of the arena. Do not switch it back to a most-recently-freed (LIFO) order: that let per-frame temporaries push live blocks steadily upward, and committed memory grew for as long as the app ran. The arena splits blocks, merges adjacent freed blocks, and returns unused trailing pages to the OS once more than 256 KiB of free tail has built up, so it does not commit and release pages every frame. `memory::GetUsage()` reports reserved, committed, active, peak, and allocation counts. The app logs these counters every ten seconds in development builds. Compare active bytes with committed bytes to tell live allocations apart from reusable arena capacity: rising active bytes mean a leak, while flat active bytes with rising committed bytes mean fragmentation. `test/MemoryArenaTests.cpp` covers reuse, merging, page release, and alignment, and the end-to-end UI tests check that drawing the same screen for 3,000 frames does not grow memory.

Use `memory::String`, `memory::WString`, `memory::Vector<T>`, and `memory::UnorderedMap<K, V>` for project-owned dynamic strings and containers. Use `memory::MakeUnique<T>()` and `memory::UniquePtr<T>` for owned objects. Do not introduce direct `new` expressions or `malloc` calls. The non-sanitized executables also replace global C++ allocation functions so standard-library allocations use the arena. AddressSanitizer supplies conflicting global allocation functions, so sanitizer builds leave those replacements disabled; project containers still use the explicit arena allocator aliases there. Add `src/MemoryArena.cpp` to every executable target, including demos and tests, when adding targets.

## Build and Development

Requirements are CMake 3.24+, a C compiler, a C++20 compiler, OpenGL development libraries, and an OpenGL 4.6 core-capable graphics driver. Linux builds also require X11 development headers and libraries for native window controls. The Clang presets use Ninja. On non-Windows systems, CMake uses installed GLFW 3.4 or fetches it from GitHub if missing. Windows uses native Win32/WGL and does not discover, fetch, or link GLFW.

- `cmake --preset dev-clang` configures a Clang development build without sanitizers or tests.
- `cmake --build --preset dev-clang` builds the application and both demos.
- `cmake --preset dev-clang-sanitizers` configures a Debug build with AddressSanitizer, UndefinedBehaviorSanitizer, and tests enabled.
- `cmake --build --preset dev-clang-sanitizers` builds that configuration.
- `ctest --preset dev-clang-sanitizers` runs its CTest suite.
- `cmake --preset windows-msvc` configures the Windows MSVC build using Visual Studio 2026.
- `cmake --build --preset windows-msvc` builds the application, demos, and tests.
- `ctest --preset windows-msvc` runs the Windows test suite.
- `cmake --preset windows-msvc-release` configures an optimized Windows Release build with tests enabled, examples disabled, and development diagnostics/sanitizers disabled.
- `cmake --build --preset windows-msvc-release` builds the release application and tests.
- `ctest --preset windows-msvc-release` runs the release test suite.

Install Visual Studio 2026 with the **Desktop development with C++** workload and a Windows SDK for the `windows-msvc` and `windows-msvc-release` presets. MSVC presets disable sanitizers; the Clang sanitizer preset uses Clang's Windows sanitizer runtime.

Run `build/dev-clang/bin/GameBoyAdvanceEmulator` from a graphical session on non-Windows, or `build\\windows-msvc\\bin\\Debug\\GameBoyAdvanceEmulator.exe` for Windows Debug and `build\\windows-msvc-release\\bin\\Release\\GameBoyAdvanceEmulator.exe` for Windows Release. The `UIDemo`, `Renderer2DDemo`, `EmulatorRomDemo`, and `EmulatorRomTester` targets are controlled by `GBA_EMULATOR_BUILD_EXAMPLES` (on by default and off in the Release preset). The test targets are `ProjectTests` and `UIEndToEndTests`, producing `project-tests` and `ui-e2e-tests` when testing is enabled. Only one copy of the app runs per user, and Debug and Release builds count as one app: launching another copy brings the running window forward and exits, so close the app before starting a different build or rebuilding it. Use `--config config/matrix.conf` with the app or UI demo to try a bundled theme and `--locale es` to select Spanish. The renderer demo is intentionally isolated from UI configuration and localization. The Settings page changes themes and locale while running and saves them to the user config. On Linux, `glxgears -info` can report the active GL renderer and version.

The app loads general settings from `--config path/to/config.conf` or `--config=path`. Otherwise, it reads or creates `config.conf` under `$XDG_CONFIG_HOME/GameBoy Advance Emulator/`, `$HOME/.config/GameBoy Advance Emulator/`, or `%APPDATA%\\GameBoy Advance Emulator\\`, as appropriate. Settings-page theme, text size, animation, and locale changes are saved immediately. `color_theme` selects the Light, Catppuccin Mocha, Matrix, Nightly, or Xbox palette, `animations = on|off` toggles UI transitions, and `font_scale` (0.75 to 2) sets the text size. Layout (spacing, radius, outlines) is shared by every theme and sized for the display's pixel density through `ThemeForDisplay`, never from the window size: resizing reflows pages instead of scaling them, so size text boxes from `Typography` and let rows stretch rather than multiplying by a window-based scale. Older layout keys are accepted and ignored. `key_a`, `key_b`, `key_l`, `key_r`, `key_start`, `key_select`, `key_up`, `key_down`, `key_left`, and `key_right` take key names such as `Z` or `Enter` (see `src/KeyCode.cpp`), and the Settings page rebinds them. Individual surface colors such as canvas and panel are derived from the selected palette. Themes change colors only: every theme uses the layout in `defaultUITheme` (spacing, padding, margin, radius, outline width, control height), and only the hover brightness step varies, so do not give a theme its own sizes. Set `rom_directory` to the folder containing `.gba` or `.agb` files (defaults to `roms` relative to the working directory), and `save_data_directory` to the folder for `.sav` cartridge saves. Press **R** in the library to rescan after adding games and **/** or **Tab** to search. Preview images are cached in a `thumbnails` folder beside the default save directory. Select a card or press **Enter** to play; by default arrows control the D-pad, **Z/X** control A/B, **A/S** control L/R, **Enter** is Start, and **Backspace** is Select. **Escape** opens the pause menu (resume, save state, load state, restart, quit to library) and cannot be bound. **F5** saves and **F8** loads the game's save-state checkpoint (in a `states` folder inside the save directory) unless those keys are bound to a button. Launching a game that has a save state asks whether to continue from it or start from scratch (`components::ChoiceDialog`, also used by the pause menu; pages drawn beneath a dialog sit between `UI::CapturePointer` and `UI::ReleasePointer`). See `docs/CONFIGURATION.md` and `config/config.conf.example` for supported keys and formats. The native emulator core is incomplete; see `docs/ARCHITECTURE.md` for its current limitations.

Set `-DGBA_EMULATOR_VERSION=1.2.3` during configuration to embed a numeric version in the application and show it on the Settings page.

## Documentation

Keep each document focused on one audience:

| File | Contents |
| --- | --- |
| `README.md` | The product page: what the app is, features, screenshots, getting started, controls, a short compatibility summary, and links to the other documents. No build commands, config keys, test details, or source layout. |
| `docs/BUILDING.md` | Requirements, presets, build options, icons and installation, testing, the demos (with their screenshots), ROM tools, CI, editor setup, and logging. |
| `docs/CONFIGURATION.md` | Config file locations and format, every config key, bundled theme files, save, save-state, and thumbnail folders, and localization. |
| `docs/ARCHITECTURE.md` | Source layout, the UI toolkit, game library internals, and emulator core behavior and known gaps. |
| `AGENTS.md` | Contributor and agent instructions. |

When a change affects documentation:

- **User-visible features:** update the README feature list or tour. Refresh every screenshot whose screen changed, following the procedure below.
- **Config keys:** update the table in `docs/CONFIGURATION.md` and `config/config.conf.example` together.
- **Builds, presets, tests, or tools:** update `docs/BUILDING.md`.
- **Modules, threads, or emulator behavior:** update `docs/ARCHITECTURE.md`. Change the README compatibility summary only when what users can run changes.
- **Moving or renaming a document:** fix every link to it and the navigation line at the top of each `docs/` page.
- **Keeping AGENTS.md in step:** update the matching summary in this file. Keep the full detail in `docs/`.
- **Privacy:** never put personal paths, user names, or machine-specific folders in documents or screenshots. Use neutral examples such as `D:\Games\GBA`.

## Refreshing screenshots on Windows 11

Build the release app and the debug demos from the repository root:

```powershell
cmake --build --preset windows-msvc-release
cmake --build --preset windows-msvc
```

Make a scratch copy of each bundled theme config outside the repository, with `rom_directory` set to a folder of games for the library shots. Passing `--config` keeps the user's saved settings untouched. Make one more copy with the Xbox theme and neutral folder paths, such as `D:\Games\GBA` and `D:\Games\GBA\Saves`, for the Settings shot; the Settings page displays both paths.

Before capturing:

- Only one copy of the app runs at a time, so close each copy before launching the next config, and close any copy you already had open.
- Use a game without a save state for `gameplay.png`, or choose **Continue from saved state** when the launch prompt appears.
- Launch the app once and wait until every tile shows its preview, so no screenshot shows loading placeholders.
- Size each window to 1600 x 1000 at the same display scaling.
- Move the pointer outside the window.
- Capture the whole window, including the app's themed title bar, which it draws itself.

Use **Win+Shift+S** (Snipping Tool) or `PrintWindow` from a script, and save to `docs\screenshots\` with the file names below so existing links keep working:

| File | Screen and state |
| --- | --- |
| `xbox.png` | Xbox library, with a game selected so the spotlight shows a preview (README hero image). |
| `catppuccin-mocha.png` | Catppuccin Mocha library after pressing **/** and typing a search that matches a few games. |
| `gameplay.png` | Nightly Dark, a game running a few seconds after pressing **Enter**. |
| `settings.png` | Xbox Settings page, opened with **S**, using the neutral-path config. |
| `material.png` | Light library. |
| `matrix.png` | Matrix library. |
| `nightly.png` | Nightly Dark library. |
| `ui-demo.png` | `UIDemo.exe --config .\config\xbox.conf`. |
| `renderer2d-demo.png` | `Renderer2DDemo.exe`. |
| `save-state-demo.webp` | Animated demo in the Xbox theme: launch a game from the library, play, press **F5**, keep playing, press **F8**, quit to the library from the pause menu, launch the game again, and continue from the saved state. |

Review each saved PNG at its native size to confirm it shows the intended screen, theme, and full window before finishing.

To record `save-state-demo.webp`, use a scratch config whose `save_data_directory` is an empty folder, so the game starts without a save state. Capture the window about ten times a second with `PrintWindow`, scaled to 800 x 500, while sending keys with `PostMessage` to the app's window only, so no key reaches another program. Cut the intro logos and idle stretches, add a one-line caption under each step, and save an animated WebP (about 4 MB; the same clip as a GIF is over 14 MB). Check sample frames before finishing.

## Coding Style

Use C++20 and follow the repository `.clang-format` file. Put project declarations in the `gba` root namespace, using focused namespaces such as `gba::components`, `gba::pages`, and `gba::detail` where appropriate. Keep application entry points and platform-required names in the global namespace.

Name source and header files, types, methods, and free functions in PascalCase (for example, `Renderer2D.hpp`, `EmulatorApp`, and `DrawLibraryPage`). Preserve the `UI` acronym in identifiers and filenames (for example, `UI.hpp` and `UITheme`). Use lowerCamelCase for variables and parameters (for example, `scrollOffset`, `ui`, and `uiTheme`); private fields may retain the trailing underscore convention (for example, `baseTheme_`).

Prefix project-owned preprocessor macros and compile definitions with `GBA_` (for example, `GBA_LOG_INFO`, `GBA_APP_ENTRY_POINT`, and `GBA_SOURCE_DIR`); do not introduce new `TOY_` names. Use four-space indentation and Allman braces, with opening braces on a new line. Always use braces for control statements, including single-line bodies. Keep compiler warnings enabled: the CMake project treats warnings as errors. Preserve required language and platform entry-point names such as `main`, `wWinMain`, and third-party API names.

CI runs `clang-tidy --checks=clang-analyzer-* --warnings-as-errors=*` over `src`, `examples`, and `test`; keep it clean. Its `optin.core.EnumCastOutOfRange` check misreports flag enums inside libraries, so read file sizes and times with `stat` (as `RomLibrary.cpp` does) rather than `std::filesystem` size and time queries, and write `CHECK(!value)` rather than Catch2's `CHECK_FALSE`.

Mark every value-returning function and method declaration `[[nodiscard]]`, including private helpers and utility functions. If a return value is intentionally unused, bind it to a clearly named local marked `[[maybe_unused]]`; do not suppress the warning at the call site with a cast or compiler pragma. Make read-only instance methods `const`, and keep methods non-const only when they change observable object state. Prefer aggregate initialization over constructors that only copy arguments into fields. Delete default construction for types that require dependencies or invariants, and explicitly delete copying for types that own non-copyable resources or maintain identity. Keep constructors when they establish required invariants, acquire platform resources, or satisfy standard-library requirements such as allocator construction.

## Testing

Tests use Catch2 and CTest and are defined under `test/`. The `ProjectTests` CMake target produces the `project-tests` executable. Emulator tests live in `EmulatorCoreTests.cpp` and execute synthetic ARM/Thumb ROMs against the implemented CPU (including processor-mode banks, IRQ exceptions, and ARM edge cases such as register-shift PC reads, `CMP` to `PC`, misaligned accesses, base write-back, and empty `LDM`/`STM` lists), wait-state timing, memory, DMA, BIOS calls (including the affine setup calls and Huffman decompression), the startup register state, keypad, sound unit (registers, envelopes, length, sweep, wave, noise, Direct Sound FIFOs, sample rate), save media (SRAM bus width, 128 KiB Flash, large-cartridge EEPROM, 8 KiB EEPROM requests with set stop bits, debounced atomic writes), save states (deterministic replay from a checkpoint, rejecting damaged or foreign states), scanline, text-background (including palette banks), bitmap, and basic object paths, asserting framebuffer outcomes. `EmulatorRomIntegrationTests.cpp` boots the three conformance ROMs in `test/roms/` and checks their screens. Lines are drawn during their own scanline, so tests that write video state after line 0 run two frames before checking pixels. They exercise the implemented instruction subset and do not claim complete ARM7TDMI/GBA instruction coverage. The `dev-clang` preset has `BUILD_TESTING` disabled; use `dev-clang-sanitizers` for the sanitizer-enabled suite or `windows-msvc` for the MSVC suite. Run `ctest --preset dev-clang-sanitizers` or `ctest --preset windows-msvc` after building. `project-tests` does not create an OpenGL context. `UIEndToEndTests.cpp` builds the separate `UIEndToEndTests` target (`ui-e2e-tests`, CTest label `ui-e2e`). It opens a real OpenGL 4.6 window, renders into an offscreen framebuffer, and drives every UI component with a simulated pointer. It checks both the values each widget returns and the pixels it draws. Without a capable driver it exits with Catch2's all-skipped code 4, which CTest records as skipped. When you add or change a widget, add a case there. Also use `UIDemo` for interactive checks and `Renderer2DDemo` for renderer-only checks. Add or update focused tests for behavior changes and run the matching CTest preset.

## Commits and Pull Requests

Commits use a `type(scope): subject` subject line, such as `feat(emulator): Save emulator state and resume game from previous state`, `fix(emulator): ...`, or `chore(build): ...`. Keep the subject short and imperative. Pull requests should explain the user-visible change, note the build/test commands run, and link any related issue. Include a screenshot when changing rendered output.
