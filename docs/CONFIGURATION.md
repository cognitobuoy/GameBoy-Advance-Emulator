# Configuration and localization

[Back to README](../README.md) · [Building](BUILDING.md) · [Architecture](ARCHITECTURE.md)

## Config file location

On first start, the app creates `config.conf` with default settings in:

| Platform | Folder |
| --- | --- |
| Windows | `%APPDATA%\GameBoy Advance Emulator\` |
| Linux and other platforms | `$XDG_CONFIG_HOME/GameBoy Advance Emulator/`, or `$HOME/.config/GameBoy Advance Emulator/` |

The Settings page writes every change to this file immediately, so it is restored on the next launch. To use a different file, pass `--config path/to/config.conf` or `--config=path`. A missing or invalid explicit config file is a startup error. Run from the repository root so relative paths such as `config/matrix.conf` resolve:

```sh
build/dev-clang/bin/GameBoyAdvanceEmulator --config config/matrix.conf
```

```powershell
.\build\windows-msvc\bin\Debug\GameBoyAdvanceEmulator.exe --config .\config\xbox.conf
```

To make a bundled theme your default, copy it over your user config:

```sh
mkdir -p "$HOME/.config/GameBoy Advance Emulator"
cp config/matrix.conf "$HOME/.config/GameBoy Advance Emulator/config.conf"
```

## Format

- Plain text, one `key = value` per line.
- Blank lines and lines beginning with `#` or `;` are comments.
- Unknown keys, unsupported themes, unknown key names, and malformed values are errors.
- Layout keys from older versions (`component_scale`, `text_scale`, `component_spacing`, `component_padding`, `margin`, `radius`, `border_width`, `button_height`, `button_radius`, `hover_brightness`) are accepted and ignored, and are dropped the next time Settings saves the file. Layout is now the same in every theme and is sized for the display; use `font_scale` for larger or smaller text.
- Omitted keys keep their built-in values.

See [`config/config.conf.example`](../config/config.conf.example) for a complete file.

| Setting | Purpose |
| --- | --- |
| `locale` | Interface language, such as `en` or `es`. |
| `rom_directory` | Folder scanned for `.gba` and `.agb` files. Defaults to `roms` relative to the working directory. |
| `save_data_directory` | Folder for `.sav` cartridge saves. |
| `color_theme` | `light`, `catppuccin_mocha`, `matrix`, `nightly`, or `xbox`. The legacy value `material` loads as `light`. |
| `animations` | `on` or `off`. Off makes every hover, selection, page, and loading transition immediate. |
| `font_scale` | Text size, from `0.75` to `2` (default `1`). Settings offers 75%, 100%, 125%, 150%, and 200%. Text keeps this size however large the window is; buttons and panels grow only as much as their labels need. |
| `vsync` | `on` synchronizes frames with the display refresh; `off` allows uncapped rendering. |
| `key_a`, `key_b` | Keys for the A and B buttons. Defaults: `Z`, `X`. |
| `key_l`, `key_r` | Keys for the shoulder buttons. Defaults: `A`, `S`. |
| `key_start`, `key_select` | Defaults: `Enter`, `Backspace`. |
| `key_up`, `key_down`, `key_left`, `key_right` | D-pad keys. Defaults: the arrow keys. |

Each theme supplies all surface and text colors. Spacing, corner radius, outline width, and control height are the same in every theme. Individual color or size keys such as `canvas` or `radius` are not supported.

### Key names

Key names are not case-sensitive:

- Letters `A` to `Z` and digits `0` to `9`.
- `F1` to `F12` and `Numpad0` to `Numpad9`.
- `Space`, `Enter`, `Tab`, `Backspace`, `Insert`, `Delete`, `Home`, `End`, `PageUp`, `PageDown`.
- `Up`, `Down`, `Left`, `Right`, `Shift`, `Ctrl`, `Alt`.
- `Minus`, `Equals`, `LeftBracket`, `RightBracket`, `Backslash`, `Semicolon`, `Apostrophe`, `Comma`, `Period`, `Slash`, `Grave`.

`Escape` is reserved for the pause menu and cannot be bound. Each key presses one button; when Settings assigns a key that another button uses, the two buttons swap keys.

Bundled files:

- [`config.conf.example`](../config/config.conf.example)
- [`catppuccin-mocha.conf`](../config/catppuccin-mocha.conf)
- [`matrix.conf`](../config/matrix.conf)
- [`nightly.conf`](../config/nightly.conf)
- [`xbox.conf`](../config/xbox.conf)

## Saves and preview images

Cartridge saves use the ROM's file name with a `.sav` extension inside `save_data_directory`. The default folder is:

| Platform | Default save folder |
| --- | --- |
| Windows | `%LOCALAPPDATA%\GameBoy Advance Emulator\saves` |
| macOS | `$HOME/Library/Application Support/GameBoy Advance Emulator/saves` |
| Linux | `$XDG_DATA_HOME/gameboy-advance-emulator/saves`, or `$HOME/.local/share/gameboy-advance-emulator/saves` |

Save states (checkpoints made with <kbd>F5</kbd> or the pause menu) go in a `states` folder inside `save_data_directory`, one `.state` file per game named after the ROM. A state also holds the game's cartridge save memory, so loading one rewinds the `.sav` file to that moment too. States only load in the same ROM and the same version of the emulator.

Library preview images are cached as PPM files in a `thumbnails` folder next to that default save folder. A preview is captured again when its ROM's size or modification time changes. You can delete the folder at any time to force a full refresh.

## Localization

Application strings live in `locales/<language>.lang` and UI demo strings in `examples/locales/<language>.lang`. Each directory has an English catalog (`en.lang`) and a Spanish one (`es.lang`). Choose the startup language with `--locale es` or `--locale=es`:

```sh
build/dev-clang/bin/GameBoyAdvanceEmulator --locale es
```

The app picks its language in this order:

1. `--locale`, which applies to that run only.
2. The `locale` saved in `config.conf`.
3. On first start, the two-letter prefix of `LANG`. When `LANG` is unset, `C`, or `POSIX`, English is used.

Catalog files:

- Catalogs are UTF-8 `key=value` files, and `#` and `;` start comments.
- Keep translated keys in step with the English catalog in the same directory; a missing translation falls back to the English value.
- The bitmap font covers uppercase ASCII and common punctuation, so translations avoid accented letters.
