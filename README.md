# Game Boy Advance Emulator

A desktop Game Boy Advance emulator built around your game collection. Point it at a folder of `.gba` and `.agb` files and it builds a library you can browse. Each game gets a cleaned-up name, its cartridge details, and a preview image, captured by briefly running the game in the background. Pick a game and play it in the same window, with sound and cartridge saves.

![Game library in the Xbox theme](docs/screenshots/xbox.png)

## Features

- **Previews from the games themselves.** Games appear as a grid of tiles showing screenshots captured from each game. Capture runs on background threads, so you can use the library straight away. The images are cached, so later launches are instant.
- **Readable names and cartridge details.** Names come from the filename with tags such as `(USA)` or `[!]` removed. The spotlight panel shows the game code, region, size, publisher code, revision, and whether you already have a save.
- **Search and sort.** Press <kbd>/</kbd> and type to filter by name, internal title, or game code. Sort by name, file size, or most recently modified.
- **Keyboard first.** Arrow keys move through the grid, <kbd>Enter</kbd> plays, and the selection stays in view as you scroll.
- **Your keys, your way.** Rebind every GBA button from Settings: click a button and press a key.
- **Play with a controller.** Xbox and PlayStation (DualShock 4 and DualSense) controllers work over USB or Bluetooth, and most other USB gamepads work too. The controller page lets you remap every GBA button to any controller button, and its test page shows a picture of your controller that lights up each button as you press it, along with the GBA button it presses. You can run the whole app from the controller: browse, sort, and launch games in the library, and move through every setting on the Settings and controller pages.
- **Steady sound.** Audio is kept a little ahead of your speakers and its pace is matched to them, so music and effects play without gaps or crackles.
- **A clean play screen.** The game fills the window beside a live controls panel that lights up as you press keys. <kbd>Esc</kbd> pauses with a menu to resume, save or load a state, restart, or quit.
- **Five themes.** Light, Catppuccin Mocha, Matrix, Nightly Dark, and Xbox, each with its own colors over the same layout, switchable instantly from Settings. The app icon in the title bar and taskbar changes color to match.
- **Adjustable text size.** Pick 75% to 200% in Settings. Resizing the window shows more games rather than bigger text.
- **Smooth, optional animations.** Hover, selection, page transitions, and loading shimmer. You can turn them all off.
- **Saves that survive crashes.** SRAM, Flash, and EEPROM saves go to a separate folder shortly after the game changes them. Each save is written to a new file first and then swapped in, so an interrupted write never corrupts a save.
- **Save states.** Press <kbd>F5</kbd> to save a checkpoint of the running game at any moment and <kbd>F8</kbd> to jump back to it, even after closing the app. Each game keeps one checkpoint, and launching a game that has one asks whether to continue from it or start from scratch.
- **One window at a time.** Opening the app while it is already running brings the open window to the front instead of starting a second copy, so two copies never fight over your saves.
- **English and Spanish.** Switch the language from Settings.
- **Windows and Linux.** Native Win32 on Windows and GLFW on Linux, both with a themed title bar.

## Tour

### Find a game

Type to search; the spotlight panel follows the selection.

![Searching the library in the Catppuccin Mocha theme](docs/screenshots/catppuccin-mocha.png)

### Play it

The game scales to fill the window. The controls panel shows your keys and highlights each one as you press it; hide it with **Controls** for a larger picture. Press <kbd>Esc</kbd> to pause.

![A game running in the Nightly Dark theme](docs/screenshots/gameplay.png)

### Save and pick up where you left off

Press <kbd>F5</kbd> to save a checkpoint and <kbd>F8</kbd> to jump back to it. Quit to the library and launch the game again, and the app offers to continue from the checkpoint or start from scratch.

![Saving a state with F5, loading it with F8, and continuing from it after relaunching the game](docs/screenshots/save-state-demo.webp)

### Make it yours

Change folders, theme, text size, animations, language, controls, and vertical sync. Changes apply immediately and are remembered. **Controller settings** (or <kbd>C</kbd> on the Settings page) opens the controller page, where you can remap buttons and change controller options. Its **Test controller** button (or <kbd>T</kbd>) opens a live picture of your Xbox or PlayStation controller that lights up each button you press.

![Settings page in the Xbox theme](docs/screenshots/settings.png)

### Themes

| Light | Matrix |
| --- | --- |
| ![Light theme](docs/screenshots/material.png) | ![Matrix theme](docs/screenshots/matrix.png) |
| **Nightly Dark** | **Catppuccin Mocha** |
| ![Nightly Dark theme](docs/screenshots/nightly.png) | ![Catppuccin Mocha theme](docs/screenshots/catppuccin-mocha.png) |

## Getting started

1. Build the app for your platform by following [docs/BUILDING.md](docs/BUILDING.md).
2. Launch it, open **Settings** (<kbd>S</kbd>), and set **ROM directory** to the folder that holds your legally obtained `.gba` or `.agb` files. The library rescans when you save the path.
3. Wait a moment while preview images are captured, then pick a game and press <kbd>Enter</kbd>.

Settings are saved to your user configuration folder. [docs/CONFIGURATION.md](docs/CONFIGURATION.md) lists every option and the bundled theme files.

## Controls

| In the library | |
| --- | --- |
| Arrow keys | Move the selection |
| <kbd>Enter</kbd> or click the selected tile | Play. When the game has a saved state, choose whether to continue from it or start from scratch |
| <kbd>/</kbd> or <kbd>Tab</kbd> | Search |
| <kbd>Esc</kbd> | Clear the search, or quit when it is empty |
| <kbd>R</kbd> | Rescan the ROM folder |
| <kbd>S</kbd> or <kbd>F1</kbd> | Settings |

| In a game (default keys) | GBA button |
| --- | --- |
| Arrow keys | D-pad |
| <kbd>Z</kbd> / <kbd>X</kbd> | A / B |
| <kbd>A</kbd> / <kbd>S</kbd> | L / R |
| <kbd>Enter</kbd> | Start |
| <kbd>Backspace</kbd> | Select |
| <kbd>Esc</kbd> | Pause menu: resume, save or load a state, restart, or quit to the library |
| <kbd>F5</kbd> / <kbd>F8</kbd> | Save state / load state |

Change any game key under **Settings → Controls**. Binding <kbd>F5</kbd> or <kbd>F8</kbd> to a button turns off that save-state shortcut; the pause menu still offers it. While paused, the arrow keys and <kbd>Enter</kbd> pick a menu item.

| With a controller (default mapping) | Xbox | PlayStation |
| --- | --- | --- |
| D-pad (the left stick works too) | D-pad | D-pad |
| GBA A / B | A / B | Cross / Circle |
| GBA L / R | LB / RB | L1 / R1 |
| GBA Start / Select | Menu / View | Options / Share |
| Pause menu | Xbox button | PS button |
| In menus: move / change a setting | D-pad up and down / left and right | D-pad up and down / left and right |
| In menus: choose / back | A / B | Cross / Circle |
| Library: sort order / rescan / Settings | LB and RB / X / Y | L1 and R1 / Square / Triangle |

Controllers without a guide button open the pause menu with Start and Select together. On the Settings and controller pages, the arrow keys (or the D-pad) highlight each setting in turn, left and right change it, and <kbd>Enter</kbd> (or A / Cross) chooses it. Moving the mouse hides the highlight. While a controller is connected, the footer names its buttons. Remap buttons under **Settings → Controller settings**: choose a GBA button, then hold the controller button you want for a second, so a quick press while moving around never changes a binding. A tap of B (Circle), <kbd>Esc</kbd>, or the guide button cancels. Every press on the test page is a button test, so to leave it with the controller, hold B (Circle) for a second; <kbd>Esc</kbd> leaves at once.

## Compatibility

The emulator core is written from scratch and is still in progress. It runs ARM and Thumb code with cycle counting and real interrupts, and needs no BIOS file. It supports:

- text and affine backgrounds, bitmap modes, and sprites
- windows, mosaic, and color effects such as translucent layers, lighting, and fades
- DMA, timers, and the full sound unit
- every cartridge save type, plus save states

Affine bitmap modes and some BIOS calls (such as ArcTan and the BIOS sound driver) are not implemented yet, so some commercial games still show glitches or do not run. See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md#emulator-core) for details.

## Documentation

- [Building, testing, and tools](docs/BUILDING.md)
- [Configuration and localization](docs/CONFIGURATION.md)
- [Architecture and the emulator core](docs/ARCHITECTURE.md)
