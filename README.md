# Arcadia

Arcadia is one Windows app for a family of emulators, most with their own
clean-room firmware. Pick a console, install or update its emulator, point
Arcadia at your games and press Play.

| Console   | Emulator   | Repository |
|-----------|------------|------------|
| Xbox      | Coppermine | [Rabiehw1/Original-Xbox](https://github.com/Rabiehw1/Original-Xbox) |
| Dreamcast | Holly      | [Rabiehw1/Holly](https://github.com/Rabiehw1/Holly) |
| Saturn    | Titan      | [Rabiehw1/Titan](https://github.com/Rabiehw1/Titan) |
| Nintendo 64 | Reality  | [Rabiehw1/Reality](https://github.com/Rabiehw1/Reality) |
| PlayStation | Scarab   | [Rabiehw1/Playstation-1](https://github.com/Rabiehw1/Playstation-1) |
| GameCube  | Gekko      | [Rabiehw1/Gamecube-and-Wii](https://github.com/Rabiehw1/Gamecube-and-Wii) |
| Wii       | Broadway   | [Rabiehw1/Gamecube-and-Wii](https://github.com/Rabiehw1/Gamecube-and-Wii) |
| Xbox 360  | Waternoose | [Rabiehw1/Xbox360](https://github.com/Rabiehw1/Xbox360) |
| PlayStation 2 | Wyvern | [Rabiehw1/Wyvern](https://github.com/Rabiehw1/Wyvern) |
| PlayStation 3 | Kraken | [Rabiehw1/Kraken](https://github.com/Rabiehw1/Kraken) |
| Wii U | Espresso | [Rabiehw1/Expresso](https://github.com/Rabiehw1/Expresso) |

Reality needs no BIOS or firmware files: the N64 boots from code on each cartridge. It plays `.z64`, `.n64` and `.v64` games. Its settings cover full screen, vertical sync, internal resolution, the console's video filters, volume, the pak in each of the four controller ports (chosen per game by default, so games with rumble get a Rumble Pak), and button remapping, including the triggers. On a controller, Back + Start returns to Arcadia and Back + LB / RB saves or loads a state.

Scarab starts games with its built-in BIOS (a few games that depend on Sony's BIOS do not start). It plays `.cue`/`.bin`, `.chd`, `.pbp`, `.ccd`, `.toc` and `.m3u` (multi-disc) games. Its settings cover full screen, vertical sync, internal resolution, volume, the controller in each of the two ports (DualShock by default) and button remapping, including Select and the triggers; every core option is also listed. In a game, the Guide button (or Select + Start held for a second) opens the Arcadia game menu.

Gekko (GameCube) and Broadway (Wii) are two apps built from one codebase; one release carries both, and Arcadia installs each on its own. GameCube and Wii games share file types (`.iso`, `.ciso`, `.gcz`, `.rvz`, `.wia`), so Arcadia reads each file's header and lists it under the right console; `.gcm` is GameCube only, `.wbfs` and `.wad` Wii only. Gekko needs no BIOS, firmware or keys. Broadway needs no firmware either, but encrypted Wii discs and WADs need the Wii common key from your own Wii (BootMii's `keys.bin`, or a `keys.txt`, in the `Wii` folder of Broadway's data folder); see the Gekko and Broadway README.

Waternoose plays Xbox 360 `.iso` disc images, extracted games (a folder with `default.xex`, listed under the folder's name) and `.zar` archives. It contains none of Microsoft's keys: games whose executables are already decrypted need nothing, and encrypted ones need your own keys in a `keys.txt` in Waternoose's data folder; see the Waternoose README. The original Xbox and the Xbox 360 both use `.iso`, so Arcadia reads each disc and lists it under the right console. In a game, hold Guide for one second (or Back + Start), or press Escape, to open the Arcadia game menu; Save state and Load state are greyed out, as the Xbox 360 core has none. Waternoose stays offline unless you turn its network on.

Wyvern starts PlayStation 2 games with the bundled Wyvern BIOS, built from OpenPS2BIOS. Some games still need a dump from your own PS2. Put it in `consoles\ps2\data\bios` to give it priority. The bundled BIOS keeps its writable settings in the PS2 data folder across updates.

Wyvern supports `.iso`, `.chd`, `.cso`, `.zso`, `.gz`, `.cue`, `.mdf` and `.elf`. For CUE, keep one binary data track in the same folder, with `INDEX 01 00:00:00` and no gaps. Use CHD for multi-track PS2 discs. Arcadia checks the `BOOT` and `BOOT2` directives in `SYSTEM.CNF` to separate games in shared folders.

Port 1 starts as a DualShock 2. Enable port 2 to play with a second controller. In a game, Guide or Escape opens the Arcadia game menu and cancels input capture. Open **Settings → Game Properties** to change patches or cheats for one title. Enable **Show Advanced Settings** to see Game Fixes.

Kraken, built from RPCS3, has no firmware of its own and contains none of Sony's keys. Before the first game, select **Start without a game** (or **Launch Kraken to install firmware and games** on the VFS page of its settings), install the PS3 system software you downloaded from Sony with *File → Install Firmware*, and put your own `keys.txt` in Kraken's data folder (`consoles\ps3\data`); the Kraken README lists the keys. It plays decrypted disc images (`.iso`) and disc folders, listed by their `PS3_DISC.SFB` under the folder's name. The Xboxes and the PlayStation 3 share `.iso`, so Arcadia reads each disc and lists it under the right console. Arcadia checks the marker signature in both formats. Set up controllers in Kraken’s window. In a game, press Guide (the PS button) or Escape to open the Arcadia game menu. Both buttons go back one level, and LB and RB change settings tabs.

Arcadia edits Kraken’s global profile in `consoles\ps3\data\config\config.yml`. Volume runs from 0 to 200 percent. When a title has its own profile, the game menu saves changes there. Changes to a read-only override last for the current session. Older Kraken builds could save data beside `kraken.exe`. Arcadia keeps those installation folders during updates. If a save is missing, check the previous installation’s `dev_hdd0` and `savestates` folders. Back up both profiles before combining them.

Espresso, built from Cemu, plays Wii U games you dumped from your own console. It ships none of Nintendo's firmware, keys or games. Decrypted games need no keys: `.wua` archives, `.rpx` programs, `.wuhb` homebrew and extracted game folders (with `code`, `content` and `meta` inside), which Arcadia lists once under the title in `meta/meta.xml`. Encrypted disc images (`.wud`, `.wux`) need your own keys in Espresso's data folder (`consoles\wiiu\data`): the disc keys in `keys.txt` and the common key in `console_keys.txt`; the Espresso README lists the names. Without them Espresso names the missing key and doesn't start the game. Set up controllers, accounts and graphic packs with **Launch Espresso for controller mapping** on the Controllers page of its settings, or in a game: press Guide or Escape to open the Arcadia game menu. The game and its sound pause; Save state and Load state are greyed out, as Espresso has no save states yet. **Video → GamePad screen** hides the GamePad picture, shows it beside the TV picture or swaps the two.

Arcadia edits Espresso's `consoles\wiiu\data\settings.xml`. Volume is the TV volume, 0 to 100 percent.

Titan's clean-room Saturn firmware is still being written. Until it is ready, Titan installs and starts, but it needs a Saturn IPL (BIOS) ROM to boot games.

Each emulator stays its own project, with its own repository, releases and
history. Arcadia only downloads them, starts them and reads what they report
back. It never links to emulator code, so an emulator crash can't take
Arcadia down.

## Using it

On Windows, Arcadia checks its own release at startup. When an update is available it verifies the package, installs it in place and reopens automatically. The sidebar **Check for updates** button runs the same update immediately. Emulator updates remain available in each console's Settings tab.

**How self-updates are checked.** Arcadia reads the release manifest (version, platform, package name, size and SHA-256) from the latest GitHub release over HTTPS. Release signatures are neither required nor checked, for Arcadia's own updates or for the Helios streaming package. The package is size-limited while downloading and checked against the manifest's size and SHA-256 before it is unpacked. The old files are kept until the new `arcadia.exe` reports that it started; if it doesn't within a minute, or the update is interrupted (Arcadia closed, power lost), the previous version is put back the next time Arcadia starts. If the `ARCADIA_SIGNING_KEY` secret is set in the repository's `release` environment, the workflow still publishes `manifest.json.sig` beside the manifest, but Arcadia ignores it.

**Interrupted update.** Start Arcadia again to recover. Automatic replacement of a running executable requires hard links and extended rename support (modern Windows on local NTFS). Arcadia keeps a backup link and swaps the executable name in one operation, including during rollback. If the filesystem refuses this operation, the update stops. If recovery reports an error, keep the journal and backup folder intact, close other copies of Arcadia, check directory permissions and restart.

1. Download `arcadia-<version>-windows-x86_64.zip` from the latest release
   and unzip it anywhere.
2. Run `arcadia.exe`, open **Settings**, select a console and press **Install**.
3. Open **Game folders** and add the folders that hold your games. Select **All games** or a console in the sidebar, choose a title and press **Play**.

Search in the library header or filter by console in the sidebar. The toolbar shows the game count and switches between the list and cover grid. **Sort by** and the list headings order games by title, console, release year, or last played. Arcadia remembers the view and sort order. It records the date when a game launches successfully. Older library entries show a dash until a launch date is available.

The bookmark beside **Play** saves the selected game to **Bookmarks** in the sidebar. Open **···** for disc information or to choose and reset the thumbnail and detail image independently. Arcadia reads your images in place. A sibling image such as `Game.cover.jpg` beside `Game.iso` can also supply the detail image. A shared pair of Arcadia placeholders fills empty artwork slots.

**Box art.** After each scan, Arcadia downloads covers for the games in your folders from [libretro-thumbnails](https://github.com/libretro-thumbnails/libretro-thumbnails), the box-art collection RetroArch uses. It matches each game by its catalog title, the disc's own title and the file name, and prefers the region in the file name. The list of available covers is fetched once a week. Covers are saved in `consoles/<console>/covers` (title screens in `covers/titles`), so updates keep them. Arcadia also downloads each game's title screen, when libretro has one, and shows it in the game details panel. Thumbnails come from your chosen image first, then the downloaded cover, then the game's own title image. The details panel uses your chosen image, then a `.cover` file beside the game, then the title screen, then the box art. Turn downloads off under **Game folders**. Art belongs to each game's publisher; Arcadia fetches it on your machine and doesn't redistribute it.

Xbox discs name themselves. Arcadia reads the title and title ID from each disc's `default.xbe`, for `.xiso` files and full disc images, also when they are compressed as CHD (`chdman createdvd`), and uses the game's own title image when you haven't chosen a thumbnail. Copies of the same game appear once. The `.xiso` is preferred, because some games (Broken Sword: The Sleeping Dragon, for one) pass their disc check only from it. Other copies are listed under **··· → Disc information**, where each can be played. Disc details are cached in `consoles/xbox/disc-titles.json` and refresh when a file changes.

Arcadia checks every game across all ten consoles on startup and during scans, including games already in your library. It ships with an offline catalog and automatically downloads a shared catalog from Arcadia on first launch and when the cache is at least 24 hours old or predates the bundled catalog. Downloads run independently of artwork settings and send no game names or paths. Arcadia keeps the last valid download in `metadata/games.json`. Coverage varies by title. Arcadia matches titles and regional aliases within each console, and preserves disc numbers and local version suffixes. A general release year is labeled **First release** when a console-specific date is unavailable. Missing fields show a dash.

For a homebrew game, an unmatched filename, or a correction, put a UTF-8 file such as `Game.arcadia.json` beside `Game.iso` and rescan the game folder. Each field is optional. For example:

```json
{"title":"My Game","year":2026,"developer":"My Studio","genre":"Puzzle","players":"1","description":"A tile puzzle for Dreamcast."}
```

The sidecar also accepts `publisher`. Asset credits and the catalog source are in [SOURCES.md](assets/SOURCES.md).

New emulator profiles start games in fullscreen. Arcadia keeps existing profiles unchanged. To change an existing profile, set **Start in fullscreen** under **Video** and save.

On Windows, updated emulator builds render **Power On** for four seconds and their own opening for five seconds while the game boots. Start, A or Escape skips the opening. Release the button before gameplay. Slow boots can outlast the sequence.

The game window presents both scenes. The installed movies supply their original sound and a fallback picture for systems that cannot initialize the renderer or meet its startup performance check. Set `ARCADIA_FORCE_VIDEO=1` before starting Arcadia to use the original videos. The existing `data/arcadia-startup-v1` marker still selects emulator playback. Older builds without the marker use launcher playback. See [renderer notes](tools/opening-renderer/README.md) and [Windows checks](tests/power-on.md).

Under **Settings**, select a console and open its emulator configuration. Original Xbox settings are grouped into General, Input, Display, Audio, Network, Snapshots, System and About: filter a page, change settings across pages and select **Save changes** once. For Dreamcast, Saturn, Nintendo 64 and PlayStation, filter by name and select a setting to edit; the PlayStation list covers Scarab's own settings and every core option. For GameCube and Wii, Arcadia shows the settings Gekko and Broadway keep in `Config/Gekko.ini` (start in fullscreen, volume, the GameCube controller ports and the full list from their catalogues); graphics, Wii Remote and Wii system settings are in the emulators' game menu and settings window. For Xbox 360, Arcadia shows every Waternoose setting from its catalogue (the same settings as its game menu), with full screen, volume, aspect ratio, VSync and widescreen up front. For PlayStation 2, Arcadia edits the global options from Wyvern's catalogue in `inis/Wyvern.ini`, with full screen, volume, aspect ratio, internal resolution and VSync up front. For PlayStation 3, Arcadia groups the global settings from Kraken’s catalogue into pages (Video, Audio, Core, System, Input/Output, Savestate, Net, VFS, Miscellaneous), with full screen, volume, renderer, internal resolution, aspect ratio and vertical sync up front. For example, select **Xbox memory (MiB)** to switch between 64 and 128 MiB, or turn off **Fast disc loading** (Original Xbox → System) to have Coppermine read discs at a real DVD drive's speed. Arcadia reads and writes the profile used by **Play**. The configuration file editor also accepts advanced settings. If another program edits the file, reload before saving.

To add the shared game menu and settings to an emulator, see [Building the Arcadia game menu and emulator settings](docs/game-menu-and-settings.md).
For every new console, follow [the Helios TV integration and validation process](docs/helios-emulator-integration.md).

On Windows, **All emulator settings and controller bindings** opens the installed emulator inside Arcadia. Choose **Settings** in the embedded emulator for device detection, controller mapping and version-specific options. Apply the settings and select **Return to Arcadia**. Game launches still use their own window.

Arcadia keeps its settings and emulator installs in its own folder, beside `arcadia.exe`. Each console's files go in a subfolder of `consoles`, next to that console's description.

```
Arcadia\
  arcadia.exe
  arcadia.json            game folders and last game, per console
  consoles\<id>.json      the console description, shipped with Arcadia
  consoles\<id>\
    state.json            installed version and the one before it
    install-<random id>\  unpacked emulator release
    data\                 the emulator's config and saves
    logs\                 <emulator>.log, last-session.json
```

Arcadia 0.1.14 and earlier kept these files in `%LOCALAPPDATA%\Arcadia`. The first start of a newer Arcadia moves them into its own folder. It copies everything first, even to another drive, and deletes the old folder only once every file is in place. If a file was already in Arcadia's folder, the old folder is kept and renamed `Arcadia (not moved)`. If Arcadia's folder can't be written, as in Program Files, Arcadia keeps using `%LOCALAPPDATA%\Arcadia`.

Coppermine keeps its save disk and EEPROM in its own folder, `%APPDATA%\coppermine\coppermine`, not in `consoles\xbox\data`.

**Go back to previous version** swaps to the release installed before the
current one, which Arcadia always keeps.

## Adding a console

A console is one JSON file in `consoles/`, shipped next to `arcadia.exe`:

```json
{
  "schema": 1,
  "id": "dreamcast",
  "name": "Dreamcast",
  "emulator": "Holly",
  "description": "Sega Dreamcast, with Holly.",
  "thumbnails": "Sega - Dreamcast",
  "repo": "Rabiehw1/Holly",
  "package": "windows-x86_64",
  "exe": "holly.exe",
  "extensions": [".gdi", ".chd", ".cdi", ".cue"],
  "args": ["-config_path", "{data}", "-logs_path", "{logs}"],
  "game_args": ["{game}"],
  "initial_files": {}
}
```

| Field | Meaning |
|-------|---------|
| `id` | Folder name under `consoles\`; no slashes, dots or colons |
| `repo` | GitHub repository whose releases carry a `manifest.json` |
| `package` | Key in the manifest's `assets` to install |
| `package_avx2` | Optional key of a faster build for processors with AVX2, such as `windows-x86_64-avx2`. Arcadia installs it when the release has it and the processor supports AVX2, and the standard `package` otherwise |
| `exe` | Path of the emulator inside the unpacked package |
| `extensions` | Files the library lists as games |
| `args` | Always passed |
| `game_args` | Added after `args` when a game is chosen |
| `tv_fullscreen_args` | Optional launch-only fullscreen flags inserted before the game arguments during TV play. Leave out until the emulator supports a temporary override. |
| `initial_files` | Files written into `{data}` once, if missing |
| `thumbnails` | Optional libretro-thumbnails system folder for box art, such as `Sega - Dreamcast` |

Arguments may use `{data}`, `{logs}`, `{game}` and `{install}`. The emulator
starts with its install folder as the working directory.

### Settings in a console description

An optional `settings` block gives the console an **Emulator configuration** section in Arcadia's
Settings. Arcadia needs no code changes for it unless the emulator stores controller bindings in a
new way. The shipped `consoles/*.json` files are complete examples; `gamecube.json` is the smallest.

```json
"settings": {
  "file": "Config/Gekko.ini",
  "format": "ini",
  "booleans": ["True", "False"],
  "fullscreen": {"section": "Display", "key": "Fullscreen", "kind": "bool", "default": "False"},
  "volume": {"section": "DSP", "key": "Volume", "kind": "integer", "default": 100, "scale": 100}
}
```

| Field | Meaning |
|-------|---------|
| `file` | The emulator's settings file, inside `{data}` |
| `format` | `toml`, `ini`, `mupen-ini` (Mupen64Plus conventions: `True`/`False`, quoted strings), `yaml` (nested maps, as Kraken's `config.yml`; a setting's section is its map path joined with ` / `, for example `Video / Vulkan`) or `xml` (nested elements, as Espresso's `settings.xml`; a setting's section is its element path joined with `/`, for example `content/Graphic`, and a key starting with `@` is an attribute) |
| `booleans` | For `ini`: the words the emulator writes for on and off. Default `yes`, `no` |
| `catalog` | File in `assets\` listing every setting (see below); without it, the list shows what the file holds |
| `first` | `section.key` selected first in the full list |
| `in_arcadia` | `true` when Arcadia and the emulator's game menu cover every setting: hides **Open \<emulator\> settings** and **Start without a game** |
| `fullscreen`, `volume` | Required. `volume.scale` is the stored value for 100% (`1` or `100`); `volume.label` renames the slider |
| `video`, `audio` | Switches (`"kind": "bool"`) and lists (`choices` with matching `labels`) shown under Video and Audio |
| `ports` | One template for every controller port: `count`, `section`, `key`, `title`, `choices`, `labels`, and `default` or per-port `defaults`. `{n}` becomes the port number, `{index}` the port number minus one, `{letter}` A, B... `heading` renames the section |
| `labels` | Names for settings in the full list, by `section.key` |
| `choice_labels` | Names for a setting's values, by `section.key`, then value |
| `check_file_choices` | `mupen-ini` settings whose value is checked against its choices when the file is edited directly |
| `pages` | Show the full list as pages: `list` (page names, from each catalogue entry's `page`), `group_order`, `actions` (a page's launch button; `{emulator}` is replaced), and `about` (`log` and the `lines` of it to show) |
| `remap` | **Remap buttons**: `storage` (`sdl-names`, `wyvern`, `coppermine`, `titan` or `holly`), `ports`, `actions` (`label`, `key`, and `default` as an SDL controller name such as `a` or `lefttrigger`), `note`, and for `sdl-names` and `wyvern` the `section` (with `{n}`) and `back_is_game_button` |

A setting is `{"section", "key", "kind", "default", "title"}`, with `choices` and `labels` for lists.
The catalogue in `assets\` is a JSON array of settings that may also carry `page`, `group` and
`hint`. Numeric settings can include inclusive `min` and `max` bounds. Emulators can print the
catalogue themselves with `--list-settings`.

## What an emulator must do

These are the conventions Coppermine, Holly, Titan, Reality, Scarab, Gekko, Broadway, Waternoose, Wyvern, Kraken and Espresso share. A new emulator needs
all of them before it gets a console file.

**Releases.** Every push to the default branch (`master` or `main`) is a release tagged `v<series>.<n>`
(series in `.github/release-series`). Each release has a `manifest.json`:

```json
{
  "schema": 1,
  "name": "Holly",
  "console": "dreamcast",
  "version": "0.1.4",
  "tag": "v0.1.4",
  "commit": "…",
  "published": "2026-12-02T10:00:00Z",
  "release_url": "https://github.com/…/releases/tag/v0.1.4",
  "assets": {
    "windows-x86_64": { "name": "…zip", "url": "…", "size": 123, "sha256": "…" }
  }
}
```

Arcadia checks the tag, that the download URL is the repository's own release URL, the size and the SHA-256 before it unpacks
anything, and refuses zip entries that would land outside the install folder.

**Command line.** `-config_path <path>` sets where the emulator keeps its
settings and saves; `-logs_path <dir>` sets where it writes logs.

**Logs.** The emulator writes `<name>.log` in the logs folder, keeping the
previous one as `<name>.prev.log`, and keeps `last-session.json` up to date:

```json
{
  "schema": 1,
  "version": "0.1.4",
  "commit": "…",
  "pid": 1234,
  "started": "…",
  "ended": "…",
  "state": "running | exited | failed | crashed",
  "detail": "",
  "game": "…",
  "log": "…"
}
```

Arcadia shows the last session under each console, so a crash is visible
without opening a log.

## Building

CMake 3.20 or later and a C++17 compiler. SDL2, Dear ImGui, nlohmann/json,
toml++, yaml-cpp and libchdr (with the miniz it bundles) are fetched at configure time.

```
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

On Windows, use a Visual Studio x64 developer prompt; the result is a single
`arcadia.exe` with no runtime to install. Linux builds also need libcurl and
OpenGL development packages and are for development only.

`arcadia --screenshot shot.bmp` saves frame 30 and exits, for UI tests.
`ctest` runs the configuration, download-limit and self-update tests.

`third_party/monocypher` is Monocypher 4.0.2 (BSD-2-Clause or CC0), used by the release-signature tests. Arcadia itself does not check release signatures.

## Licence

GPL-2.0-or-later, the same as Holly. See `LICENSE`.

## Credits

Coppermine builds on xemu and QEMU, Holly on Flycast and reicast, Titan on Ymir,
Gekko and Broadway on Dolphin, Waternoose on Xenia Edge, Xenia Canary and Xenia, Wyvern on PCSX2 and OpenPS2BIOS, Kraken on RPCS3, and Espresso on Cemu. Reality uses Mupen64Plus, ParaLLEl-RDP and
cxd4. Scarab uses Beetle PSX HW (Mednafen) and OpenBIOS from PCSX-Redux.
Optional box art comes from libretro-thumbnails.

## Mosaic on Windows

Open Settings, choose **SNES**, then select **Install from folder**.
Choose a trusted build folder containing mosaic.exe and its required runtime DLLs.
Add the cartridge folder to the Super Nintendo library and choose Play.
**Update from folder** installs another local build. **Go back** switches
to the previous build. Arcadia verifies the copy and preserves the data
and logs across updates. Copy verification does not authenticate the publisher.

The local profile ships separately from catalog-backed systems and uses
filenames when offline metadata is unavailable. Windows builds include
the profile without enabling network downloads for Mosaic.

### Developer preview

The Super Nintendo descriptor discovers .sfc and .smc cartridges. Mosaic is
a standalone external executable. Its SDK, sources, runtime files and games
are excluded from the launcher repository and launcher releases.

Two optional console fields default to false. Set `local_only` to exclude a
development console from release checks and package downloads. Set
`requires_game` to hide settings-only and empty launches. Local builds
retain the normal data, logs, process monitoring and previous-install slots.

To stage a locally owned Windows build, configure the launcher with
`ARCADIA_ISOLATED_PREVIEW=ON` in a dedicated single-configuration build
folder. Run tools/stage-mosaic.ps1 with -Build pointing at that folder,
-Executable pointing at the local mosaic.exe and -Tag naming its revision.
-Games seeds the SNES library only for a fresh preview. -RuntimeDirectory
optionally supplies the build machine's MinGW DLLs for local testing.
Never redistribute the resulting preview folder. No public Mosaic release
or automated update endpoint is configured.

The mosaic-launch-contract CTest validates the descriptor without the
emulator. To exercise the child process locally, pass the install directory
and an authorized cartridge path to arcadia-mosaic-tests.exe. This runs
120 frames and checks the session PID and exit status. Fullscreen arguments
are separate from desktop launches. Helios controller and menu certification
remain open.

### SNES settings

A compatible Mosaic desktop build reads consoles/snes/data/mosaic.ini
on launch. Settings → SNES exposes Recovery, State slots, Controllers,
Pause menu, Speed, Display, Rewind and Audio. Save changes applies edits
across pages. Reset page stages default values for only the current page.
Earlier executable versions can ignore the profile. The direct option in
settings.pages opens the page editor without a second Advanced section.
The display preview illustrates a 1920 × 1080 screen. Live input uses
Windows XInput port numbers and reflects unsaved mapping choices.
