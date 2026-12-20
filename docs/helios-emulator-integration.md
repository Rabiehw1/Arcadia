# Bringing an emulator to Helios on Windows

Use this process for every new Arcadia emulator and every additional console served by a shared engine. Gekko and Broadway share a binary build. Test their GameCube and Wii profiles separately. Keep the operating launcher and its saves separate from validation.

## Ownership

| Component | Owns |
| --- | --- |
| Helios | Moonlight pairing, capture, encoding and virtual controllers. The per-controller one-second Back + Start hold produces one Guide pulse. |
| Arcadia | TV launcher focus, game selection, process creation, the opening cover, stream state, disconnect delivery and return to the library. |
| Emulator | Borderless game surface, native Guide handling, pausing guest execution, settings, controller discovery while paused and explicit Resume. |

Read [the menu guide](game-menu-and-settings.md) before integrating. Preserve the existing Guide menu, the full native settings behind it and the established universal controls in the launcher.

## 1. Declare the launch

1. Add the normal console descriptor and validate `args`, `game_args`, profile location, logs, media, settings and the packaged executable. The PID returned by Arcadia must own the menu event. If a bootstrapper spawns the actual emulator, establish a verified child PID handoff before enabling TV support.
2. Arcadia's Windows launcher constructs a private Unicode environment for the game process. `ARCADIA_TV_SESSION=1` means a game launched from a TV session. Never put this in system environment variables or saved settings. Arcadia removes inherited copies for desktop and settings launches. Treat it as a presentation hint only.
3. Prefer the shared receiver below. If the frontend already accepts a transient fullscreen argument, `tv_fullscreen_args` may supply it before the game arguments. Reality uses `--fullscreen` and has its own compatible receiver. Do not use an argument that writes through to the desktop profile.
4. Honor the opening contract. A build that understands the delegated opening ships `data/arcadia-startup-v1`. Use the same window from the beginning of Power On through the console animation and first game frame. A legacy build without that marker uses Arcadia's opening.

### Publish the running game

Use the existing TV launch path. The launcher publishes the live direct child PID and rate on the SDL library window via `Arcadia.TV.Game.v1` and `Arcadia.TV.Rate.v1`. A minimized library is valid. The host checks the selected launcher path, Windows session, owner, process age and parent. Use a direct child with its audio output in that process tree. Independent audio helpers outside it will be silent. No game paths, audio device names or RPC commands belong in window properties. Clear both properties on return or shutdown.

Provide rate information in `gameRate` and update the tests with native media samples or synthetic headers. Use 5000 for 50 Hz and 5994 for 60000/1001. Explicit 50/60 tags take priority. The N64 adapter reads a recognized cartridge's country byte in each byte order. The fallback recognizes complete region tags. HD systems with selectable output modes must avoid guessing a rate from region alone. Check uncertain titles against the emulator's true presentation mode and keep zero for unknown timing. The host caps its capture rate at the negotiated client limit. It leaves the physical monitor and TV settings alone.

Run `tools/test-tv-handoff.ps1` from the Arcadia checkout after building both Windows test executables. It checks the real window properties, direct child validation, rate changes and cleanup without opening a visible window. Helios provides `helios/test-tv-game.cpp` and its audio test instructions in `helios/WINDOWS-CHECKS.md`.

## 2. Add the receiver

The reference implementation is [tools/arcadia_tv.h](../tools/arcadia_tv.h). The adapter is self-contained C++ and compiles to inactive functions outside Windows. For an emulator written in another language, implement the event contract below using its native APIs.

* Add a local checkout name and header destination to `TARGETS` in [sync-tv-adapters.py](../tools/sync-tv-adapters.py). Add any required repository notice to `NOTICES`. Keep the source notice and license. Commit the generated header into the emulator so standalone builds have no dependency on a sibling repo.
* From the Arcadia source directory, run these commands with Python 3.10 or later. The default invocation checks for drift and never writes. Omit `--only` to check all registered checkouts.

```powershell
py tools/sync-tv-adapters.py C:\src --only Holly --write
py tools/sync-tv-adapters.py C:\src --only Holly
```

* Read `arcadia_tv::active()` before the first render surface is created. Select desktop-sized borderless fullscreen and suppress exclusive display switching for the session. Keep window size, position, fullscreen, aspect, user bindings and per-game overrides intact on disk. Check after an unrelated settings save and a desktop relaunch.
* Poll on the owner of the native menu, including paused frames and when no controller is present. Never block a render or input thread waiting for a disconnect. Adapt this example to the native pause lifecycle.

```cpp
const bool already_open = game_menu_visible() || in_nested_game_settings();
const bool can_open = title_ready() && !opening_active() && !transition_busy();
if (arcadia_tv::take_pause(already_open || can_open) && !already_open)
    open_game_menu_and_pause();
```

* The receiver uses the session-local, auto-reset event `Local\Arcadia.GameMenu.Pause.v1.<decimal game PID>`. The game owns the handle. Arcadia opens it with event-modify access and signals once per observed loss, retrying while the same game is starting. Reconnect cancels an undelivered request. A signal already accepted during startup remains pending until the first safe frame.
* Drain repeat signals inside the menu and Settings. Never simulate Escape, toggle a menu, replace a settings page or resume on reconnection. Pause through the normal native path. If the game was already paused independently, preserve that pause owner.
* Keep polling virtual controllers through a pause and a reconnect. Hold player slots steady when another controller disconnects. Route Guide to the same existing menu. Helios suppresses the held pair and emits one Guide edge, so avoid a second independent TV shortcut timer. Verify the native physical shortcut separately if there is one.
* Close via the same Return to library path as a local game. The emulator must release its window and inputs. Arcadia restores focus and returns to its previous desktop bounds at session end.

## 3. Build without publishing

Use local builds or an authorized build-only branch. Inspect every push trigger before uploading. Keep build-only workflow changes in a separate commit, keep credentials read-only and exclude release, tag, signing and publishing jobs. Verify the artifact belongs to the reviewed commit and check its SHA-256 digest. Stage the same package layout the launcher expects, including firmware and opening resources. Never upload games, firmware from a user profile, configuration, keys or test saves. Verify the executable hash before selecting a new launcher in Helios. Keep the prior pinned preview available for rollback.

Run `py tools/check-tv-preview.py cmake-build-tv` against the staged library. It checks the launcher, console descriptors, installation IDs, Windows images and receiver strings, reports which component owns playback and prints hashes. For partial staging, add `--only gamecube --only wii`. When a receiver lives in a plugin, add its local path to `RECEIVERS`. This is a static check for stale packages. It cannot confirm runtime behavior or replace verification of the original build artifact digest.

## 4. Run the Windows checks

Configure the Windows launcher build with `BUILD_TESTING=ON`. Build both the launcher and tests. Run the full suite, then the isolated game check with a local copy of a game. This example assumes the new preview is in `cmake-build-tv` and contains a bookmark for the selected console.

```powershell
cmake --build cmake-build-win
ctest --test-dir cmake-build-win --output-on-failure
$root = Resolve-Path ./cmake-build-tv
$game = (Get-Content "$root/arcadia.json" -Raw | ConvertFrom-Json).last_game.gamecube
$case = @{
    PreviewRoot = $root
    Console = 'gamecube'
    Game = $game
    Sender = './cmake-build-win/arcadia-tv-tests.exe'
}
./tools/test-tv-emulator.ps1 @case -CheckReturn
./tools/test-tv-emulator.ps1 @case -DuringOpening -Visible -WarmupSeconds 15 -CheckReturn
```

Use PowerShell 7. Run one emulator at a time. The test creates a fresh profile and logs under the printed temporary directory. Some frontends can still show a window when asked to start hidden. Reserve the display for visible testing. The script measures window geometry, requests two disconnects and closes only the process it started. A forced cleanup is not a passing library return. The optional capture arguments accept a trusted window-only recorder with arguments `output-base seconds hwnd pid` that writes a BGRA frame and a `.frames` width/height header, and an FFmpeg executable. Manual inspection is sufficient without a recorder.

Use `-CheckReturn` only after checking the menu order. The harness sends two Down presses to the test PID, sends a repeated pause, finishes navigating down and presses Enter. It expects a normal exit and directs messages only to the game process. Set `-ReturnSteps 5` for a six-row menu such as Wyvern. The default is four steps. For a frontend that routes keyboard input to a child surface, use `-RenderPanel` to select the largest visible child in the same process. For example, a fresh Waternoose profile with Save enabled and Load disabled uses `-RenderPanel -ReturnSteps 3`. Check the enabled rows before choosing a count. Add `-CheckResume` to send Enter on Resume, wait, then request a fresh pause before testing repeat behavior. Verify an actual game clock change separately. The test checks for a borderless window on the primary display and rejects an enabled fullscreen preference written to its initially windowed profile. Coppermine can save its own before and after frames without a visible window. Never run this check on a personal profile. A clean exit verifies that the emulator closed. Check library focus separately with the real launcher.

The sender returns zero for delivery. The harness also checks that the auto-reset event has been consumed. A pending signal fails the test and is cleared only in that failed test process. This alone cannot prove that the guest actually paused. Compare the first and second menu pictures, verify a stable game clock or frame counter, then confirm that explicit Resume advances it. Check the opening, keyboard and pad input, both ports, native settings persistence and the normal return separately.

### Check which controller reaches the game

Connect a local pad first, then connect Moonlight. With the local pad idle, press and release Down three times and Up three times in the TV library. Observe the button transitions on each Windows XInput user index. Match the active device to the SDL GUID using the device path or the vendor, product and revision when unique. If devices share a GUID, use live input events to distinguish them. Never assume that TV player one, XInput user zero, SDL joystick zero and guest port one identify the same device. A Guide shortcut can listen to all devices even if the menu and game only read port one.

For a preview with explicit bindings, run the read-only check below with the observed Windows index and SDL GUID. Use Python 3.11 or later. Exit the game first so its log is closed. Use fresh logs from the same connection and controller order. Add `--only dreamcast`, `--only saturn`, `--only xbox` or `--only gamecube` to narrow the check.

```powershell
py tools/check-tv-controller.py cmake-build-tv --xinput $tvIndex --guid $tvGuid
```

| Emulator | Verify player one |
| --- | --- |
| Holly | Match the SDL unique ID to the saved Maple assignment. The port in the initial open message precedes the saved override. |
| Titan | Match the added gamepad index to the suffix of the first control pad's Start, face and directional bindings. |
| Coppermine | Check the SDL GUID for port one. Two devices can share a display name. |
| Gekko | Check the GameCube pad device and its button and stick bindings. The default keyboard profile may choose the first eligible gamepad at runtime. |

A match verifies the saved route only. Test menu movement, Resume, Start, an action button and gameplay movement separately on the TV. Confirm the local pad does not drive player one. Repeat after returning to the library, after reconnecting in reverse order and with the TV pad alone. A saved numeric index may change. Keep temporary routing confined to the isolated preview. For a new adapter, resolve the TV controller at runtime, preserve guest port ownership through reconnect and test that a desktop launch still honors the original preferences.

## 5. Record acceptance

Use [the live TV checklist](helios-tv-checks.md). For each console record the build SHA, game, region, date, baseline desktop preference, controller layout, entry path, display mode, guest clock before and after disconnect, repeated request, explicit Resume, restored focus, audio scope and negotiated rate. Mark missing media or unsupported host capabilities explicitly. A hosted Windows build, a local Windows run and a physical Moonlight pass are three distinct results.

For a failed check, keep the candidate in the test folder. Reproduce from a fresh profile, fix the responsible layer, rerun the failing check and run a desktop control case. Recheck every console sharing a changed component. Publish only after approval and the agreed device checks.
