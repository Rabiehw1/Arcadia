# Phase 5 • Independent TV preview

This Windows preview covers Reality, Coppermine, Waternoose, Gekko, Broadway, Scarab, Wyvern, Kraken, Titan and Holly. Keep every repository on `prerelease/helios-tv`. Build Arcadia with `ARCADIA_ISOLATED_PREVIEW=ON`. Use dedicated data, caches and saves. Private launches require the selected install’s capability marker. Automatic updates stay disabled.

## Package preflight

Copy each consoles/<id>.json descriptor and matching consoles/<id>/ directory. Stage only trusted prerelease packages with `py tools/check-tv-preview.py <preview-folder> --stage-private`. This checks binary signatures of the interfaces, creates the marker and seeds missing GameCube and Wii bindings. It cannot authenticate a build. Keep this directory separate from the desktop installation. Audit without writes using `--private` instead. Include all Reality plugins. Wyvern and Kraken use the launcher opening. Other emulators own their openings. For every new console repeat the checks below with a real game, including reconnecting during gameplay. Record missing media separately. Static checks cannot establish runtime isolation.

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

Use Helios 0.1.10 or later and the matching Arcadia and emulator prerelease builds. Change resolution or FPS in Moonlight and reconnect. Check both display bounds and the NVIDIA encoder resolution. Repeat while paused in each emulator, then resume and return to the library. The library must fit the new display when it returns. Neither app may activate on the desktop. The stream's requested FPS controls the Windows mode while the game's timing hint can separately cap capture cadence. A 4K stream does not change the N64 graphics plugin's internal resolution multiplier.

## Reverting the pilot

Exit the game first, stop streaming and reinstall the previous Helios preview without `-PrivateTV`. Restore the previous launcher pin. Disable only the added virtual adapter if no longer needed. The driver is a separate Windows device and stays installed across service restarts.
