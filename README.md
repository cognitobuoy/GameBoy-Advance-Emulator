# Game Boy Advance Emulator

This project is a desktop OpenGL Game Boy Advance library and an early native emulator core. It scans a configurable folder for `.gba` and `.agb` ROMs, reads their internal titles, and runs ROM code using the in-project ARM/Thumb interpreter and GBA memory/video implementation. Startup is in `src/Main.cpp`; `src/EmulatorApp.*` owns the desktop loop, input, and page routing; `src/EmulatorCore.*` implements ROM loading, CPU execution, memory mapping, input, and initial video modes; individual screens live in `src/pages/`; reusable widgets are split into individual modules in `src/Components/`; the layout and 2D renderer live in `src/UI/`; platform-specific window and OpenGL context handling is in `src/Window.*`; application configuration is in `src/Config.*`, and translated strings are in `locales/` and `src/Localization.*`.

## Build and run

Requirements: CMake 3.24+, a C compiler, a C++20 compiler, OpenGL development libraries, and a graphics driver that supports OpenGL 4.6 core. The Clang presets use Ninja. Non-Windows builds use an installed GLFW 3.4 when available and otherwise fetch GLFW 3.4 from GitHub. Windows builds use native Win32 windowing and WGL and do not use GLFW. From the repository root:

```sh
cmake --preset dev-clang
cmake --build --preset dev-clang
build/dev-clang/bin/GameBoyAdvanceEmulator
build/dev-clang/bin/UIDemo
build/dev-clang/bin/Renderer2DDemo
```

On Windows, install Visual Studio 2026 with the **Desktop development with C++** workload and use the native MSVC preset. The application and both demos are built as Windows GUI executables and use native Win32 windows with WGL OpenGL contexts. CMake uses a Win32 `wWinMain` entry point to convert Windows command-line arguments to UTF-8 before dispatching to each program. Errors are shown in a Windows message box, and diagnostic logs are sent to the debugger:

```powershell
cmake --preset windows-msvc
cmake --build --preset windows-msvc
ctest --preset windows-msvc

cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
ctest --preset windows-msvc-release
```

The `GBA_EMULATOR_BUILD_EXAMPLES` option controls whether `UIDemo` and `Renderer2DDemo` are generated; it defaults to `ON`. Set it to `OFF` to skip example targets. The Release preset turns examples off by default; pass `-DGBA_EMULATOR_BUILD_EXAMPLES=ON` when configuring that preset to include them.

The executables are written under `build/windows-msvc/bin/Debug/` (with `.exe` extensions):

```powershell
.\build\windows-msvc\bin\Debug\GameBoyAdvanceEmulator.exe
.\build\windows-msvc\bin\Debug\UIDemo.exe
.\build\windows-msvc\bin\Debug\Renderer2DDemo.exe
```

The Release preset builds the optimized application and tests without development diagnostics or sanitizers. Its application executable is under `build/windows-msvc-release/bin/Release/`:

```powershell
.\build\windows-msvc-release\bin\Release\GameBoyAdvanceEmulator.exe
```

If examples are enabled for that preset, `UIDemo.exe` and `Renderer2DDemo.exe` are also placed in that directory.

The CMake executable targets and filenames are `GameBoyAdvanceEmulator`, `UIDemo`, and `Renderer2DDemo`. When testing is enabled, the `ProjectTests` target produces the `project-tests` binary. Windows adds the `.exe` suffix to each filename.

When available, `assets/app_icon.ico` is embedded into each Windows application/demo executable, and GLFW windows use `assets/app_icon.ppm` on non-Windows platforms. On Linux, `cmake --install build/dev-clang --prefix "$HOME/.local"` installs the application, desktop launcher, and `assets/app_icon.png` icon when that PNG exists. Missing platform icon assets disable only the corresponding icon integration.

The default application version is `1.0.0`. Set it while configuring CMake to embed a release version in the app and show it on the Settings page:

```sh
cmake --preset dev-clang -DGBA_EMULATOR_VERSION=1.2.3
```

For a GitHub Actions release triggered by a `v1.2.3` tag, pass the tag without its leading `v` when configuring:

```sh
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release \
  -DGBA_EMULATOR_VERSION="${GITHUB_REF_NAME#v}"
```

Only numeric CMake versions (`major.minor`, optionally followed by patch and tweak numbers) are accepted.

## Testing

The sanitizer preset enables AddressSanitizer and UndefinedBehaviorSanitizer and builds the Catch2 tests. Tests cover configuration parsing, path resolution, bundled themes, synthetic ROM execution for implemented ARM/Thumb CPU operations, processor-mode register banks, IRQ exceptions, memory wait-state timing, memory, immediate and timed DMA, BIOS calls, keypad input, scanline effects, text backgrounds, bitmap modes, and basic objects. Library tests cover ROM header parsing, display names, search, sorting, directory scans, thumbnail scoring, caching, and background capture; UI state tests cover animation helpers, text editing, and the Xbox theme. The suite also runs three bundled ROM-backed startup and graphics checks. They do not create an OpenGL context. Run the suite with:

```sh
cmake --preset dev-clang-sanitizers
cmake --build --preset dev-clang-sanitizers
ctest --preset dev-clang-sanitizers
```

With examples enabled, `EmulatorRomDemo` runs a ROM for a chosen number of frames and writes the final image as PPM. It also supports stepping until a requested PC for startup debugging:

```sh
build/dev-clang-sanitizers/bin/EmulatorRomDemo path/to/game.gba 120 frame.ppm
build/dev-clang-sanitizers/bin/EmulatorRomDemo path/to/game.gba --trace 0800019a 100000
```

`EmulatorRomTester` boots every `.gba` and `.agb` in a directory, records an initial frame, presses each GBA button, and compares each result against a neutral run at the same frame. It writes `summary.csv`, `buttons.csv`, and per-ROM PPM captures; generated saves go into the output directory instead of the ROM folder:

```powershell
.\build\dev-clang\bin\EmulatorRomTester.exe "C:\Users\you\Downloads\roms" ".\build\rom-tester-results"
```

The optional arguments set startup frames and frames held per button (defaults: 60 and 5).

The test executable target is `ProjectTests`, with output name `project-tests` (`project-tests.exe` on Windows). The `dev-clang` preset does not build tests. The `windows-msvc` and `windows-msvc-release` presets enable tests and register them with CTest; run the matching `ctest --preset` command after building. Use `UIDemo` for interactive verification of the shared UI layout and component APIs.

## Continuous integration

The GitHub Actions workflow in `.github/workflows/ci.yml` builds and tests on Ubuntu and Windows, then runs clang-tidy's static analyzer checks on project C++ sources.

Choose a configuration file at launch with `--config path/to/config.conf`. The game library loads its badge from `assets/gba_badge.ppm` and scans `rom_directory` from that config. It defaults to `roms` in the current working directory; add legally obtained `.gba` or `.agb` files there and press **R** to refresh the library. Each tile shows a cleaned-up name from the filename (bracketed tags such as `(USA)` are removed) with the ROM header's title, game code, region, size, and whether a save exists. Background workers boot each ROM headlessly for about 15 seconds of emulated time, tapping Start and A, and keep the most detailed frame as its preview image; saves are discarded during capture. Previews are cached as PPM files in a `thumbnails` folder next to the default save directory and are regenerated when the ROM's size or modification time changes. Capture pauses while a game is playing. Press **/** or **Tab** to search by name, title, or code, choose a sort order (name, size, or recently modified), and use the arrow keys to move the selection; wide windows show the selected game in a spotlight panel. Select a tile, click the selected tile again, or press **Enter** to launch. During gameplay, use arrows for the D-pad, **Z/X** for A/B, **A/S** for L/R, **Enter** for Start, **Backspace** for Select, and **Escape** to return to the library.

The in-progress native core implements ARM/Thumb instruction subsets with every ARM7TDMI processor mode and register bank, common GBA memory regions, keypad input, bitmap display modes 3–5, mode 0 text backgrounds, mode 1/2 affine backgrounds, objects, selected BIOS services, immediate, HBlank, VBlank, and Direct Sound DMA, the sound unit, and cartridge SRAM/Flash/EEPROM saves. The sound unit follows GBATEK: the two square channels (with sweep on channel 1), the banked wave channel, and the noise LFSR run with their length counters and envelopes from a 512 Hz frame sequencer; each Direct Sound FIFO plays one byte per overflow of its selected timer and requests sound DMA when half empty; and the mix uses `SOUNDCNT_L`/`SOUNDCNT_H` volumes and `SOUNDBIAS`, producing 44.1 kHz stereo in step with emulated time. Execution is cycle-counted: each instruction costs its opcode fetch, data accesses, and internal cycles using the GBA memory wait states (including the cartridge `WAITCNT` setting), and DMA stalls the CPU. A frame ends when the display enters VBlank. Each scanline is drawn at its HBlank, so register, palette, and OAM changes made by HBlank interrupts or DMA affect later lines. Hardware interrupts are taken as real IRQ exceptions: no BIOS file is needed, because a small built-in BIOS routine saves registers, calls the game's handler at `0x03007FFC`, and returns with `SUBS PC, LR, #4`. Halt and IntrWait stop the CPU until an interrupt, and IntrWait finishes only after the game's handler sets the requested bit in `0x03007FF8`, as on hardware. BIOS calls themselves are emulated in C++ with estimated cycle costs. Windows plays audio through waveOut; Linux uses ALSA when its development package is available. Remaining gaps include the cartridge prefetch buffer (modeled as one cycle per sequential halfword), some BIOS calls such as HuffUnComp and BgAffineSet, windows, mosaic, color effects other than semi-transparent objects, affine bitmap modes, and sound edge cases such as the 64-digit wave mode's CPU bank access, so many commercial ROMs will not run correctly. The CPU and graphics work follows the [GBA-only GBATEK reference](https://rust-console.github.io/gbatek-gbaonly/).

Cartridge saves use the ROM basename with a `.sav` extension inside `save_data_directory`. The default is `%LOCALAPPDATA%/GameBoy Advance Emulator/saves` on Windows, `$HOME/Library/Application Support/GameBoy Advance Emulator/saves` on macOS, and `$XDG_DATA_HOME/gameboy-advance-emulator/saves` or `$HOME/.local/share/gameboy-advance-emulator/saves` on Linux. The Settings page lets you edit the ROM and save directories by clicking the path, typing, and pressing Enter. Theme, animations, language, vertical sync, and every configurable layout value are also available there. The emulator recognizes ROM save markers for SRAM, 64/128 KiB Flash, and EEPROM; existing save files load at launch. Changed data is written once the game has stopped changing it for half a second (or after at most five seconds of continuous changes) and when the emulator closes or returns to the library. Each write goes to a temporary file that then replaces the save, so an interrupted write cannot leave a truncated save. SRAM and Flash sit on an 8-bit bus, so 16- and 32-bit reads repeat the addressed byte, and cartridges larger than 16 MiB expose EEPROM only at `0x0DFFFF00` and above.

## Theme screenshots

These client-area screenshots were captured from the running app at a shared size. The library view shows detected ROMs with the application badge as a fallback cover.

### Light

![Light game library theme](docs/screenshots/material.png)

### Catppuccin Mocha

![Catppuccin Mocha game library theme](docs/screenshots/catppuccin-mocha.png)

### Matrix

![Matrix game library theme](docs/screenshots/matrix.png)

### Nightly Dark

![Nightly Dark game library theme](docs/screenshots/nightly.png)

### Xbox

The Xbox theme uses a near-black canvas with green accents. Load [`config/xbox.conf`](config/xbox.conf) for its tighter spacing and squarer corners; a screenshot has not been captured yet.

### Settings

![Settings page with vertical sync option](docs/screenshots/settings.png)

## Demo screenshots

The UI demo exercises layout, components, input, and scrolling. The renderer demo focuses on renderer drawing and batching.

### UIDemo

![UIDemo screenshot](docs/screenshots/ui-demo.png)

### Renderer2DDemo

![Renderer2DDemo screenshot](docs/screenshots/renderer2d-demo.png)

## Application configuration

The game library and UI demo accept a config path with `--config path` or `--config=path`. Run from the repository root so relative config paths resolve. Use the executable directory for the preset you built:

```sh
# Clang presets
build/dev-clang/bin/GameBoyAdvanceEmulator --config config/matrix.conf
build/dev-clang-sanitizers/bin/GameBoyAdvanceEmulator --config=config/catppuccin-mocha.conf
build/dev-clang/bin/UIDemo --config config/config.conf.example
```

For the Windows MSVC preset, use its Debug output directory and Windows-style paths in PowerShell:

```powershell
.\build\windows-msvc\bin\Debug\GameBoyAdvanceEmulator.exe --config .\config\matrix.conf
.\build\windows-msvc\bin\Debug\UIDemo.exe --config=.\config\catppuccin-mocha.conf
```

On first start, the app creates a general `config.conf` with default settings in `$XDG_CONFIG_HOME/GameBoy Advance Emulator/` (or `$HOME/.config/GameBoy Advance Emulator/`) on non-Windows systems, or `%APPDATA%\GameBoy Advance Emulator\` on Windows. The Settings page saves theme, animation, locale, and vertical sync selections to this file so they are restored on the next launch. `--config path` selects a different file and `--locale` temporarily overrides the saved locale. Missing or invalid explicit config files produce a startup error. `color_theme` selects a built-in Light, Catppuccin Mocha, Matrix, Nightly, or Xbox palette; surface and text colors are derived from that selection instead of configured individually. Component scale, spacing, and padding remain adjustable. To install a bundled theme for your user:

```sh
mkdir -p "$HOME/.config/GameBoy Advance Emulator"
cp config/matrix.conf "$HOME/.config/GameBoy Advance Emulator/config.conf"
```

The format is plain text, one `key = value` per line. Blank lines and lines beginning with `#` or `;` are comments. `locale` stores the selected language. `vsync` accepts `on` or `off` and controls synchronization with the display refresh. `animations` accepts `on` or `off`. `color_theme` accepts `light`, `catppuccin_mocha`, `matrix`, `nightly`, or `xbox`; legacy `material` values load as `light`. Per-surface color keys such as `canvas` and `panel` are not supported. Numeric values must be finite and nonnegative. Unknown keys, unsupported themes, and malformed values are errors. Omitted keys keep their built-in values.

| Setting | Purpose |
| --- | --- |
| `color_theme` | Selects the Light, Catppuccin Mocha, Matrix, Nightly, or Xbox color palette. |
| `animations` | Enables hover, selection, page, and loading animations when on; off makes every transition immediate. |
| `vsync` | Synchronizes frame presentation with the display refresh when on; off allows uncapped rendering. |
| `component_scale` | Overall component multiplier, combined with window-resize scaling. |
| `component_spacing` | Default flex gap between components, in UI pixels. |
| `component_padding` | Root and component inset between edges and content. |
| `text_scale` | Additional multiplier for UI text. |
| `margin` | Distance from the window edge to the root panel. |
| `radius` | Root and card corner radius. |
| `border_width` | Game card outline thickness. |
| `button_height`, `button_radius` | Shared height for buttons and dropdown controls, plus their corner shape. |
| `hover_brightness` | RGB increase on hover, clamped to the display range. |

Bundled files: [`config.conf.example`](config/config.conf.example), [`catppuccin-mocha.conf`](config/catppuccin-mocha.conf), [`matrix.conf`](config/matrix.conf), and [`xbox.conf`](config/xbox.conf).

## Localization

Application labels are stored in `locales/<language>.lang`; UI demo labels are stored in `examples/locales/<language>.lang`. Each catalog has English fallback strings (`en.lang`) and an optional translated catalog (`es.lang`). Select a startup language with either option form:

```sh
build/dev-clang/bin/GameBoyAdvanceEmulator --locale es
build/dev-clang-sanitizers/bin/UIDemo --locale=es
```

For Windows MSVC in PowerShell:

```powershell
.\build\windows-msvc\bin\Debug\GameBoyAdvanceEmulator.exe --locale es
.\build\windows-msvc\bin\Debug\UIDemo.exe --locale=es
```

The UI demo also lets you switch its color theme and language while it is running.

An explicit `--locale` overrides the saved locale for that run. Otherwise, the application uses the locale saved in `config.conf`; on first start, it initializes this setting from the two-letter language prefix in `LANG` (unset, `C`, and `POSIX` use English). Catalogs are UTF-8 `key=value` files; `#` and `;` start comments. Keep translated keys aligned with the English catalog in the same directory. Missing translated keys use their English value. The current bitmap font supports basic uppercase ASCII, so Spanish catalog copy avoids accented letters. The application and UI demo load their respective catalogs. The renderer demo uses fixed labels and has no UI or localization dependency.

## Controls and demos

Click, scroll, and drag the scrollbar in `UIDemo` to exercise the full UI toolkit: root, fixed and flex containers; row/column and flex-grow layout; text wrapping; theme scaling and button states; component widgets; image placement; mouse input; and scroll-area clipping. This is the only demo that accepts `--config` and `--locale`. `Renderer2DDemo` calls only the `Renderer2D` drawing API and focuses on solid/rounded shapes, circles, shader-rendered capsule lines, PPM textures, bitmap-atlas text at multiple scales, deferred batches, explicit flushing, and frame completion. The atlas is generated from the built-in 5x7 glyphs and uses nearest-neighbor filtering to keep scaled text crisp.

The application is structured as `EmulatorApp`, making its input and frame rendering separate from `Main.cpp` startup/configuration. `src/PlatformEntry.cpp` provides the platform entry point, while `src/Window.*` implements Win32/WGL on Windows and GLFW elsewhere behind a shared interface. `src/pages/` contains the library and settings screens. The flex layout and drawing API are in `src/UI/`; each reusable widget has its own header and implementation in `src/Components/` (`Card`, `PrimaryButton`, `TonalButton`, `SectionLabel`, `Dropdown`, `RadioGroup`, `ThemePicker`, and `TitleBar`). The `UI` class also provides radio buttons and single-line text inputs backed by the UTF-8 aware `TextEdit` model in `src/UI/TextEdit.*`; the caller owns focus and routes key and text events to the focused field. `src/UI/Animation.*` provides easing helpers and an `AnimationStore` that smooths per-widget values between frames, keyed by `UI::WidgetId`. Pages and demos include only the components they use. New screens should expose a page drawing function and return a `PageAction`; add shared visual elements as focused component modules so screens share consistent sizing and theme behavior. The library sizes its grid of game tiles to the window width, draws only visible rows, and clips them to a smoothly scrolling viewport. Scroll with the mouse wheel; arrow keys move the selection and keep it in view. ROM scanning and display names live in `src/RomLibrary.*` and preview capture and caching in `src/RomThumbnails.*`.

## Settings page

Open Settings from the library screen or press `S`/`F1`. Choose Light, Catppuccin Mocha, Matrix, Nightly Dark, or Xbox to change the color theme immediately, and turn animations on or off. Click a folder path to edit it, then press Enter or Save to apply it and rescan; Escape cancels. Choose English or Spanish to change the locale and window title immediately. Vertical Sync can be enabled or disabled while the app is running. Settings-page changes are saved to the active config file. Escape or Back to Library returns to the game library.

## Logging and clangd

The app uses `GBA_LOG_DEBUG`, `GBA_LOG_INFO`, `GBA_LOG_WARNING`, and `GBA_LOG_ERROR` from `src/Logger.hpp`. Messages are formatted into a fixed-size buffer and serialized across threads before writing, without stream-based output.

The VS Code workspace settings select the `dev-clang-sanitizers` CMake preset and point the C/C++ extension at `build/dev-clang-sanitizers/compile_commands.json`. Root `.clangd` configures the same database and enables clangd's background index. Install the CMake Tools extension and either the Microsoft C/C++ extension or clangd extension. The `windows-msvc` Visual Studio generator does not produce `compile_commands.json`; use a Clang Ninja preset for clangd indexing while building with MSVC separately if needed.
