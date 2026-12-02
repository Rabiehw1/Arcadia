# Arcadia

Arcadia is one Windows app for a family of emulators, each with its own
clean-room firmware. Pick a console, install or update its emulator, point
Arcadia at your games and press Play.

| Console   | Emulator   | Repository |
|-----------|------------|------------|
| Xbox      | Coppermine | [Rabiehw1/Original-Xbox](https://github.com/Rabiehw1/Original-Xbox) |
| Dreamcast | Holly      | [Rabiehw1/Holly](https://github.com/Rabiehw1/Holly) |

Each emulator stays its own project, with its own repository, releases and
history. Arcadia only downloads them, starts them and reads what they report
back. It never links to emulator code, so an emulator crash can't take
Arcadia down.

## Using it

1. Download `arcadia-<version>-windows-x86_64.zip` from the latest release
   and unzip it anywhere.
2. Run `arcadia.exe`, open **Settings**, select a console and press **Install**.
3. Open **Game folders** and add the folders that hold your games. Select **All games** or a console in the sidebar, choose a title and press **Play**.

The library can be searched by title and sorted by title or console. Arcadia ships a portrait thumbnail and a landscape detail placeholder shared by all games. Select a game and open **Images** beside **Play** to choose or reset either image independently. Files are read in place. A sibling image such as `Game.cover.jpg` beside `Game.iso` can also supply the detail image.

Arcadia keeps its settings and emulator installs under `%LOCALAPPDATA%\Arcadia`:

```
Arcadia\
  arcadia.json            game folders and last game, per console
  consoles\<id>\
    state.json            installed version and the one before it
    install-<random id>\  unpacked emulator release
    data\                 the emulator's config and saves
    logs\                 <emulator>.log, last-session.json
```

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
  "description": "Sega Dreamcast, with Holly (based on Flycast).",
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
| `exe` | Path of the emulator inside the unpacked package |
| `extensions` | Files the library lists as games |
| `args` | Always passed |
| `game_args` | Added after `args` when a game is chosen |
| `initial_files` | Files written into `{data}` once, if missing |

Arguments may use `{data}`, `{logs}`, `{game}` and `{install}`. The emulator
starts with its install folder as the working directory.

## What an emulator must do

These are the conventions Coppermine and Holly share. A new emulator needs
all of them before it gets a console file.

**Releases.** Every push to `master` is a release tagged `v<series>.<n>`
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

CMake 3.20 or later and a C++17 compiler. SDL2, Dear ImGui, nlohmann/json
and miniz are fetched at configure time.

```
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

On Windows, use a Visual Studio x64 developer prompt; the result is a single
`arcadia.exe` with no runtime to install. Linux builds also need libcurl and
OpenGL development packages and are for development only.

`arcadia --screenshot shot.bmp` saves frame 30 and exits, for UI tests.

## Licence

GPL-2.0-or-later, the same as Holly. See `LICENSE`.
