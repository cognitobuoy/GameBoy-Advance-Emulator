# Building, testing, and tools

[Back to README](../README.md) · [Configuration](CONFIGURATION.md) · [Architecture](ARCHITECTURE.md)

## Requirements

- CMake 3.24+
- A C compiler and a C++20 compiler
- OpenGL development libraries and a graphics driver that supports OpenGL 4.6 core
- Ninja, for the Clang presets
- On Linux, X11 development headers and libraries for the native window controls, and optionally the ALSA development package for audio

Non-Windows builds use an installed GLFW 3.4 when available and otherwise fetch GLFW 3.4 from GitHub; GLFW also reads game controllers there. Windows builds use native Win32 windowing and WGL and do not use GLFW. They read controllers through XInput, loaded at run time, and Raw Input with the Windows SDK's `hid` library, which the app links.

## Linux and Clang

From the repository root:

```sh
cmake --preset dev-clang
cmake --build --preset dev-clang
build/dev-clang/bin/GameBoyAdvanceEmulator
build/dev-clang/bin/UIDemo
build/dev-clang/bin/Renderer2DDemo
```

On Linux, `glxgears -info` reports the active GL renderer and version.

## Windows and MSVC

Install Visual Studio 2026 with the **Desktop development with C++** workload and a Windows SDK, then use the native MSVC presets:

```powershell
cmake --preset windows-msvc
cmake --build --preset windows-msvc
ctest --preset windows-msvc

cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
```

The application and both demos are Windows GUI executables using native Win32 windows with WGL OpenGL contexts. Each uses a Win32 `wWinMain` entry point, which converts command-line arguments to UTF-8 before calling the program. Errors are shown in a message box, and diagnostic logs are sent to the debugger.

Debug executables are written to `build\windows-msvc\bin\Debug\`:

```powershell
.\build\windows-msvc\bin\Debug\GameBoyAdvanceEmulator.exe
.\build\windows-msvc\bin\Debug\UIDemo.exe
.\build\windows-msvc\bin\Debug\Renderer2DDemo.exe
```

The Release preset builds only the optimized application, without tests, examples, development diagnostics, or sanitizers:

```powershell
.\build\windows-msvc-release\bin\Release\GameBoyAdvanceEmulator.exe
```

Only one copy of the app runs at a time, and Debug and Release builds count as the same app because they share the save folder. Launching another copy brings the running window to the front, so close the app before starting a different build. The linker cannot replace an executable that is still running, so close the app before rebuilding it too.

## Build options

- `GBA_EMULATOR_BUILD_EXAMPLES`
  - Controls whether `UIDemo`, `Renderer2DDemo`, and the ROM tools are generated.
  - Defaults to `ON`; the Release preset turns it off.
  - Pass `-DGBA_EMULATOR_BUILD_EXAMPLES=ON` to include the examples in a Release build.
- `GBA_EMULATOR_SANITIZERS`
  - Builds with AddressSanitizer and UndefinedBehaviorSanitizer.
  - Defaults to `GBA_EMULATOR_DEVELOPMENT`; the `dev-clang-sanitizers` preset turns it on and the other presets turn it off.
  - Needs GCC or Clang with GNU-style options. With MSVC or clang-cl, CMake prints a warning and builds without sanitizers.
- `GBA_EMULATOR_IPO`
  - Uses link-time optimization in Release, RelWithDebInfo, and MinSizeRel builds. Sanitizer builds never use it.
  - Defaults to `ON` for MSVC (`cl.exe`) and `OFF` for other compilers. Clang's ThinLTO on Windows currently crashes the test suite at startup, so check the tests pass before turning it on for Clang or GCC.
- `GBA_EMULATOR_OPTIMIZE_CORE`
  - Optimizes the emulator core (the `GbaEmulatorCore` library, `src/EmulatorCore.cpp`) in Debug builds too, with `/O2` for MSVC and clang-cl and `-O2` for GCC and Clang, while the rest of the app stays a normal Debug build.
  - Defaults to `ON`. Without it, an MSVC Debug build runs demanding games such as Medal of Honor below full speed, and the sound breaks up.
  - Pass `-DGBA_EMULATOR_OPTIMIZE_CORE=OFF` to step through the core in a debugger.
- `GBA_EMULATOR_VERSION`
  - Embeds a numeric version (`major.minor`, optionally followed by patch and tweak numbers) and shows it in the app.
  - The default is `1.0.0`.

```sh
cmake --preset dev-clang -DGBA_EMULATOR_VERSION=1.2.3
```

For a GitHub Actions release triggered by a `v1.2.3` tag, pass the tag without its leading `v`:

```sh
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release \
  -DGBA_EMULATOR_VERSION="${GITHUB_REF_NAME#v}"
```

### Compiler and linker settings

`cmake/ProjectOptions.cmake` sets the warning, hardening, and linker options for every project executable. It picks them by the compiler's command-line style:

| Compiler | Compile options | Link options |
| --- | --- | --- |
| MSVC (`cl.exe`) | `/W4 /WX /permissive- /utf-8 /sdl /GS /guard:cf`, standard-conformance `/Zc` switches, `/MP` with Visual Studio generators, and `/Gy /Gw` in optimized builds | `/DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA /GUARD:CF /INCREMENTAL:NO`, `/CETCOMPAT` on x86 and x64, and `/OPT:REF /OPT:ICF` in optimized builds |
| clang-cl | The MSVC options except `/sdl` and the `/Zc` switches, plus the stricter Clang warnings used by the GNU-style build | Same as MSVC |
| GCC and Clang | `-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Werror` and related warnings, `-O1` in Debug, and section splitting in optimized builds. Hardening flags are added only when the compiler accepts them: `-fstack-protector-strong` and `-ftrivial-auto-var-init=zero` everywhere, `-fstack-clash-protection` and `-fcf-protection=full` outside Windows, and `-D_FORTIFY_SOURCE=3` on Linux without sanitizers | On Linux: position-independent executables, `-z relro -z now -z noexecstack`, `--as-needed`, and `--gc-sections -O1` in optimized builds. On macOS: `-dead_strip`. With Clang on Windows: lld-link with `/DYNAMICBASE /NXCOMPAT /CETCOMPAT`, and `/OPT:REF /OPT:ICF` in optimized builds |

CMake supplies each build type's optimization and debug-information flags, such as `-O3 -DNDEBUG` or `/O2`. For MSVC-style compilers, the Debug flags `/Od /Ob0 /RTC1` move from CMake's global flags to each target, because `/RTC1` cannot be combined with `/O2`; a target whose `GBA_OPTIMIZE_IN_DEBUG` property is set gets `/O2 /Ob2` instead. Release builds carry no debug information; use `RelWithDebInfo` to profile an optimized build.

The CMake executable targets are `GameBoyAdvanceEmulator`, plus `UIDemo`, `Renderer2DDemo`, `EmulatorRomDemo`, and `EmulatorRomTester` when examples are enabled. When testing is enabled, the `ProjectTests` target produces the `project-tests` binary and the `UIEndToEndTests` target produces `ui-e2e-tests`. Windows adds the `.exe` suffix.

## Icons and installation

Each platform's icon support is enabled only when its icon file exists:

- On Windows, `assets/app_icon.ico` is embedded into each executable.
- On other platforms, GLFW windows use `assets/app_icon.ppm`.
- On Linux, `cmake --install build/dev-clang --prefix "$HOME/.local"` installs the application and a desktop launcher, plus `assets/app_icon.png` as its icon when that file exists.

These files are the icon outside the running app. While it runs, the app draws the icon itself in the current theme's colors and replaces the window's title bar and taskbar icon whenever the theme changes. The app needs no files from `assets/` at runtime; only `Renderer2DDemo` reads `assets/app_icon.ppm`.

## Testing

Tests use Catch2 and CTest. The sanitizer preset enables AddressSanitizer and UndefinedBehaviorSanitizer and builds the tests:

```sh
cmake --preset dev-clang-sanitizers
cmake --build --preset dev-clang-sanitizers
ctest --preset dev-clang-sanitizers
```

The `dev-clang` and `windows-msvc-release` presets do not build tests. The `windows-msvc` preset does; run `ctest --preset windows-msvc` after building.

There are two test executables.

`project-tests` (the `ProjectTests` target) does not create an OpenGL context. It covers:

- **Configuration:** config parsing, path resolution, the bundled themes, control bindings, the font scale, and ignored legacy layout keys.
- **Emulator core:** synthetic ROM execution for the implemented ARM and Thumb operations, plus:
  - processor-mode register banks and IRQ exceptions
  - ARM edge cases: PC reads with register shifts, `CMP` to `PC`, misaligned loads and stores, base write-back, and empty `LDM`/`STM` register lists
  - memory wait-state timing, immediate and timed DMA, and keypad input
  - BIOS calls, including the affine setup calls, Huffman decompression, and interrupts taken on time during a long call
  - the startup register state, such as `RCNT`
  - the sound unit
  - save media: SRAM, Flash, and EEPROM, including 8 KiB EEPROM requests whose stop bit is set
  - save states: replaying from a checkpoint reaches the same machine state byte for byte, damaged, foreign, or other-version states are refused without changing anything, and state files round-trip and restore the cartridge save
  - scanline effects, text backgrounds (including palette banks), bitmap modes, and basic objects
  - windows (WIN0 and the object window), alpha blending, brightness increase and decrease, and background mosaic
- **Audio output:** the rate rule speeds up a short queue and slows down a long one within its limit, and the resampler joins chunks without gaps, changes the frame count by the requested rate, and interpolates between neighboring samples.
- **Library:** ROM header parsing, display names, search, sorting, directory scans, and save and save-state paths, plus thumbnail scoring, caching, and background capture.
- **UI state:** animation helpers, text editing, text roles, keyboard and controller focus (the first press only shows the highlight, moves stop at the ends, adjustments last one frame, focused controls scroll into view, and choice groups step and cycle), the layout every theme shares, display-theme sizing (pixel density and text size, never window size), key names, key binding, and the app icon's colors and drawing.
- **Controllers:** controller button names and labels, controller bindings (swapping on conflict, the reserved Guide button, and the left stick as a D-pad), hat and stick directions, XInput state, DualShock 4 and DualSense reports over USB and Bluetooth, vendor and GUID detection, the generic button order, hold-to-act buttons (a hold counts only from a fresh press, cancels on release, and acts once), and the controller config keys, which must parse, reject bad values, and survive a save and reload.
- **Bundled test ROMs:** startup, key-interrupt, object, and blending checks on three conformance ROMs in `test/roms/`, from mGBA's test suite under the Mozilla Public License 2.0 (see [`test/roms/README.md`](../test/roms/README.md)).
- **Single instance:** only the first lock with a name is primary, later copies learn its process ID, the lock frees once its holder is gone, and different names do not interfere.
- **Memory arena:** freed memory is reused, freed neighbors are merged, free trailing pages are released, large alignments are honored, and committed memory stays flat under frame-like allocation patterns.

`ui-e2e-tests` (the `UIEndToEndTests` target, CTest label `ui-e2e`) tests the UI toolkit end to end. Each case opens a real OpenGL 4.6 window and draws into an offscreen framebuffer, so the window is minimized and never needs to be visible. A simulated pointer drives the widgets frame by frame. The tests check what each widget reports and the pixels it draws:

- **Buttons:** a primary and a tonal button report one click per press. A press that starts outside a button doesn't click it. Each button shows its hover and pressed colors.
- **Layout:** cards draw their fill and outline and pad their children. Flex rows share space by basis and grow, and spacers move the next widget down.
- **Text:** body text wraps to its column. Each text role has its own size and opacity, and section labels draw their accent bar. Button text keeps its pixel height whether its row is narrow or wide, and a larger text size draws taller glyphs in taller controls.
- **Choices:** radio groups, dropdowns (open, pick, close), and the theme picker (palette previews and selection).
- **Dialogs:** a choice dialog centers its card, highlights the selected item, selects the item under the pointer, reports the clicked item, and keeps the page beneath from reacting until it closes.
- **Text input:** a field takes focus when clicked and draws typed text inside its edges, even past its width. Clicking elsewhere removes focus.
- **Scroll areas:** they hide and ignore content outside their visible region, leave a gap before the scroll bar, keep the offset in range, and scroll by clicking or dragging the scroll bar.
- **Other drawing:** key caps blend toward the accent color when highlighted, and images draw their pixels. Controller pictures keep their proportions, fill held Xbox and PlayStation buttons with the accent, and ring a highlighted button. The app icon is drawn in the theme's colors and rebuilt when the theme changes. The title bar reports its buttons, window moves, and resize edges.
- **Focus:** a focused control is ringed in the accent, the ring follows moves, and the focused control alone receives adjustments and activation for one frame.
- **Animation:** hover feedback eases in over several frames and then settles.
- **Memory:** drawing the same screen for 3,000 frames does not grow live or committed memory.

Without an OpenGL 4.6 driver, for example on headless CI runners, every case is skipped and CTest reports the test as skipped, not failed. Run only these tests with `ctest --preset windows-msvc -L ui-e2e`.

## Demos

`UIDemo` exercises the UI toolkit:

- containers: root, fixed, and flex, with row/column and flex-grow layout
- text wrapping, theme scaling, and button states
- radio buttons and text input
- image placement, mouse input, and scroll-area clipping
- Xbox and PlayStation controller pictures that cycle through held buttons, at the bottom of the scroll area

It accepts `--config` and `--locale` and lets you switch theme and language while it runs.

![UIDemo screenshot](screenshots/ui-demo.png)

`Renderer2DDemo` calls only the `Renderer2D` drawing API, with no UI or localization dependency. It shows:

- solid and rounded shapes, circles, and shader-rendered capsule lines
- PPM textures and bitmap-atlas text at multiple scales
- deferred batches, explicit flushing, and frame completion

![Renderer2DDemo screenshot](screenshots/renderer2d-demo.png)

## ROM tools

With examples enabled, `EmulatorRomDemo` runs a ROM for a chosen number of frames and writes the final image as PPM. It can also step until a requested program counter (PC) for startup debugging:

```sh
build/dev-clang-sanitizers/bin/EmulatorRomDemo path/to/game.gba 120 frame.ppm
build/dev-clang-sanitizers/bin/EmulatorRomDemo path/to/game.gba --trace 0800019a 100000
```

`EmulatorRomTester` boots every `.gba` and `.agb` file in a directory. For each ROM it:

1. records an initial frame;
2. presses each GBA button in turn;
3. compares each result against a run with no buttons pressed, at the same frame.

It writes `summary.csv`, `buttons.csv`, and per-ROM PPM captures. Saves it creates go into the output directory instead of the ROM folder:

```powershell
.\build\dev-clang\bin\EmulatorRomTester.exe "D:\Games\GBA" ".\build\rom-tester-results"
```

Two optional arguments set the number of startup frames and the frames each button is held (defaults: 60 and 5).

## Continuous integration

The GitHub Actions workflow in `.github/workflows/ci.yml` builds and tests on Ubuntu and Windows, then runs clang-tidy's static analyzer checks on the project's C++ sources. Run the same checks locally with `run-clang-tidy -p build/dev-clang-sanitizers -checks='clang-analyzer-*' -quiet '^(?!.*_deps).*[/\\](src|test|examples)[/\\].*\.cpp$'` after configuring the sanitizer preset.

## Editor setup and logging

The VS Code workspace settings select the `dev-clang-sanitizers` CMake preset and point the C/C++ extension at `build/dev-clang-sanitizers/compile_commands.json`. The root `.clangd` file configures the same database and enables clangd's background index. Install the CMake Tools extension and either the Microsoft C/C++ extension or the clangd extension.

The `windows-msvc` Visual Studio generator does not produce `compile_commands.json`. If you build with MSVC, run a Clang Ninja preset as well so clangd has an index.

The app logs with `GBA_LOG_DEBUG`, `GBA_LOG_INFO`, `GBA_LOG_WARNING`, and `GBA_LOG_ERROR` from `src/Logger.hpp`. Messages are formatted into a fixed-size buffer and serialized across threads before writing. Development builds also log memory-arena usage every ten seconds.
