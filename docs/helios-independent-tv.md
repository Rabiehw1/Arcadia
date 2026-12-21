# Phase 5 • Independent TV preview

This pilot covers Reality on Windows in the signed-in user's session. Keep all three repositories on `prerelease/helios-tv`. Use a separate Arcadia build with `ARCADIA_ISOLATED_PREVIEW=ON`, its own data folder and saves, and a matched Reality install including the frontend, video, audio, input plugins and both capability files in data. The preview filters the library to N64 and skips automatic updates.

## Package preflight

Copy the N64 descriptor `consoles/n64.json` alongside the `consoles/n64/` directory. The directory alone leaves the game list empty even when a ROM folder is set. Run `py tools/check-tv-preview.py <preview-folder> --only n64` before registration. Verify that the private library shows the expected games, uses the whole virtual display on first launch, and leaves keyboard focus on the physical screen.

## Setup

1. Install the signed Virtual Display Driver separately with administrator approval. Configure exactly one extended, non-primary Virtual Display Driver monitor. Check that neither physical monitor has moved. Verify with Helios's `helios/test-display.cpp`. Expect exactly one private output. With no virtual output the test must accept zero.
2. Stop streaming, then install the tested Helios package with `-PrivateTV -PreviewLauncher <absolute preview arcadia.exe path>`. Use a dedicated folder for this launcher and let Moonlight launch it. Keep the ordinary desktop library separate. The broker uses game-only mode. Set the client to stereo and the TV device to PCM stereo.
3. Start streaming from the existing control app. Connect to Arcadia in Moonlight. The signed-in desktop user must remain logged in. The virtual monitor shares the Windows session. Windows can move other apps there, so keep sensitive windows off it. GPU and CPU capacity are shared. Other Windows apps that poll every gamepad can still see ViGEm devices.

## Acceptance checks

- Keep a text editor active on the physical monitor and type through launch, intro, race, Guide menu, return and reconnect. Verify that the foreground app remains unchanged and that the keyboard never controls the game. Check both physical monitors and their primary assignment.
- Play a recognizable local audio track. The TV should hear only the game. Verify that game sounds, including both openings, never reach the PC speakers. Confirm the default endpoint before, during and after. Check for stuttering and drift in a full race.
- With one physical pad and one Moonlight ViGEm pad, exercise both independently. The physical pad must not launch, skip, drive, pause, resume or navigate the TV menu. Disconnect the remote pad and reconnect. Never substitute the physical pad.
- Drop the stream mid-race. Reconnect and resume from the paused menu. Exit to the library. Check the no-display case before accepting any new driver version.
- Run Reality windowed in private mode with isolated data and `--frames 480`. Verify game audio, no foreground activation, exit code zero and no Windows Application Error after the ROM closes. A callback registered in the video plugin must be removed before it unloads.
- A headless run with `ARCADIA_PRIVATE_TV=1` and `--frames 600` exercises real-time PCM production. It cannot verify display placement or the Moonlight client. Run `tools/test-private-tv.cpp` and `tools/test-tv-controllers.cpp` separately.

## Automatic display matching

Use Helios 0.1.9 or later and the matching Arcadia and Reality prerelease builds. Change resolution or FPS in Moonlight and reconnect. Check both display bounds and the NVIDIA encoder resolution. Repeat while paused in Reality, then resume and return to the library. The library must fit the new display when it returns. Neither app may activate on the desktop. The stream's requested FPS controls the Windows mode while the game's timing hint can separately cap capture cadence. A 4K stream does not change the N64 graphics plugin's internal resolution multiplier.

## Reverting the pilot

Exit Reality first, stop streaming and reinstall the previous Helios preview without `-PrivateTV`. Restore the previous launcher pin. Disable only the added virtual adapter if no longer needed. The driver is a separate Windows device and stays installed across service restarts.
