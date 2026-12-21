## Real-time renderer

Check all ten systems with matching builds. Capture Windows debug output for the emulator process and confirm `Arcadia Power On: real-time renderer active`. Check the static and lettering crackles with loopback audio, the cut at frame 120, the final fade at frame 269 and the first game frame. Compare against a second launch with `ARCADIA_FORCE_VIDEO=1`. Remove the variable after the check. In a disposable install, truncate one texture bank and verify movie fallback without duplicate audio. Repeat skip and controller-release checks in both modes, including during cold shader compilation. Confirm that the existing boot events still overlap the opening on a real game. For Waternoose check the emulator log for the opening and completion events and capture the actual window. It uses its own log format.

## Native console sequence

Use a matching emulator build with the startup marker. Run check-power-on.ps1 for
xbox, saturn, dreamcast, ps1, n64, gamecube, wii, ps2 and ps3. Expect 4 seconds of Power On
and 5 seconds of the matching console in the same window. Check the cut at 4s,
the final fade, game audio and input using a display and speaker recording.
Test Start and A separately. Hold the button at launch, release it and press it again during each segment on separate runs. Repeat with Esc.
With the console MP4 removed the original 4s film should
play alone. Older builds ignore the extra assets. Update the timings below to
9s when checking the full sequence.

# Power On launch regression check

Run this on Windows when changing the launcher, controller polling, emulator startup, or media packaging. Use an isolated library and local media. Exercise each selected system individually.

1. Set the emulator to fullscreen. Record the monitor with speaker loopback and sample which process owns the center and bottom edge of the screen. A window-only recording can miss desktop flashes.
2. Click Play. Compare the four-second opening and sound with `assets/branding/power-on.mp4`. Check the handoff frame by frame for desktop, taskbar, helper console, or library exposure. Include a fullscreen run where the game changes display resolution and one where it briefly opens a smaller window.
3. Run this check with Start and again with A. Hold the button through launch. The sting should continue until its natural end. Repeat, releasing the button and pressing it again during playback. Hold through the cut to black. The emulator should wait for release. Check that the game receives no launch or skip press. Repeat with Escape for the skip.
4. For legacy installs without the marker, check `consoles/<id>/logs/power-on.log` against the recording. Times are Windows uptime in milliseconds. Expect one film start, one end or skip, audio closed, controls released, one emulator process start, visibility for the same PID, then cover removal. Confirm speaker output from the sting ends before game startup. Verify that exiting the game restores the library.
5. Repeat in windowed mode. The desktop can be visible around a window once the game appears. It should never replace the game area during handoff.
6. Close Arcadia and add `"power_on": {"gamecube": false, "wii": false, "saturn": false, "dreamcast": false, "n64": false, "ps1": false, "xbox": false}` and `"saturn_power_on": false` to the test library’s `arcadia.json`. Restart Arcadia and launch a game on each system. Each opening should play automatically. Verify the old keys disappear on the next library save. Launching without a game or opening settings should bypass playback.
7. In a disposable copy, omit the MP4. Expect a successful game launch without the movie. A missing path is ignored by the native player. A damaged movie should log a decoder failure. During delegated playback, close the game window and verify Arcadia recovers. During legacy playback, closing Arcadia must cancel the launch.

## Emulator playback on Windows

For each current package, check that `data/arcadia-startup-v1` sits under the
installation containing the executable. Arcadia passes the movie and the
temporary cover window handle only for game launches.
Launch the selected game while holding Start or A. Release the button after 850 ms.
Check the latest completed launches with PowerShell.

```powershell
./tests/check-power-on.ps1 -ConsoleRoot 'C:/path/to/test-library/consoles'
```

The default run checks the original seven systems. For Wyvern and Kraken, use
matching Windows builds and run the following in PowerShell.

```powershell
./tests/check-power-on.ps1 -ConsoleRoot 'C:/path/to/test-library/consoles' -Systems ps2,ps3
```

Wyvern and Kraken ship their console clips next to the marker in the emulator
installation. Move `data/wyvern.mp4` or `data/kraken.mp4` aside for the four-second
fallback test. Restore the clip before running the nine-second log check.
A direct interactive command-line game launch should play the five-second
console clip alone. Confirm the game path in `last-session.json` is still the
selected title, including when launching a PS3 disc through `PS3_DISC.SFB`.

For a single console, specify just its ID, for example `-Systems gamecube`. Check both logs from the same Windows
boot. `power-on.log` records the launcher, and `startup.log` records the
emulator events with the same process ID. Reality uses `reality.log`.
The log check rejects an accidental skip, early audio handoff, duplicate
movie or process mismatch. Confirm actual video, controller behavior and
system audio separately. Repeat with a fresh press of Start or A and
check for one skip, then release before the first game action. Check a
cold save and a previously initialized one. Some games boot longer on
first use.

## Reality with emulator playback

When the selected N64 install contains `data/arcadia-startup-v1`, expect
`intro-delegated` and no local `film-start` in Power On's launcher log.
In `reality.log`, check for a single film start, end or skip, audio close,
button release, game readiness and first game frame on the same window.
For Mario Kart 64, check that `boot-start` and `frame-ready` both occur
between `film-start` and `film-ended`. The first `game-frame` must follow
audio close and button release. Other titles may reach `sound-ready` first.
Record the desktop through actual gameplay. Confirm the emulator keeps the
same fullscreen client after cover removal, including the first game frame.

Repeat with an older
installation without the marker and confirm launcher playback still works.
A settings launch should never play either opening.

## First launch and saved window preferences

For each system, start with a disposable profile with no emulator configuration file. Leave the Video settings untouched. Confirm that the first game fills the monitor by the time the cover disappears and stays fullscreen on relaunch. Then clear **Start in fullscreen**, save and relaunch. Check that the game opens windowed without waiting for the fullscreen timeout. Re-enable fullscreen and check the next launch again.
