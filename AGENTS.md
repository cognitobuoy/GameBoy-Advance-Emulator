# Repository Guidelines

## Project Structure

This is a desktop OpenGL Game Boy Advance library and early native emulator. It scans the configured ROM directory for `.gba` and `.agb` files, reads internal titles from ROM headers, and executes ROMs with the ARM/Thumb CPU, memory map, keypad input, and initial video support in `src/EmulatorCore.*`. `src/EmulatorApp.*` owns the main loop, input, ROM library, and page routing. `src/Main.cpp` handles app startup and configuration, and `src/PlatformEntry.cpp` provides the platform entry point. `src/pages/` contains the library and settings screens. `src/RomLibrary.*` scans ROMs, parses headers, builds display names, and filters/sorts the library; `src/RomThumbnails.*` captures preview frames by running each ROM headlessly on background workers (with `SaveMode::Discard`) and caches them as PPM files. `src/Components/` contains focused reusable widget modules; `src/UI/` contains the layout API (including radio buttons and text inputs), the renderer, `Animation.*` (easing helpers and the per-widget `AnimationStore`), and `TextEdit.*` (the UTF-8 text-field model). `Renderer2D` queues indexed quads and flushes on batch/texture capacity, explicit state boundaries, or frame end; rounded rectangles and lines use fragment-shader signed-distance fields, and text uses a generated bitmap glyph atlas. Flush queued geometry before changing graphics state that affects drawing, such as the scissor test. `src/Window.*` implements Win32/WGL on Windows and GLFW/X11 on Linux; the main app draws themed client-side title bars on those platforms. `src/AudioOutput.*` plays emulator audio (waveOut on Windows, ALSA on Linux when available); the app paces emulated frames against a 59.73 Hz deadline, independent of the display refresh rate, and submits each frame's samples, `src/MemoryArena.*` provides project allocation, `src/Config.*` provides configuration, `src/Localization.*` provides translations, `src/Environment.hpp` provides platform environment access, and `src/Logger.*` provides logging.

`examples/` contains focused UI, renderer, and emulator tools. The `UIDemo` executable demonstrates every layout, input, and component feature; the `Renderer2DDemo` executable depends only on `Renderer2D` and exercises its drawing API. `EmulatorRomDemo` runs a ROM for a number of frames (or traces to a PC) and writes a PPM, and `EmulatorRomTester` boots every ROM in a folder, presses each button, and writes CSV diagnostics and PPM captures. `assets/` contains runtime art and optional application icons (`app_icon.ico` for Windows, `app_icon.ppm` for GLFW window icons, and `app_icon.png` for Linux desktop integration); `config/` contains theme presets, and `locales/` contains application and UI-demo catalogs. CMake fetches graphics dependencies only when needed and configures each icon integration only when its matching asset exists. `test/` contains Catch2 tests for UI configuration, path resolution, bundled themes, synthetic ARM/Thumb ROM execution, the ROM library and thumbnails (`RomLibraryTests.cpp`), and animation and text-edit state (`UIStateTests.cpp`). CMake configuration is in `CMakeLists.txt` and `CMakePresets.json`; generated files belong under `build/`. `.vscode/settings.json` selects the VS Code CMake preset and compile database and `.clangd` configures clangd.

## Memory Management

`src/MemoryArena.cpp` reserves a 1 GiB virtual address range and commits pages as allocations reach them (`VirtualAlloc` on Windows; `mmap`/`mprotect` on Linux). Its free list splits blocks, coalesces adjacent freed blocks, and returns unused trailing pages to the OS. `memory::GetUsage()` reports reserved, committed, active, peak, and allocation counts. The app logs these counters every ten seconds in development builds; compare active bytes with committed bytes to distinguish live allocations from reusable arena capacity.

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

Run `build/dev-clang/bin/GameBoyAdvanceEmulator` from a graphical session on non-Windows, or `build\\windows-msvc\\bin\\Debug\\GameBoyAdvanceEmulator.exe` for Windows Debug and `build\\windows-msvc-release\\bin\\Release\\GameBoyAdvanceEmulator.exe` for Windows Release. The `UIDemo` and `Renderer2DDemo` targets are controlled by `GBA_EMULATOR_BUILD_EXAMPLES` (on by default and off in the Release preset). The test target is `ProjectTests`, producing `project-tests` when testing is enabled. Use `--config config/matrix.conf` with the app or UI demo to try a bundled theme and `--locale es` to select Spanish. The renderer demo is intentionally isolated from UI configuration and localization. The Settings page changes themes and locale while running and saves them to the user config. On Linux, `glxgears -info` can report the active GL renderer and version.

The app loads general settings from `--config path/to/config.conf` or `--config=path`. Otherwise, it reads or creates `config.conf` under `$XDG_CONFIG_HOME/GameBoy Advance Emulator/`, `$HOME/.config/GameBoy Advance Emulator/`, or `%APPDATA%\\GameBoy Advance Emulator\\`, as appropriate. Settings-page theme, animation, and locale changes are saved immediately. `color_theme` selects the Light, Catppuccin Mocha, Matrix, Nightly, or Xbox palette, and `animations = on|off` toggles UI transitions; `component_scale`, `component_spacing`, and `component_padding` tune the layout. Individual surface colors such as canvas and panel are derived from the selected palette. Set `rom_directory` to the folder containing `.gba` or `.agb` files (defaults to `roms` relative to the working directory), and `save_data_directory` to the folder for `.sav` cartridge saves. Press **R** in the library to rescan after adding games and **/** or **Tab** to search. Preview images are cached in a `thumbnails` folder beside the default save directory. Select a card or press **Enter** to play; arrows control the D-pad, **Z/X** control A/B, **A/S** control L/R, **Enter** is Start, **Backspace** is Select, and **Escape** returns to the library. See `config/config.conf.example` for supported keys and formats. The application resolves its badge from the source-tree asset directory configured at CMake time, so keep that directory available when running the executable. The native emulator core is incomplete; see README.md for its current limitations.

Set `-DGBA_EMULATOR_VERSION=1.2.3` during configuration to embed a numeric version in the application and show it on the Settings page.

## Refreshing screenshots on Windows 11

Build the `windows-msvc` preset from the repository root so all three GUI executables are current:

```powershell
cmake --preset windows-msvc
cmake --build --preset windows-msvc
```

In PowerShell, launch the library once for each bundled theme. Close each window after capturing it before launching the next configuration; passing `--config` avoids changing the user's saved settings:

```powershell
$app = ".\build\windows-msvc\bin\Debug\GameBoyAdvanceEmulator.exe"
& $app --config ".\config\config.conf.example"
& $app --config ".\config\catppuccin-mocha.conf"
& $app --config ".\config\matrix.conf"
& $app --config ".\config\nightly.conf"
& $app --config ".\config\xbox.conf"
```

Capture the demos separately:

```powershell
& ".\build\windows-msvc\bin\Debug\UiDemo.exe" --config ".\config\config.conf.example"
& ".\build\windows-msvc\bin\Debug\Renderer2DDemo.exe"
```

For each window, keep the same display scaling and client-area size, move the pointer away from controls, and use **Win+Shift+S** to open the Windows 11 Snipping Tool. Choose a rectangular snip and capture the application client area only, excluding the title bar, desktop, and taskbar. Open the snip in Snipping Tool, use **Ctrl+S**, and save or overwrite the matching PNG under `docs\screenshots\`:

Capture the Settings page separately by opening the Light library and pressing **S** or **F1** before taking its snip. The settings view should show the vertical sync option.

| Screen | File |
| --- | --- |
| Light library | `material.png` |
| Catppuccin Mocha library | `catppuccin-mocha.png` |
| Matrix library | `matrix.png` |
| Nightly Dark library | `nightly.png` |
| Xbox library | `xbox.png` |
| Settings page | `settings.png` |
| UI demo | `ui-demo.png` |
| Renderer 2D demo | `renderer2d-demo.png` |

Keep the existing filenames so the README image links continue to work. Review each saved PNG at its native size to confirm it shows the intended screen, theme, and full client area before finishing.

## Coding Style

Use C++20 and follow the repository `.clang-format` file. Put project declarations in the `gba` root namespace, using focused namespaces such as `gba::components`, `gba::pages`, and `gba::detail` where appropriate. Keep application entry points and platform-required names in the global namespace.

Name source and header files, types, methods, and free functions in PascalCase (for example, `Renderer2D.hpp`, `EmulatorApp`, and `DrawLibraryPage`). Preserve the `UI` acronym in identifiers and filenames (for example, `UI.hpp` and `UITheme`). Use lowerCamelCase for variables and parameters (for example, `scrollOffset`, `ui`, and `uiTheme`); private fields may retain the trailing underscore convention (for example, `baseTheme_`).

Prefix project-owned preprocessor macros and compile definitions with `GBA_` (for example, `GBA_LOG_INFO`, `GBA_APP_ENTRY_POINT`, and `GBA_SOURCE_DIR`); do not introduce new `TOY_` names. Use four-space indentation and Allman braces, with opening braces on a new line. Always use braces for control statements, including single-line bodies. Keep compiler warnings enabled: the CMake project treats warnings as errors. Preserve required language and platform entry-point names such as `main`, `wWinMain`, and third-party API names.

Mark every value-returning function and method declaration `[[nodiscard]]`, including private helpers and utility functions. If a return value is intentionally unused, bind it to a clearly named local marked `[[maybe_unused]]`; do not suppress the warning at the call site with a cast or compiler pragma. Make read-only instance methods `const`, and keep methods non-const only when they change observable object state. Prefer aggregate initialization over constructors that only copy arguments into fields. Delete default construction for types that require dependencies or invariants, and explicitly delete copying for types that own non-copyable resources or maintain identity. Keep constructors when they establish required invariants, acquire platform resources, or satisfy standard-library requirements such as allocator construction.

## Testing

Tests use Catch2 and CTest and are defined under `test/`. The `ProjectTests` CMake target produces the `project-tests` executable. Emulator tests live in `EmulatorCoreTests.cpp` and execute synthetic ARM/Thumb ROMs against the implemented CPU (including processor-mode banks and IRQ exceptions), wait-state timing, memory, DMA, BIOS, keypad, sound unit (registers, envelopes, length, sweep, wave, noise, Direct Sound FIFOs, sample rate), save media (SRAM bus width, 128 KiB Flash, large-cartridge EEPROM, debounced atomic writes), scanline, text-background, bitmap, and basic object paths, asserting framebuffer outcomes. Lines are drawn during their own scanline, so tests that write video state after line 0 run two frames before checking pixels. They exercise the implemented instruction subset and do not claim complete ARM7TDMI/GBA instruction coverage. The `dev-clang` preset has `BUILD_TESTING` disabled; use `dev-clang-sanitizers` for the sanitizer-enabled suite or `windows-msvc` for the MSVC suite. Run `ctest --preset dev-clang-sanitizers` or `ctest --preset windows-msvc` after building. The unit tests do not create an OpenGL context; use `UIDemo` for interactive UI/component verification and `Renderer2DDemo` for renderer-only verification in a graphical session. Add or update focused tests for behavior changes and run the matching CTest preset.

## Commits and Pull Requests

There is no accessible Git commit history in this checkout, so no established commit convention can be confirmed. Use a short, imperative subject (for example, `Lower requested OpenGL context`). Pull requests should explain the user-visible change, note the build/test commands run, and link any related issue. Include a screenshot when changing rendered output.
