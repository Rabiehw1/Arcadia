# Building the Arcadia game menu and emulator settings

For every new emulator, connect the same native menu to [Helios TV launches and disconnects](helios-emulator-integration.md).

How to give an emulator the game menu that Arcadia's other emulators share, and how to make its
settings available in two places: the menu's own **Settings** tile in the emulator, and Arcadia's
**Settings** tab for that console.

Status (December 2026):

| Emulator | Console id | Game menu | Settings in the menu | Settings in Arcadia |
|---|---|---|---|---|
| Coppermine | `xbox` | Yes, the reference | Short list, then **All settings** | Catalogue, in pages |
| Holly | `dreamcast` | Yes | Holly's settings window | Catalogue, as a list |
| Titan | `saturn` | Yes | Titan's settings window | Common settings only, no catalogue |
| Reality | `n64` | Yes | Every setting, built in | Catalogue, as a list |
| Scarab | `ps1` | Yes | Every setting, built in | Catalogue from `--list-settings` |
| Gekko / Broadway | `gamecube` / `wii` | Yes | Curated pages, then **More settings** | Catalogue from `--list-settings` (`Config/Gekko.ini` only) |
| Waternoose | `xbox360` | Yes | Every setting, built in | Catalogue from `--list-settings` |
| Wyvern | `ps2` | Yes | The emulator's full-screen settings | Catalogue from `--list-settings` (`inis/Wyvern.ini`) |
| Kraken | `ps3` | Yes | RPCS3's in-game settings pages | Catalogue from `--list-settings` (`config/config.yml`, YAML), in pages |

Reality and Scarab are the model for new work. Each has every setting in its game menu and a
generated catalogue for Arcadia, and has no separate settings window.

## Part 1: the game menu

### Reference code

Copy the layout and behaviour from these, in this order of authority:

1. Coppermine, `ui/xui/popup-menu.cc`, class `RootPopupMenu`: the original.
2. Reality, `src/video/game_menu.cpp` and `.h`: the same menu as a self-contained class that
   knows nothing about windows or controllers. This is the easiest one to port.
3. Scarab, `src/menu.cpp` and `.h`: Reality's design, on OpenGL.

Holly (`core/ui/gui.cpp`, `gui_display_game_menu`) and Titan
(`apps/ymir-sdl3/src/app/app.cpp`) also have it. Each differs slightly from Coppermine (see "Known
differences").

### Opening and closing

- **Open:** the controller's Guide (Xbox) button and Escape, once per press. Holding the key or
  button must not reopen the menu. All five emulators now use these.
- **Extra pad combination for controllers with no usable Guide button:** Reality uses Back + Start;
  Scarab uses Select + Start held for one second.
- **Reserved:** Guide and Escape always belong to the menu. A key-binding capture that sees one
  of them is cancelled, and an older profile that assigns Escape to another action loses it.
- **Close:** B, Guide or Escape closes the menu, or goes back one page from a sub-page. The small
  `x` button next to the title closes it too. Leave the `x` out of controller navigation
  (`ImGuiItemFlags_NoNav`).
- **The game pauses while the menu is open.** The paused picture stays behind the card,
  letterboxed and dimmed with black at alpha 90.

### Layout

One card, centred:

| Element | Value |
|---|---|
| Card width | 720 px × interface scale, never wider than the window minus 16 px |
| Card colour (paper) | `IM_COL32(249, 246, 241, 255)` |
| Text (ink) | `IM_COL32(24, 24, 25, 255)` |
| Accent (blue) | `IM_COL32(15, 35, 173, 255)` |
| Tile border | 1 px, `IM_COL32(179, 174, 165, 255)` |
| Tile hover | `IM_COL32(226, 231, 252, 255)` |
| Focused tile | Blue fill, white text |
| Title | "Game menu", Roboto Condensed 26, `x` button at the right |
| Caption | `ARCADIA / <EMULATOR>` in grey (0.4, 0.4, 0.4), or just `<EMULATOR>` when not started by Arcadia |
| Tile text | Roboto Condensed 34 with Font Awesome 6 icons, two spaces between the icon and the label |
| Tile height | 1.85 × the tile font's line height with spacing |
| Interface scale | The display's DPI ÷ 96, at least 1 |

The fonts are Roboto Condensed, Roboto Medium and Font Awesome 6, as Coppermine ships them. Ship
them in the emulator's `data/fonts`, as Reality does.

### Tiles

Same tiles, same order, same icons in every emulator:

| Row | Left | Right |
|---|---|---|
| 1 (full width) | `ICON_FA_CIRCLE_PLAY` Resume game | |
| 2 | `ICON_FA_DOWNLOAD` Save state | `ICON_FA_CLOCK_ROTATE_LEFT` Load state |
| 3 | `ICON_FA_GAMEPAD` Controllers | `ICON_FA_GEARS` Settings |
| 4 | `ICON_FA_COMPACT_DISC` Change disc | `ICON_FA_CAMERA` Screenshot |
| 5 | `ICON_FA_ARROWS_ROTATE` Restart game | `ICON_FA_FLOPPY_DISK` Manage saves |
| Below a rule (full width) | `ICON_FA_ARROW_LEFT` Return to library | |

- **Keep every tile, even when it doesn't apply.** Grey out a tile the console can't use instead of
  removing it, so the grid never moves. Reality greys out Change disc (cartridges); Scarab enables
  it only for multi-disc games.
- **Footer tile:** no border, blue text. Its label is "Return to library" when Arcadia started the
  emulator, otherwise "Quit <Emulator>". Return to library exits the emulator process; Arcadia
  waits for that exit.
- **Navigation:** D-pad, left stick, arrow keys or mouse. A or Enter chooses. Moving left or right
  across the two columns, and up or down past a greyed-out tile, follows Reality's `move()` rules.
- **When the menu opens,** focus goes to Resume game.

What each tile does:

| Tile | Action |
|---|---|
| Resume game | Close the menu and unpause. |
| Save state | Save to the current slot, close, and show a short notice. |
| Load state | Open a page listing slots 0-9 with their dates; A loads one. |
| Controllers | Open Settings at the controller group. |
| Settings | Open the emulator's settings (Part 2). |
| Change disc | Open the disc picker (multi-disc games, `.m3u`). |
| Screenshot | Save a screenshot and close. |
| Restart game | Reset the console and close. |
| Manage saves | List this game's saves (memory cards or cartridge saves, and save states); A, then A again, deletes one. |
| Return to library | Exit to Arcadia. |

### Knowing Arcadia started it

Arcadia starts every emulator with the console's `args` from `consoles/<id>.json` (for example
`-config_path {data} -logs_path {logs}`) and then `game_args`. Treat "started by Arcadia" as: those
arguments were given and a game was named, as Titan does (`launchedByArcadia` in
`apps/ymir-sdl3/src/main.cpp`). Use it only for the caption and the footer label.

### Structure

Follow Reality's split so the menu can be tested without a window:

- **`MenuInput`** is one frame of input as edges: directions, accept, cancel, menu, page left and
  right, and the captured pad control, key or text.
- **`MenuState`** is what the tiles show: the slot, whether Arcadia started the emulator, and the
  interface scale.
- **`update(input, state, width, height, seconds)`** lays out a frame and returns a `MenuAction`.
- **`draw(...)`** records the frame.

The emulator's own loop carries out the returned action.

## Part 2: settings in the emulator (the Settings tile)

The goal is that every setting lives behind the menu's **Settings** tile, so players never need
a separate settings window and Arcadia doesn't have to embed one.

### Model

Keep one settings registry that owns every setting, the emulator's own and the core's. Scarab's
`src/settings.h` is the template:

```cpp
struct Setting {
    std::string section, key;   // where it is stored
    std::string label, help;    // what the player sees
    std::string page;           // "Video", "Audio", "Controllers", "Port 1 buttons"...
    Kind kind;                  // Bool, Int, Float, String, Choice
    Control control;            // Automatic, Range, PadButton, Key, ReadOnly
    Choices choices;            // value + label pairs
    std::string fallback;       // default
    double min, max, step;
    bool live;                  // applies now, or from the next game
    bool visible;
    std::string value;
};
```

Reality gets the same information from Mupen64Plus's configuration API, plus a small catalogue that
gives the well-known settings a proper label and control.

### Page behaviour

Match Reality and Scarab:

- **Pages:** one per group (Video, Audio, Controllers, Port N buttons, Emulation, Hotkeys, then the
  core's own categories). The title shows "Video (1 of 8)". LB / RB, or Page Up / Page Down,
  change page.
- **Rows:** up and down move. Left and right change a value. A toggles a switch, picks the next
  choice, or starts a button or key capture. Number and text settings take typed input.
- **Each row** shows its description, and whether it applies now or from the next game.
- **Capture:** while waiting for a button or key, plain directions and B or Escape are input, not
  navigation. Guide and Escape always cancel the capture.
- **Saving:** a change is applied straight away if it is live, and written to the settings file
  so Arcadia sees it. Keep entries you don't recognise in the file, and keep comments.

### Settings file

Use one plain-text file in the data folder Arcadia passes, in a format Arcadia already edits:

| Format | Used by | Arcadia's reader |
|---|---|---|
| Mupen64Plus INI (`[Section]`, `Key = value`, `True`/`False`, quoted strings) | Reality, Scarab | `settings_config::iniEntries(..., mupen = true)` |
| INI | Holly (`emu.cfg`) | `iniEntries(..., false)` |
| TOML | Coppermine, Titan | toml++ |

For a new emulator, prefer the Mupen64Plus INI, with sections named `<Area>-<Emulator>`, for
example `Video-Gekko`. Gekko and Broadway currently keep Dolphin's `Config/*.ini`; that format also
works with `iniEntries(..., false)`.

## Part 3: settings in Arcadia (the console's Settings tab)

Arcadia's **Settings** page has one tab per console (`src/ui.cpp`, `settings()`). Each tab shows:

- the install panel;
- **Emulator configuration** (`src/emulator-settings.cpp`, `emulatorSettings()`), made up of:
  - common settings: full screen, volume, video and audio switches, and the controller in each
    port;
  - the full list, filtered by name. Original Xbox has its own pages: General, Input, Display,
    Audio, Network, Snapshots, System and About;
  - a configuration file view for anything else;
- **Open <Emulator> settings**, which embeds the emulator's own window (`src/settings-host.cpp`).
  Hide it once the emulator has every setting in its menu and in the catalogue, with
  `"in_arcadia": true` (today `n64` and `ps1`).

### The settings catalogue

Arcadia reads `assets/<id>-settings.json`, a JSON array with one object per setting:

```json
{"section": "Video-Scarab", "key": "Fullscreen", "kind": "bool", "default": false,
 "choices": [], "title": "Start in full screen", "page": "Display", "group": "",
 "hint": "Open games in full screen. F11 or Alt + Enter switches while playing."}
```

- `kind` is `bool`, `integer`, `number`, `string`, `enum` (one of `choices`) or `array` (TOML).
- `page` and `group` are optional; `title` and `hint` are what players read.
- Entries with `"scope": "game"` belong to the current title. Keep them out of the global editor.
- Other settings found in the file but missing from the catalogue still appear as text.

The emulator should produce the catalogue itself, so it never drifts from the code:

1. Add `--list-settings` to the emulator. It prints the registry as this JSON and exits, with no
   game and no window. Scarab's `Settings::catalogue_json()` does exactly this.
2. In the emulator's release workflow, run it as a start-up test and check the count and a few
   known keys (see the "Start-up test on Windows" step of Scarab's `scarab-release.yml`).
3. Copy the output into Arcadia's `assets/<id>-settings.json`, and add `test -s
   artifact/assets/<id>-settings.json` to `arcadia-release.yml`.

Coppermine's and Holly's catalogues come from `tools/import_settings.py`, which reads their source.
Use that only when an emulator can't print its own.

### What a new console needs in Arcadia

Everything is data in the console's description, `consoles/<id>.json`, under `settings`. README,
"Settings in a console description", lists every field. For a new emulator:

1. **File and format:** `file`, `format`, and `booleans` if its INI writes something other than
   `yes`/`no` (Gekko writes `True`/`False`).
2. **Common settings:** `fullscreen` and `volume` (both required), then any `video` and `audio`
   switches or lists, and `ports`.
3. **Full list:** `catalog`, naming the file copied from `--list-settings` into `assets\`, and add
   `test -s artifact/assets/<file>` to `arcadia-release.yml`.
4. **Remapping:** `remap` with the game buttons. If the emulator keeps its bindings as SDL
   controller names in its settings file, like Reality and Scarab, that is all. Only a new way of
   storing bindings needs code, in `ButtonMapping` (`src/emulator-settings.cpp`).
5. **`in_arcadia`:** set it once the emulator's game menu and the catalogue cover every setting.
6. **README:** the Settings paragraph.

`tests/console-settings.cpp` reads every shipped description; add checks there for the new
console's file and fields.

## Checklist for a new emulator

- [ ] Guide and Escape open the menu (once per press); B, Guide and Escape close it; the game pauses.
- [ ] The card matches the table above: width, colours, fonts, tile height, caption.
- [ ] All nine tiles plus the footer, in order; tiles that don't apply are greyed out, not removed.
- [ ] Return to library exits; the label reads "Quit <Emulator>" when not started by Arcadia.
- [ ] Settings shows every setting on pages; LB / RB change page; captures release on Guide / Escape.
- [ ] Changes are saved to the settings file and unknown entries are kept.
- [ ] `--list-settings` prints the catalogue; CI checks it.
- [ ] The console description has a complete `settings` block, the catalogue and the release check.
- [ ] "Open <Emulator> settings" is hidden once the menu and catalogue cover everything.
- [ ] Tested with an Xbox controller, a keyboard and a mouse, at 100% and 150% display scale.

## Known differences

Leave these as they are, or align them on purpose:

- **Holly:** the card is 734 px wide; the save tile reads "Manage VMU"; a `...` button next to the
  title opens game options; the footer reads "Close game" when a game was opened from Holly's own
  library.
- **Titan:** Material Symbols icons instead of Font Awesome.
- **Gekko and Broadway:** Settings shows curated pages (Video, Audio, Controllers, System,
  Interface) rather than every setting, with **Configure buttons** and **More settings** opening
  Dolphin's own windows. Manage saves deletes save states only; memory card and Wii system saves
  are left to Tools with the game closed.
- **Waternoose:** Guide opens the menu only when held for one second (Back + Start held for one
  second also works), because Xbox 360 games and the dashboard use a Guide press; Escape opens it
  at once. Save state and Load state are always greyed out: the Xbox 360 core has no save states.
  Manage saves lists the game's saved games (for every profile) and deletes them; Change disc is
  enabled only for the dashboard, since games swap discs themselves. Settings come from the cvar
  registry: curated pages (Video, Audio, Controllers, System, Network, Interface), then one page per
  cvar category.
- **Wyvern:** the card uses Roboto rather than Roboto Condensed, from the full-screen interface
  it is drawn in. Load state lists slots 1-10, as the emulator numbers them. Settings and
  Controllers open the emulator's own full-screen settings (every setting, in its own style), and
  closing them returns to the menu. Manage saves lists and deletes save states only; memory cards
  are left to the Memory Cards settings page. Guide or Escape opens the menu; there is no
  Select + Start shortcut. The settings file is `inis/Wyvern.ini`, a plain INI with `true`/`false`,
  and controller bindings are written as `SDL-<port>/<button>` in the `Pad<n>` sections. A key
  can occur multiple times for different devices. Edit only the selected SDL device and keep the
  other inputs. Port 2 starts disconnected. **Settings → Game Properties** opens title-specific
  patches, cheats and overrides, including Game Fixes with advanced settings on. On small displays
  the card scales down to keep the footer visible.
- **Kraken** draws its menu in the game window on a 1280 × 720 canvas that scales with the
  window. It uses Roboto Condensed and Font Awesome. Guide (PS) or Escape pauses the game
  and opens the menu. A confirms. B, Guide and Escape go back one level. LB and RB change
  settings tabs. Guide and Escape cancel binding capture. The menu supports a controller
  or a keyboard mapped as a controller.
  Save state reloads the game from the new state. Load state lists the newest first and
  checks compatibility before closing the running game. Kraken keeps four states by default.
  Settings and Controllers open the in-game pages, with Controllers on the Input tab.
  Saving or leaving the pages updates the changed fields in the active profile. Arcadia
  edits the global `config/config.yml`. An active per-game profile receives its own changes.
  The menu reports when an override can only be changed for the session. Manage saves
  checks each save folder against its metadata before offering deletion. Change disc
  stays disabled.
- **Coppermine:** the Settings tile opens a short list (volume, full screen, display mode, aspect
  ratio, snapshots, **All settings...** and **Exit Coppermine**). **All settings...** opens the full
  main menu instead of pages inside the game menu.
